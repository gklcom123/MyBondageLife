#Requires -Version 7.2
[CmdletBinding(DefaultParameterSetName = 'Run')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Stop')]
    [switch]$Stop,

    [Parameter(ParameterSetName = 'Run')]
    [uri]$ApiBase,

    [Parameter(Mandatory, ParameterSetName = 'Run')]
    [string]$ServerExecutable,

    [Parameter(ParameterSetName = 'Run')]
    [System.Net.IPAddress]$PublicAddress,

    [Parameter(ParameterSetName = 'Run')]
    [ValidateRange(1024,65535)]
    [int]$Port = 43771,

    [Parameter(ParameterSetName = 'Run')]
    [uint32]$CompatibleEngineChangelist = 55116800,

    [string]$StateDirectory = (Join-Path $env:LOCALAPPDATA 'MyBondageLife/DedicatedDevice')
)

$ErrorActionPreference = 'Stop'
$controlFile = Join-Path $StateDirectory 'runner-control.json'
$runnerPath = $PSCommandPath
if ($Stop) {
    if (!(Test-Path -LiteralPath $controlFile -PathType Leaf)) {
        Write-Output '当前没有可停止的自建服启动器。'
        return
    }

    $control = Get-Content -LiteralPath $controlFile -Raw | ConvertFrom-Json
    $token = [guid]::Empty
    if ($control.runnerPath -ne $runnerPath -or ![guid]::TryParseExact([string]$control.token, 'N', [ref]$token)) {
        throw '请运行与当前自建服 StartServer.bat 位于同一目录的 StopServer.bat。'
    }
    $running = Get-Process -Id ([int]$control.processId) -ErrorAction SilentlyContinue
    if (!$running -or [string]$running.StartTime.ToUniversalTime().Ticks -ne $control.processStarted) {
        Write-Output '自建服启动器已经停止。'
        return
    }

    $request = Join-Path $StateDirectory ("stop-" + $token.ToString('N') + '.request')
    [IO.File]::WriteAllText($request, '')
    if (!$running.WaitForExit(15000)) {
        throw '已请求停止，启动器正在等待当前操作结束。'
    }
    Write-Output '自建服和启动器已停止。'
    return
}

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
$runnerLog = Join-Path $stateRoot 'runner.log'
$endpoint = "${PublicAddress}:$Port"
$child = $null
$instance = $null
$roomId = $null
$generation = 0
$deviceCredential = $null
$preferDirect = $false
$stopToken = [guid]::NewGuid().ToString('N')
$stopRequest = Join-Path $stateRoot ("stop-$stopToken.request")

function Write-RoomRunnerEvent([string]$Message) {
    $line = '{0:o} {1}' -f [DateTimeOffset]::UtcNow, $Message
    Write-Host $line
    try {
        $logItem = Get-Item -LiteralPath $runnerLog -ErrorAction SilentlyContinue
        if ($logItem -and $logItem.Length -ge 2MB) {
            Move-Item -LiteralPath $runnerLog -Destination "$runnerLog.previous" -Force
        }
        Add-Content -LiteralPath $runnerLog -Value $line -Encoding utf8
    }
    catch {
        Write-Warning 'Could not write the self-hosted room launcher log.'
    }
}

function Wait-DevicePause([double]$Seconds) {
    $deadline = [DateTimeOffset]::UtcNow.AddSeconds($Seconds)
    while (!(Test-Path -LiteralPath $stopRequest)) {
        $remaining = ($deadline - [DateTimeOffset]::UtcNow).TotalMilliseconds
        if ($remaining -le 0) { break }
        Start-Sleep -Milliseconds ([int][Math]::Min($remaining, 250))
    }
}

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
    Write-RoomRunnerEvent "Started game PID $($script:child.Id), map $($Configuration.mapName), generation $generation, UDP $Port."
}

$lock = [System.IO.File]::Open((Join-Path $stateRoot 'device.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
$controlTemporary = "$controlFile.$stopToken.tmp"
$bindingTemporary = "$bindingFile.$stopToken.tmp"
$migrateOfficialBinding = $false
try {
    if (Test-Path -LiteralPath $bindingFile) {
        $binding = Get-Content -LiteralPath $bindingFile -Raw | ConvertFrom-Json
        if ($binding.apiBase -ne $baseUrl) {
            $migrateOfficialBinding = $binding.apiBase -eq 'https://empathy-lilac-junior.ngrok-free.dev' -and
                $baseUrl -eq 'https://api.mblifeserver.com'
            if (!$migrateOfficialBinding) {
                throw 'Select a separate state directory when switching APIs.'
            }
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
    @{
        token = $stopToken
        processId = $PID
        processStarted = [string](Get-Process -Id $PID).StartTime.ToUniversalTime().Ticks
        runnerPath = $runnerPath
    } | ConvertTo-Json -Compress | Set-Content -LiteralPath $controlTemporary -Encoding utf8
    [IO.File]::Move($controlTemporary, $controlFile, $true)
    $lease = [DateTimeOffset]::MinValue
    $bootDeadline = [DateTimeOffset]::MinValue
    $lastHeartbeatWarning = [DateTimeOffset]::MinValue
    $heartbeatDegraded = $false
    $lastLiveStatus = $null
    Write-RoomRunnerEvent 'Device ready. Waiting for an official room start request.'
    while (!(Test-Path -LiteralPath $stopRequest)) {
        $now = [DateTimeOffset]::UtcNow
        if ($child -and ($child.HasExited -or ($now -ge $lease -and $now -ge $bootDeadline))) {
            if ($child.HasExited) { Write-RoomRunnerEvent "Game PID $($child.Id) exited with code $($child.ExitCode)." }
            else { Write-RoomRunnerEvent "Stopping game PID $($child.Id) after the room lease expired. Lease: $lease. Startup deadline: $bootDeadline." }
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
            if (Test-Path -LiteralPath $stopRequest) { break }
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
                Write-RoomRunnerEvent "Heartbeat unavailable ($($_.Exception.Message)). Current lease: $lease."
                $lastHeartbeatWarning = $now
            }
            $heartbeatDegraded = $true
            if ($child) {
                $expires = if ($lease -gt $bootDeadline) { $lease } else { $bootDeadline }
                $remaining = [Math]::Max(0, ($expires - [DateTimeOffset]::UtcNow).TotalSeconds)
                $retrySeconds = [Math]::Min($retrySeconds, $remaining)
            }
            Wait-DevicePause $retrySeconds
            continue
        }

        if ($beat.Code -in @(401, 403)) {
            Write-RoomRunnerEvent "Device authorization rejected (HTTP $($beat.Code))."
            throw 'The device credential was rejected. Re-pair this device before running it again.'
        }
        if ($migrateOfficialBinding -and ($beat.Code -eq 200 -or
            ($beat.Code -eq 409 -and $beat.Body.error.code -eq 'STALE_GENERATION'))) {
            $binding.apiBase = $baseUrl
            $binding | ConvertTo-Json -Compress | Set-Content -LiteralPath $bindingTemporary -Encoding utf8
            [IO.File]::Move($bindingTemporary, $bindingFile, $true)
            $migrateOfficialBinding = $false
            Write-RoomRunnerEvent 'Saved the existing binding for the new official API domain.'
        }
        if ($beat.Code -eq 409 -and $beat.Body.error.code -eq 'STALE_GENERATION') {
            Write-RoomRunnerEvent "Official API invalidated generation $generation. New generation: $($beat.Body.generation)."
            Stop-RoomProcess
            $lastLiveStatus = $null
            $generation = [int]$beat.Body.generation
            continue
        }
        if ($beat.Code -eq 200) {
            if ($heartbeatDegraded) {
                Write-RoomRunnerEvent "Heartbeat recovered. Official action: $($beat.Body.action)."
                $heartbeatDegraded = $false
            }
            switch ($beat.Body.action) {
                { $_ -in @('stop', 'idle') } {
                    if ($child) {
                        Write-RoomRunnerEvent "Stopping game PID $($child.Id) on official action '$($beat.Body.action)'."
                    }
                    Stop-RoomProcess
                    $lastLiveStatus = $null
                }
                'start' {
                    if (!$child) {
                        try {
                            $configuration = Invoke-RoomApi 'GET' "/dedicated/config?generation=$generation" $null $deviceCredential -RetryTransport
                        } catch {
                            Write-Warning 'Could not read room configuration. The device will retry.'
                            Wait-DevicePause 2
                            continue
                        }
                        if (Test-Path -LiteralPath $stopRequest) { break }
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
        Wait-DevicePause $(if ($child) { 5 } else { 10 })
    }
}
finally {
    try {
        if ($child) {
            Write-RoomRunnerEvent "Stopping game PID $($child.Id) as the launcher exits."
        }
        Stop-RoomProcess
        foreach ($file in @($controlFile, $controlTemporary, $bindingTemporary, $stopRequest)) {
            if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
        }
    }
    finally {
        $lock.Dispose()
    }
}
