# One-time setup on the TV PC. Downloads the board, asks for the Ontario 511 key
# and makes it start at every log-on. Safe to run again.

$Repo = 'Avi6481/DLMFlightBoard'
$Dir = Join-Path $env:LOCALAPPDATA 'DLMFlightBoard'
$ProgressPreference = 'SilentlyContinue'

New-Item -ItemType Directory "$Dir\Config" -Force | Out-Null
Invoke-WebRequest "https://raw.githubusercontent.com/$Repo/release/Board.ps1" -OutFile "$Dir\Board.ps1" -UseBasicParsing

$secrets = "$Dir\Config\secrets.json"
if (-not (Test-Path $secrets))
{
    $key = Read-Host 'Ontario 511 key (press Enter to skip)'
    $json = @{ roadsKey = $key } | ConvertTo-Json
    [IO.File]::WriteAllText($secrets, $json, (New-Object Text.UTF8Encoding($false)))
}

$runArgs = "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$Dir\Board.ps1`""
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut((Join-Path ([Environment]::GetFolderPath('Startup')) 'DLM Flight Board.lnk'))
$link.TargetPath = 'powershell.exe'
$link.Arguments = $runArgs
$link.WindowStyle = 7
$link.Save()

Start-Process powershell.exe -WindowStyle Hidden -ArgumentList $runArgs
Write-Host "Installed to $Dir. The board will open in a minute and start on every log-on."
