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
$child = $null
$instance = $null
$generation = 0
$deviceCredential = $null

function Invoke-RoomApi([string]$Method, [string]$Path, $Payload, [string]$Credential) {
    $parameters = @{
        Method = $Method
        Uri = $baseUrl + $Path
        TimeoutSec = 5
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
    $response = Invoke-WebRequest @parameters
    return @{
        Code = [int]$response.StatusCode
        Body = $response.Content | ConvertFrom-Json
    }
}

function Stop-RoomProcess {
    if ($script:child -and !$script:child.HasExited) {
        $script:child.Kill()
        $script:child.WaitForExit()
    }
    $script:child = $null
    $script:instance = $null
    if (Test-Path -LiteralPath $statusFile) {
        Remove-Item -LiteralPath $statusFile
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
    Write-Output 'Device online. Waiting for an official room start request.'
    while ($true) {
        $now = [DateTimeOffset]::UtcNow
        if ($child -and ($child.HasExited -or ($now -ge $lease -and $now -ge $bootDeadline))) {
            Stop-RoomProcess
        }
        $gameStatus = $null
        if ($child -and (Test-Path -LiteralPath $statusFile)) {
            $statusItem = Get-Item -LiteralPath $statusFile -ErrorAction SilentlyContinue
            if ($statusItem -and ($now.UtcDateTime - $statusItem.LastWriteTimeUtc).TotalSeconds -lt 5) {
                try { $gameStatus = Get-Content -LiteralPath $statusFile -Raw | ConvertFrom-Json }
                catch { $gameStatus = $null }
            }
        }
        $ready = $null -ne $gameStatus -and $gameStatus.generation -eq $generation
        try {
            $beat = Invoke-RoomApi 'POST' '/dedicated/heartbeat' @{
                generation = $generation
                instanceId = $instance
                endpoint = "${PublicAddress}:$Port"
                playerCount = if ($ready) { [int]$gameStatus.playerCount } else { 0 }
                ready = $ready
                buildVersion = if ($ready) { [string]$gameStatus.buildVersion } else { $null }
                networkCompatibility = if ($ready) { [string]$gameStatus.networkCompatibility } else { $null }
            } $deviceCredential
        }
        catch {
            Write-Warning 'Heartbeat unavailable. The game process will stop when its current authorization expires.'
            Start-Sleep -Seconds 3
            continue
        }

        if ($beat.Code -in @(401, 403)) {
            throw 'The device credential was rejected. Re-pair this device before running it again.'
        }
        if ($beat.Code -eq 409 -and $beat.Body.error.code -eq 'STALE_GENERATION') {
            Stop-RoomProcess
            $generation = [int]$beat.Body.generation
            continue
        }
        if ($beat.Code -eq 200) {
            switch ($beat.Body.action) {
                { $_ -in @('stop', 'idle') } {
                    Stop-RoomProcess
                }
                'start' {
                    if (!$child) {
                        $configuration = Invoke-RoomApi 'GET' "/dedicated/config?generation=$generation" $null $deviceCredential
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
                }
            }
        }
        Start-Sleep -Seconds 10
    }
}
finally {
    Stop-RoomProcess
    $lock.Dispose()
}
