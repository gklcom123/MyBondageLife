#Requires -Version 7.2
[CmdletBinding()]
param(
    [uri]$ApiBase,

    [Parameter(Mandatory)]
    [string]$ServerExecutable,

    [System.Net.IPAddress]$PublicAddress,

    [ValidateRange(1024,65535)]
    [int]$Port = 43771,

    [uint32]$CompatibleEngineChangelist = 55116800,

    [string]$StateDirectory = (Join-Path $env:LOCALAPPDATA 'MyBondageLife/DedicatedDevice')
)

$ErrorActionPreference = 'Stop'
if (!$ApiBase) {
    $apiFile = Join-Path $PSScriptRoot 'OfficialApi.txt'
    $ApiBase = if (Test-Path -LiteralPath $apiFile -PathType Leaf) {
        [uri](Get-Content -LiteralPath $apiFile -Raw).Trim()
    } else {
        [uri](Read-Host '请输入官方 HTTPS API 基础地址')
    }
}
if (!$PublicAddress) {
    $PublicAddress = [System.Net.IPAddress]::Parse((Read-Host '请输入服务器公网 IPv4 地址'))
}
$baseUrl = $ApiBase.AbsoluteUri.TrimEnd('/')
if (!$ApiBase.IsAbsoluteUri -or $ApiBase.UserInfo -or $ApiBase.Query -or $ApiBase.Fragment -or
    ($ApiBase.Scheme -ne 'https' -and !($ApiBase.Scheme -eq 'http' -and $ApiBase.Host -eq '127.0.0.1'))) {
    throw 'Use an official HTTPS API URL, or http://127.0.0.1 for a local test.'
}

$server = Get-Item -LiteralPath $ServerExecutable
if ($server.PSIsContainer -or $server.Name -ne 'MyBondageLifeServer.exe') {
    throw 'Select the staged MyBondageLifeServer.exe.'
}
$bindAddress = if ($ApiBase.IsLoopback) { '127.0.0.1' } else { '0.0.0.0' }
if ($ApiBase.IsLoopback -and ![System.Net.IPAddress]::IsLoopback($PublicAddress)) {
    throw 'Use the loopback address when connecting to a local test API.'
}
if ($PublicAddress.AddressFamily -ne [System.Net.Sockets.AddressFamily]::InterNetwork) {
    throw 'This Windows device runner currently supports IPv4.'
}
$stateRoot = (New-Item -ItemType Directory -Path $StateDirectory -Force).FullName
$bindingFile = Join-Path $stateRoot 'binding.json'
$statusFile = Join-Path $stateRoot 'status.json'
$localRouteFile = Join-Path $stateRoot 'local-route.json'
$endpoint = "${PublicAddress}:$Port"
$child = $null
$instance = $null
$roomId = $null
$generation = 0
$deviceCredential = $null
$preferDirect = $false

function Invoke-RoomApi([string]$Method, [string]$Path, $Payload, [string]$Credential, [switch]$RetryTransport) {
    $parameters = @{
        Method = $Method
        Uri = $baseUrl + $Path
        TimeoutSec = 4
        SkipHttpErrorCheck = $true
        MaximumRedirection = 0
        Headers = @{ 'ngrok-skip-browser-warning' = '1' }
    }
    if ($Payload) {
        $parameters.ContentType = 'application/json'
        $parameters.Body = ConvertTo-Json -InputObject $Payload -Compress
    }
    if ($Credential) {
        $parameters.Headers['Authorization'] = "Bearer $Credential"
    }
    $routes = if ($RetryTransport -and !$ApiBase.IsLoopback) {
        @($script:preferDirect, !$script:preferDirect)
    } else {
        @($script:preferDirect)
    }
    $failure = 'No usable API response'
    foreach ($direct in $routes) {
        $parameters.NoProxy = $direct
        try {
            $response = Invoke-WebRequest @parameters
            $code = [int]$response.StatusCode
            if ($code -eq 429) {
                return @{ Code = $code; Body = $null; RetryAfter = $response.Headers['Retry-After'] | Select-Object -First 1 }
            }
            if ($code -eq 408 -or $code -ge 500) {
                $failure = "HTTP $code"
                continue
            }
            $result = @{ Code = $code; Body = $null }
            if ($response.Content) {
                try { $result.Body = $response.Content | ConvertFrom-Json -ErrorAction Stop }
                catch {
                    if ($code -eq 200) {
                        $failure = 'HTTP 200 without a JSON response'
                        continue
                    }
                }
            }
            if ($RetryTransport) { $script:preferDirect = $direct }
            return $result
        }
        catch {
            $failure = $_.Exception.GetType().Name
        }
    }
    throw "Official API request failed ($Path, $failure)."
}

function Publish-LocalRoute {
    if (!$child -or $child.HasExited -or !$roomId -or !$instance) { return }
    $temporary = "$localRouteFile.tmp"
    @{
        roomId = [string]$roomId
        instanceId = [string]$instance
        generation = $generation
        endpoint = $endpoint
        pid = $child.Id
    } | ConvertTo-Json -Compress | Set-Content -LiteralPath $temporary -Encoding utf8
    [IO.File]::Move($temporary, $localRouteFile, $true)
}

function Stop-RoomProcess {
    if ($script:child -and !$script:child.HasExited) {
        $script:child.Kill()
        $script:child.WaitForExit()
    }
    $script:child = $null
    $script:instance = $null
    $script:roomId = $null
    foreach ($file in @($statusFile, $localRouteFile)) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}

function Start-RoomProcess($Configuration) {
    if ($Configuration.mapName -notin @('Lvl_ThirdPerson', 'LatexRoom')) {
        throw 'The configured map is absent from this server release.'
    }
    $roomGuid = [guid]::Empty
    if (![guid]::TryParse([string]$Configuration.roomId, [ref]$roomGuid)) {
        throw 'The API returned an invalid room ID.'
    }
    $processInfo = [System.Diagnostics.ProcessStartInfo]::new($server.FullName)
    $processInfo.WorkingDirectory = $server.DirectoryName
    $processInfo.UseShellExecute = $false
    $processInfo.CreateNoWindow = $true
    $instanceId = [guid]::NewGuid().ToString('D')
    foreach ($argument in @(
        "/Game/ThirdPerson/$($Configuration.mapName)", "-Port=$Port", "-MULTIHOME=$bindAddress",
        '-unattended', '-MBLManaged', "-MBLRoomId=$roomGuid", "-MBLInstanceId=$instanceId",
        "-MBLGeneration=$generation", "-MBLSupervisorPid=$PID", "-MBLStatusFile=$statusFile",
        '-LogCmds=LogNet off,LogGlobalStatus off,LogNetTraffic off,LogHandshake off,LogLoad off,LogWorld off'
    )) {
        $processInfo.ArgumentList.Add($argument)
    }
    if (!$ApiBase.IsLoopback) {
        $processInfo.ArgumentList.Add('-MBLRequireEncryption')
    }
    if ($CompatibleEngineChangelist) {
        $processInfo.ArgumentList.Add("-networkversionoverride=$CompatibleEngineChangelist")
    }
    $processInfo.Environment['MBL_DEVICE_CREDENTIAL'] = $deviceCredential
    $processInfo.Environment['MBL_OFFICIAL_API'] = $baseUrl
    $script:child = [System.Diagnostics.Process]::Start($processInfo)
    $script:instance = $instanceId
    $script:roomId = $roomGuid.ToString('D')
    Write-Output "Started the game process for $($Configuration.mapName) on UDP $Port."
}

$lock = [System.IO.File]::Open((Join-Path $stateRoot 'device.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    if (Test-Path -LiteralPath $bindingFile) {
        $binding = Get-Content -LiteralPath $bindingFile -Raw | ConvertFrom-Json
        if ($binding.apiBase -ne $baseUrl) {
            throw 'Select a separate state directory when switching APIs.'
        }
        $deviceCredential = ConvertFrom-SecureString (ConvertTo-SecureString $binding.credential) -AsPlainText
    }
    else {
        $code = ConvertFrom-SecureString (Read-Host '请输入游戏中生成的一次性绑定码' -AsSecureString) -AsPlainText
        $deviceId = [guid]::NewGuid().ToString('D')
        $challenge = [Convert]::ToHexString([System.Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
        $claim = Invoke-RoomApi 'POST' '/dedicated/pairing/claim' @{
            pairingCode = $code
            deviceId = $deviceId
            displayName = [Environment]::MachineName
            challenge = $challenge
        }
        $code = $null
        if ($claim.Code -ne 200 -or !$claim.Body.pairingRequestId) {
            throw "Pairing claim failed (HTTP $($claim.Code))."
        }
        Write-Output 'Confirm the device in the game to finish pairing.'
        $deadline = [DateTimeOffset]::UtcNow.AddMinutes(10)
        do {
            Start-Sleep -Seconds 3
            $pair = Invoke-RoomApi 'POST' '/dedicated/pairing/complete' @{
                pairingRequestId = $claim.Body.pairingRequestId
                challenge = $challenge
            }
            if ($pair.Code -eq 200 -and $pair.Body.deviceCredential) {
                $deviceCredential = [string]$pair.Body.deviceCredential
                @{
                    apiBase = $baseUrl
                    credential = ConvertFrom-SecureString (ConvertTo-SecureString $deviceCredential -AsPlainText -Force)
                } | ConvertTo-Json -Compress | Set-Content -LiteralPath $bindingFile -Encoding utf8
                break
            }
            if ($pair.Body.error.code -ne 'PAIRING_NOT_CONFIRMED') {
                throw "Pairing completion failed (HTTP $($pair.Code))."
            }
        } while ([DateTimeOffset]::UtcNow -lt $deadline)
        if (!$deviceCredential) { throw 'The pairing confirmation timed out.' }
    }

    Stop-RoomProcess
    $lease = [DateTimeOffset]::MinValue
    $bootDeadline = [DateTimeOffset]::MinValue
    $lastHeartbeatWarning = [DateTimeOffset]::MinValue
    $heartbeatDegraded = $false
    $lastLiveStatus = $null
    Write-Output 'Device online. Waiting for an official room start request.'
    while ($true) {
        $now = [DateTimeOffset]::UtcNow
        if ($child -and ($child.HasExited -or ($now -ge $lease -and $now -ge $bootDeadline))) {
            if ($child.HasExited) { Write-Warning "Game server exited with code $($child.ExitCode)." }
            else { Write-Warning 'The official room lease expired. Restarting waits for an official start command.' }
            Stop-RoomProcess
            $lastLiveStatus = $null
        }
        $gameStatus = $null
        if ($child -and (Test-Path -LiteralPath $statusFile)) {
            $statusItem = Get-Item -LiteralPath $statusFile -ErrorAction SilentlyContinue
            if ($statusItem -and ($now.UtcDateTime - $statusItem.LastWriteTimeUtc).TotalSeconds -lt 5) {
                try {
                    $gameStatus = Get-Content -LiteralPath $statusFile -Raw | ConvertFrom-Json
                    if ($gameStatus.generation -eq $generation) {
                        $lastLiveStatus = @{ Body = $gameStatus; Observed = $statusItem.LastWriteTimeUtc }
                    }
                }
                catch {
                    # The server updates the file atomically. A brief sharing failure may race the rename.
                }
            }
        }
        if (!$gameStatus -and $child -and $lastLiveStatus -and
            ($now.UtcDateTime - $lastLiveStatus.Observed).TotalSeconds -lt 10) {
            $gameStatus = $lastLiveStatus.Body
        }
        $ready = $null -ne $gameStatus -and $gameStatus.generation -eq $generation
        $retrySeconds = 2
        try {
            $beat = Invoke-RoomApi 'POST' '/dedicated/heartbeat' @{
                generation = $generation
                instanceId = $instance
                endpoint = $endpoint
                playerCount = if ($ready) { [int]$gameStatus.playerCount } else { 0 }
                ready = $ready
                buildVersion = if ($ready) { [string]$gameStatus.buildVersion } else { $null }
                networkCompatibility = if ($ready) { [string]$gameStatus.networkCompatibility } else { $null }
            } $deviceCredential -RetryTransport
            if ($beat.Code -eq 429) {
                $seconds = 0
                if ([int]::TryParse([string]$beat.RetryAfter, [ref]$seconds)) {
                    $retrySeconds = [Math]::Clamp($seconds, 2, 30)
                }
                throw 'Official API rate limit (HTTP 429).'
            }
            if ($beat.Code -notin @(200, 401, 403) -and
                !($beat.Code -eq 409 -and $beat.Body.error.code -eq 'STALE_GENERATION')) {
                throw "Unexpected official heartbeat response (HTTP $($beat.Code))."
            }
        }
        catch {
            if (!$heartbeatDegraded -or ($now - $lastHeartbeatWarning).TotalSeconds -ge 30) {
                Write-Warning "Heartbeat unavailable ($($_.Exception.Message)). Retrying while the current lease is valid."
                $lastHeartbeatWarning = $now
            }
            $heartbeatDegraded = $true
            if ($child) {
                $expires = if ($lease -gt $bootDeadline) { $lease } else { $bootDeadline }
                $remaining = [Math]::Max(0, ($expires - [DateTimeOffset]::UtcNow).TotalSeconds)
                $retrySeconds = [Math]::Min($retrySeconds, $remaining)
            }
            Start-Sleep -Seconds $retrySeconds
            continue
        }

        if ($beat.Code -in @(401, 403)) {
            throw 'The device credential was rejected. Re-pair this device before running it again.'
        }
        if ($beat.Code -eq 409 -and $beat.Body.error.code -eq 'STALE_GENERATION') {
            Stop-RoomProcess
            $lastLiveStatus = $null
            $generation = [int]$beat.Body.generation
            continue
        }
        if ($beat.Code -eq 200) {
            if ($heartbeatDegraded) {
                Write-Output 'Heartbeat recovered.'
                $heartbeatDegraded = $false
            }
            switch ($beat.Body.action) {
                { $_ -in @('stop', 'idle') } {
                    Stop-RoomProcess
                    $lastLiveStatus = $null
                }
                'start' {
                    if (!$child) {
                        try {
                            $configuration = Invoke-RoomApi 'GET' "/dedicated/config?generation=$generation" $null $deviceCredential -RetryTransport
                        } catch {
                            Write-Warning 'Could not read room configuration. The device will retry.'
                            Start-Sleep -Seconds 2
                            continue
                        }
                        if ($configuration.Code -eq 200) {
                            Start-RoomProcess $configuration.Body
                            $lease = [DateTimeOffset]::MinValue
                            $bootDeadline = [DateTimeOffset]::UtcNow.AddSeconds(30)
                        }
                    }
                    else {
                        $bootDeadline = [DateTimeOffset]::UtcNow.AddSeconds(30)
                    }
                }
                'keep' {
                    $lease = [DateTimeOffset]$beat.Body.leaseExpiresAt
                    $bootDeadline = [DateTimeOffset]::MinValue
                    try { Publish-LocalRoute }
                    catch { Write-Warning 'Could not publish the local route. Public joining remains available.' }
                }
            }
        }
        Start-Sleep -Seconds $(if ($child) { 5 } else { 10 })
    }
}
finally {
    Stop-RoomProcess
    $lock.Dispose()
}
