# Starts the project's Blockbench (installed by setup.ps1). Its settings and plugins live in
# tools/blockbench/userdata, apart from any other Blockbench on this machine. The MCP plugin
# serves http://localhost:3000/bb-mcp once loaded (see README.md).
$root = $PSScriptRoot
$exe = Join-Path $root 'app\Blockbench.exe'
if (-not (Test-Path $exe)) { throw "Blockbench is not installed: run tools/blockbench/setup.ps1" }
$userData = Join-Path $root 'userdata'
New-Item -ItemType Directory -Force $userData | Out-Null
Start-Process -FilePath $exe -ArgumentList "--user-data-dir=`"$userData`"" -WorkingDirectory (Join-Path $root '..\..\game\sandbox\assets\models')
