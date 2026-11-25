# Runs the tests in a window of their own, so the run shows on the screen while someone else starts it (an AI's
# shell has no visible console): builds tests.exe, runs it in a new window that closes when it ends, then prints
# what it wrote and exits with its code.
#   powershell -File tools/visible_tests.ps1 [-Build release|debug] [-Arguments "name ..."]
param(
    [ValidateSet("release", "debug")] [string]$Build = "release",
    [string]$Arguments = ""
)

$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;" + $env:PATH
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$folder = Join-Path $root "build\$Build"

ninja -C $folder tests.exe
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

# The window runs the tests with their output going to a log; the progress bar is drawn on the window itself.
$log = Join-Path $env:TEMP "ocelot_tests.log"
$exe = Join-Path $folder "tests.exe"
$command = '$host.UI.RawUI.WindowTitle = ''Ocelot tests''; Set-Location ''{0}''; & ''{1}'' {2} *> ''{3}''; exit $LASTEXITCODE' -f $root, $exe, $Arguments, $log
$window = Start-Process powershell -ArgumentList "-NoProfile", "-Command", $command -PassThru -Wait
Get-Content $log
exit $window.ExitCode
