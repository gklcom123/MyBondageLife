#Requires -Version 7.2
[CmdletBinding()]
param(
    [Parameter(Mandatory)][uri]$ApiBase,
    [Parameter(Mandatory)][uri]$ManifestUrl,
    [Parameter(Mandatory)][string]$OutputBat
)

$ErrorActionPreference = 'Stop'
foreach ($url in @($ApiBase, $ManifestUrl)) {
    if (!$url.IsAbsoluteUri -or $url.Scheme -ne 'https' -or $url.UserInfo -or $url.Query -or $url.Fragment -or $url.IsLoopback) {
        throw 'Use an official HTTPS URL without credentials, query parameters, or fragments.'
    }
}

$apiEncoded = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($ApiBase.AbsoluteUri.TrimEnd('/')))
$manifestEncoded = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($ManifestUrl.AbsoluteUri))
$installer = @'
$ErrorActionPreference = 'Stop'
$api = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('__API__'))
$manifestUri = [uri][Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('__MANIFEST__'))
$release = Invoke-RestMethod -Uri $manifestUri -TimeoutSec 20 -MaximumRedirection 0
if ($release.platform -cne 'Win64' -or $release.version -cnotmatch '^[A-Za-z0-9][A-Za-z0-9.-]{0,47}$' -or $release.sha256 -cnotmatch '^[a-fA-F0-9]{64}$') {
    throw 'The official Windows server manifest is invalid.'
}
$archiveUri = [uri]::new($manifestUri, [string]$release.archiveUrl)
if ($archiveUri.Scheme -ne 'https' -or $archiveUri.Authority -ne $manifestUri.Authority -or $archiveUri.UserInfo -or $archiveUri.Fragment) {
    throw 'The archive must be hosted on the same HTTPS origin as the official manifest.'
}
$publicAddress = [System.Net.IPAddress]::Parse((Read-Host 'Enter the public IPv4 address of this server'))
if ($publicAddress.AddressFamily -ne [System.Net.Sockets.AddressFamily]::InterNetwork -or
    [System.Net.IPAddress]::IsLoopback($publicAddress) -or $publicAddress.Equals([System.Net.IPAddress]::Any)) {
    throw 'Enter the external IPv4 address used by other players.'
}
$root = (New-Item -ItemType Directory -Path (Join-Path $env:LOCALAPPDATA 'MyBondageLife/DedicatedReleases') -Force).FullName
$releasePath = Join-Path $root ($release.version + '-' + $release.sha256.ToLowerInvariant())
$serverRelative = 'MyBondageLife/Binaries/Win64/MyBondageLifeServer.exe'
$runnerRelative = 'Start-DedicatedRoomDevice.ps1'
$installLock = [IO.File]::Open((Join-Path $root 'install.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    if (!(Test-Path -LiteralPath $releasePath)) {
        $tempPath = (New-Item -ItemType Directory -Path (Join-Path $root ([guid]::NewGuid().ToString('N')))).FullName
        try {
            $archive = Join-Path $tempPath 'release.zip'
            $expanded = Join-Path $tempPath 'release'
            Invoke-WebRequest -Uri $archiveUri -OutFile $archive -TimeoutSec 1800 -MaximumRedirection 0
            if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $release.sha256) {
                throw 'The archive SHA256 does not match the official manifest.'
            }
            Expand-Archive -LiteralPath $archive -DestinationPath $expanded
            foreach ($entry in @($serverRelative, $runnerRelative)) {
                if (!(Test-Path -LiteralPath (Join-Path $expanded $entry) -PathType Leaf)) {
                    throw 'The archive is missing a required Windows server file.'
                }
            }
            Move-Item -LiteralPath $expanded -Destination $releasePath
        }
        finally {
            if ((Split-Path -Parent $tempPath) -eq $root) {
                Remove-Item -LiteralPath $tempPath -Recurse -Force
            }
        }
    }
}
finally {
    $installLock.Dispose()
}
& (Join-Path $releasePath $runnerRelative) -ApiBase $api -PublicAddress $publicAddress `
    -ServerExecutable (Join-Path $releasePath $serverRelative)
'@
$installer = $installer.Replace('__API__', $apiEncoded).Replace('__MANIFEST__', $manifestEncoded)
$installerEncoded = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($installer))
$command = 'pwsh -NoLogo -NoProfile -ExecutionPolicy Bypass -Command "& ([scriptblock]::Create([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(''{0}''))))"' -f $installerEncoded
if ($command.Length -ge 8191) { throw 'The generated command exceeds the Windows batch limit.' }
@(
    '@echo off'
    'where pwsh >nul 2>nul || (echo Install PowerShell 7.2 or newer first. & pause & exit /b 1)'
    $command
    'if errorlevel 1 (pause & exit /b 1)'
) | Set-Content -LiteralPath $OutputBat -Encoding ascii
