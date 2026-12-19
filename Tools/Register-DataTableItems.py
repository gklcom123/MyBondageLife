"""Export and incrementally register outfit or restraint IDs."""

import argparse
import configparser
from concurrent.futures import ThreadPoolExecutor
import hashlib
from http.client import IncompleteRead
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener


ROOT = Path(__file__).resolve().parents[1]
CACHE_DIR = ROOT / "Saved" / "ItemRegistration"
DEFAULT_EDITOR = Path(r"D:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe")
TABLES = {"outfit": "Outfit", "restraint": "Restraint"}


def write_json(path, data):
    with tempfile.NamedTemporaryFile("w", encoding="utf-8", dir=path.parent, delete=False) as handle:
        temporary = Path(handle.name)
        json.dump(data, handle, ensure_ascii=False, indent=2)
    try:
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def export_rows(kind, output):
    import unreal

    table = unreal.load_asset("/Game/DataTable/DT_" + TABLES[kind])
    if table is None:
        raise RuntimeError(f"Cannot load DT_{TABLES[kind]}")
    row_ids = [str(name) for name in table.get_row_names()]
    if kind == "outfit":
        rows = [{"itemId": item_id} for item_id in row_ids]
    else:
        # UE writes the row ID first. Keep pairs to distinguish that ID from
        # a user-defined display field that could also be exported as "Name".
        raw_rows = json.loads(table.export_to_json_string(), object_pairs_hook=list)
        rows = []
        for pairs in raw_rows:
            item_id = str(pairs[0][1])
            fields = dict(pairs[1:])
            if "MustEquipId" not in fields:
                raise RuntimeError("DT_Restraint is missing MustEquipId")
            value = fields["MustEquipId"]
            prerequisite = "" if value is None else str(value).strip()
            rows.append({"itemId": item_id, "mustEquipId": prerequisite if prerequisite not in ("", "None") else None})
        if sorted(row["itemId"] for row in rows) != sorted(row_ids):
            raise RuntimeError("Exported restraint rows do not match the data table row IDs")
    write_json(Path(output), rows)


def table_digest(kind):
    suffix = TABLES[kind]
    digest = hashlib.sha256()
    for name in (f"DT_{suffix}.uasset", f"ST_{suffix}.uasset"):
        digest.update((ROOT / "Content" / "DataTable" / name).read_bytes())
    digest.update(Path(__file__).read_bytes())
    return digest.hexdigest()


def read_cache(path):
    try:
        cache = json.loads(path.read_text(encoding="utf-8"))
        if isinstance(cache, dict):
            return cache
    except (FileNotFoundError, ValueError):
        pass
    return {}


def load_rows(kind, cache):
    fingerprint = table_digest(kind)
    if cache.get("fingerprint") == fingerprint and isinstance(cache.get("rows"), list):
        return cache["rows"], False

    editor = Path(os.environ.get("MBL_UE_CMD", str(DEFAULT_EDITOR)))
    if not editor.is_file():
        raise RuntimeError("Cannot find UnrealEditor-Cmd.exe. Set MBL_UE_CMD to its path.")
    with tempfile.TemporaryDirectory(prefix=f"{kind}-", dir=CACHE_DIR) as scratch:
        output = Path(scratch) / "rows.json"
        log = CACHE_DIR / f"export-{kind}.log"
        env = os.environ.copy()
        for key in ("MBL_DEV_TOKEN", "MBL_ADMIN_TOKEN"):
            env.pop(key, None)
        env.update(MBL_EXPORT_ITEM_KIND=kind, MBL_EXPORT_ITEM_OUTPUT=str(output))
        print(f"Exporting DT_{TABLES[kind]} in an Unreal commandlet...", flush=True)
        process = subprocess.run([
            str(editor), str(ROOT / "MyBondageLife.uproject"), "-run=pythonscript",
            f"-script={Path(__file__).resolve()}", "-nullrhi", "-nosound",
            "-unattended", "-nosplash", "-nopause", f"-abslog={log}",
        ], cwd=ROOT, env=env, timeout=180, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        if process.returncode or not output.is_file():
            raise RuntimeError(f"Unreal table export failed (exit {process.returncode}). See {log}")
        rows = json.loads(output.read_text(encoding="utf-8"))
    if table_digest(kind) != fingerprint:
        raise RuntimeError("The data table changed during export. Save it and run the script again.")
    cache.update(fingerprint=fingerprint, rows=rows)
    return rows, True


def server_url(override):
    if override:
        url = override
    else:
        config = configparser.ConfigParser(interpolation=None)
        config.read(ROOT / "Config" / "ServerConfig.ini", encoding="utf-8-sig")
        host = config.get("Server", "Host").strip()
        port = config.getint("Server", "Port")
        scheme = "https" if config.getboolean("Server", "bUseHttps") else "http"
        url = host if "://" in host else f"{scheme}://{host}:{port}"

    url = url.rstrip("/")
    parts = urlsplit(url)
    if parts.scheme not in ("http", "https") or not parts.hostname or parts.username or parts.query or parts.fragment:
        raise RuntimeError("Invalid API base URL")
    return url


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, request, response, code, message, headers, new_url):
        return None


def register(endpoint, row, token):
    opener = build_opener(NoRedirect)
    req = Request(endpoint, json.dumps(row).encode("utf-8"), method="POST",
                  headers={"Content-Type": "application/json", "x-dev-token": token,
                           "ngrok-skip-browser-warning": "1"})
    for attempt in range(3):
        try:
            with opener.open(req, timeout=12) as response:
                result = json.load(response)
                if response.status != 201 or any(result.get(key) != value for key, value in row.items()):
                    return row, "unexpected response"
                return row, None
        except HTTPError as error:
            if error.code not in (502, 503, 504) or attempt == 2:
                return row, f"HTTP {error.code}"
        except (URLError, TimeoutError, ConnectionError, IncompleteRead) as error:
            if attempt == 2:
                return row, f"connection failed after 3 attempts ({type(error).__name__})"
        except (ValueError, AttributeError):
            return row, "invalid response"
        time.sleep(0.75 * (attempt + 1))


def sync(args, cache_path):
    cache = read_cache(cache_path)
    rows, exported = load_rows(args.kind, cache)
    if exported:
        write_json(cache_path, cache)
    url = server_url(args.url)
    endpoint = f"{url}/internal/{args.kind}-items"
    history = cache.setdefault("synced", {}).setdefault(endpoint, {})
    active = {row["itemId"] for row in rows}
    removed = history.keys() - active
    for item_id in removed:
        del history[item_id]
    if removed and not args.preview:
        write_json(cache_path, cache)
    pending = [row for row in rows if args.full or history.get(row["itemId"]) != row]

    print(f"{args.kind}: {len(rows)} rows, {len(pending)} to register, "
          f"{len(rows) - len(pending)} unchanged. "
          f"Table export: {'fresh' if exported else 'cached'}.", flush=True)
    if args.preview or not pending:
        return 0

    token = os.environ.get("MBL_DEV_TOKEN", "").strip()
    if not token:
        token_file = CACHE_DIR / "dev-token.txt"
        if not token_file.is_file():
            raise RuntimeError("Set MBL_DEV_TOKEN or configure Saved/ItemRegistration/dev-token.txt.")
        token = token_file.read_text(encoding="utf-8-sig").strip()
    if not token:
        raise RuntimeError("The dev token is empty")

    # Keep concurrency bounded. The server already upserts each row using its ID.
    results = []
    with ThreadPoolExecutor(max_workers=3) as workers:
        for row, error in workers.map(lambda row: register(endpoint, row, token), pending):
            if error:
                print(f"[failed] {row['itemId']}: {error}")
                results.append(error)
            else:
                history[row["itemId"]] = row
    write_json(cache_path, cache)
    print(f"{len(pending) - len(results)} registered, {len(results)} failed.")
    return 1 if results else 0


def main():
    import msvcrt

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=TABLES)
    parser.add_argument("--full", action="store_true", help="Re-register every row")
    parser.add_argument("--preview", action="store_true", help="Export and report changes without sending HTTP requests")
    parser.add_argument("--url", default=os.environ.get("MBL_API_BASE_URL"), help="Override Config/ServerConfig.ini")
    args = parser.parse_args()
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    with (CACHE_DIR / f"{args.kind}.lock").open("a+b") as lock:
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise RuntimeError(f"Another {args.kind} registration is already running") from None
        try:
            return sync(args, CACHE_DIR / f"{args.kind}.json")
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


if __name__ == "__main__":
    if "MBL_EXPORT_ITEM_OUTPUT" in os.environ:
        export_rows(os.environ["MBL_EXPORT_ITEM_KIND"], os.environ["MBL_EXPORT_ITEM_OUTPUT"])
    else:
        try:
            raise SystemExit(main())
        except (RuntimeError, OSError, ValueError, configparser.Error, subprocess.TimeoutExpired) as error:
            print(f"[error] {error}", file=sys.stderr)
            raise SystemExit(1)
