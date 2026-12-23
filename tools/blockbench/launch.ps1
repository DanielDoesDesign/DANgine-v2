param([switch]$Debug, [switch]$Hidden)
# Starts the project's Blockbench (installed by setup.ps1). Its settings and plugins live in
# tools/blockbench/userdata, apart from any other Blockbench on this machine. The MCP plugin
# serves http://localhost:3000/bb-mcp once loaded (see README.md).
# -Debug opens a localhost-only DevTools port (9229) so tools can drive Blockbench's JS API.
# -Hidden (implies -Debug) hides its window: builds happen silently in the background.
# tools/blockbench/window.ps1 -Show brings the window back.
$root = $PSScriptRoot
$exe = Join-Path $root 'app\Blockbench.exe'
if (-not (Test-Path $exe)) { throw "Blockbench is not installed: run tools/blockbench/setup.ps1" }
$userData = Join-Path $root 'userdata'
New-Item -ItemType Directory -Force $userData | Out-Null
$arguments = @("--user-data-dir=`"$userData`"")
if ($Debug -or $Hidden) { $arguments += '--remote-debugging-port=9229', '--remote-debugging-address=127.0.0.1' }
if ($Hidden) { $arguments += '--disable-background-timer-throttling', '--disable-renderer-backgrounding' }
Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory (Join-Path $root '..\..\game\sandbox\assets\models')
if ($Hidden) {
    # Hide every Blockbench window through start-up: it shows its main window once the page has
    # loaded, so hiding once at the start is not enough.
    & (Join-Path $root 'window.ps1') -Hide -WaitSeconds 30 -KeepSeconds 25
}
