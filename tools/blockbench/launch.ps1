param([switch]$Debug)
# Starts the project's Blockbench (installed by setup.ps1). Its settings and plugins live in
# tools/blockbench/userdata, apart from any other Blockbench on this machine. The MCP plugin
# serves http://localhost:3000/bb-mcp once loaded (see README.md).
# -Debug opens a localhost-only DevTools port (9229) so tools can drive Blockbench's JS API.
$root = $PSScriptRoot
$exe = Join-Path $root 'app\Blockbench.exe'
if (-not (Test-Path $exe)) { throw "Blockbench is not installed: run tools/blockbench/setup.ps1" }
$userData = Join-Path $root 'userdata'
New-Item -ItemType Directory -Force $userData | Out-Null
$arguments = @("--user-data-dir=`"$userData`"")
if ($Debug) { $arguments += '--remote-debugging-port=9229', '--remote-debugging-address=127.0.0.1' }
Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory (Join-Path $root '..\..\game\sandbox\assets\models')
