# Keeps the flight board running and up to date. Started hidden at every log-on.
# Checks GitHub for a new build every 10 minutes and restarts the board if it closes.

$Repo = 'Avi6481/DLMFlightBoard'
$Dir = $PSScriptRoot
$Exe = Join-Path $Dir 'DLMFlightBoard.exe'
$VersionFile = Join-Path $Dir 'version.txt'
$CheckEveryMinutes = 10
$ProgressPreference = 'SilentlyContinue'

# Only one copy of this script at a time.
$Mutex = New-Object System.Threading.Mutex($false, 'Local\DLMFlightBoardRunner')
if (-not $Mutex.WaitOne(0)) { exit }

function Get-LatestBuild
{
    try { (Invoke-RestMethod "https://api.github.com/repos/$Repo/commits/release" -TimeoutSec 30).sha }
    catch { $null }
}

function Install-Build($Sha)
{
    $zip = Join-Path $env:TEMP 'DLMFlightBoard.zip'
    $tmp = Join-Path $env:TEMP 'DLMFlightBoard-new'
    Invoke-WebRequest "https://github.com/$Repo/archive/$Sha.zip" -OutFile $zip -UseBasicParsing -TimeoutSec 300
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Expand-Archive $zip $tmp -Force
    $src = (Get-ChildItem $tmp -Directory | Select-Object -First 1).FullName

    Stop-Process -Name DLMFlightBoard -Force -ErrorAction SilentlyContinue
    Start-Sleep -Seconds 2
    # secrets.json and logs aren't in the build, so they're left alone.
    robocopy $src $Dir /E /NFL /NDL /NJH /NJS /NP | Out-Null
    Set-Content $VersionFile $Sha

    Remove-Item $zip, $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

$minutes = $CheckEveryMinutes
while ($true)
{
    if ($minutes -ge $CheckEveryMinutes)
    {
        $minutes = 0
        $latest = Get-LatestBuild
        $current = if (Test-Path $VersionFile) { (Get-Content $VersionFile -Raw).Trim() } else { '' }
        if ($latest -and $latest -ne $current)
        {
            try
            {
                Install-Build $latest
                # Run the new copy of this script in case it changed too.
                $Mutex.ReleaseMutex()
                Start-Process powershell.exe -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$PSCommandPath`""
                exit
            }
            catch { }
        }
    }

    if ((Test-Path $Exe) -and -not (Get-Process DLMFlightBoard -ErrorAction SilentlyContinue))
    {
        Start-Process $Exe -WorkingDirectory $Dir
    }

    Start-Sleep -Seconds 60
    $minutes++
}
