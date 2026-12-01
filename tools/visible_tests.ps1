# Runs the tests and the docs check in a window of their own, so the run shows on the screen while someone else
# starts it (an AI's shell has no visible console): builds tests.exe, runs it in a new window that draws the progress
# bar and closes when it ends, then prints what it wrote and exits with its code. On a failure the window shows what failed and
# stays open until closed or a minute passes (never forever: a run started by an AI would hang).
#   powershell -File tools/visible_tests.ps1 [-Build release|debug] [-Arguments "--times name ..."]
# -InWindow and -Log are this script's own, for the part that runs inside the window.
param(
    [ValidateSet("release", "debug")] [string]$Build = "release",
    [string]$Arguments = "",
    [switch]$InWindow,
    [string]$Log = ""
)

$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;" + $env:PATH
# Below normal, so a call or a game in use keeps the CPU while the build and tests use every core; the window, ninja,
# the compilers and tests.exe started from here inherit it (Windows passes a below-normal class to child processes).
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$folder = Join-Path $root "build\$Build"

# How long the window stays open on a failure. No key closes it: the window takes the keyboard when it opens, so
# someone typing elsewhere would close it by accident. Its close button ends it early.
$failureSeconds = 60

if ($InWindow) {
    $host.UI.RawUI.WindowTitle = "Ocelot tests"
    $testArguments = @($Arguments -split " " | Where-Object { $_ -ne "" })
    & (Join-Path $folder "tests.exe") @testArguments *> $Log
    $code = $LASTEXITCODE
    # The docs check, the format check, the literal check, their tests, the personal check's and the fetch scripts' (docs/architecture/docs-check.md,
    # format-check.md, literal-check.md, personal-check.md, build.md) and the hooks' tests (docs/architecture/hooks.md) run too, into the same log:
    # any of them failing fails the run.
    $scripts = @("tools/docs_check.py", "tools/test_docs_check.py", "tools/format_check.py", "tools/test_format_check.py",
        "tools/literal_check.py", "tools/test_literal_check.py",
        "tools/test_personal_check.py", "tools/test_fetch.py", "tools/test_code_point_trie.py", "tools/test_generate_unicode.py",
        "tools/test_generate_break_machine.py", "tools/test_generate_encoding.py",
        "tools/test_convert_tokenizer_tests.py", "tools/test_convert_css_parsing_tests.py", "tools/test_generate_entities.py", "tools/test_generate_dom_names.py", "tools/test_dump_font.py",
        "tools/hooks/test_claude_hooks.py")
    foreach ($script in $scripts) {
        & python -I $script *>> $Log
        if ($code -eq 0) {
            $code = $LASTEXITCODE
        }
    }
    # Written before waiting: a window closed with its button reports its own exit code, not the tests'.
    Set-Content -Path "$Log.code" -Value $code
    if ($code -ne 0) {
        Get-Content $Log | Write-Host
        Write-Host ""
        Write-Host "Tests failed. Close this window, or it closes by itself in $failureSeconds s."
        Start-Sleep -Seconds $failureSeconds
    }
    exit $code
}

ninja -C $folder tests.exe
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

# Start-Process joins its arguments with spaces, so each value is quoted.
$log = Join-Path $env:TEMP "ocelot_tests.log"
$windowArguments = @("-NoProfile", "-File", ('"{0}"' -f $PSCommandPath), "-InWindow", "-Build", $Build,
    "-Log", ('"{0}"' -f $log), "-Arguments", ('"{0}"' -f $Arguments))
Remove-Item "$log.code" -ErrorAction SilentlyContinue
Start-Process powershell -ArgumentList $windowArguments -Wait
Get-Content $log
# No code file: the window was closed before the tests finished.
if (-not (Test-Path "$log.code")) {
    Write-Host "The test window was closed before the tests finished."
    exit 1
}
exit [int](Get-Content "$log.code")
