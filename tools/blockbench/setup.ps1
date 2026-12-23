# Installs Blockbench (latest official release, native ARM64 or x64) into tools/blockbench/app and
# fetches the Blockbench MCP plugin (jasonjgardner/blockbench-mcp-plugin) into tools/blockbench/plugins.
# Re-run to update. Nothing here is committed except the scripts (see .gitignore).
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$app = Join-Path $root 'app'
$downloads = Join-Path $root 'downloads'
$plugins = Join-Path $root 'plugins'
New-Item -ItemType Directory -Force $downloads, $plugins | Out-Null

# The CPU itself (an emulated x64 PowerShell reports AMD64 in PROCESSOR_ARCHITECTURE): 12 = ARM64.
$arch = if ((Get-CimInstance Win32_Processor | Select-Object -First 1).Architecture -eq 12) { 'arm64' } else { 'x64' }
$release = Invoke-RestMethod 'https://api.github.com/repos/JannisX11/blockbench/releases/latest'
$asset = $release.assets | Where-Object { $_.name -match "^Blockbench_${arch}_[\d.]+\.exe$" } | Select-Object -First 1
if (-not $asset) { throw "no Windows $arch installer in Blockbench $($release.tag_name)" }
$installer = Join-Path $downloads $asset.name
if (-not (Test-Path $installer)) {
    Write-Host "Downloading $($asset.name) ($([math]::Round($asset.size / 1MB)) MB)..."
    Invoke-WebRequest $asset.browser_download_url -OutFile $installer
}
Write-Host "Installing Blockbench $($release.tag_name) into $app ..."
Start-Process -FilePath $installer -ArgumentList '/S', "/D=$app" -Wait
if (-not (Test-Path (Join-Path $app 'Blockbench.exe'))) { throw "install did not produce $app\Blockbench.exe" }

$plugin = Invoke-RestMethod 'https://api.github.com/repos/jasonjgardner/blockbench-mcp-plugin/releases/latest'
$js = $plugin.assets | Where-Object { $_.name -eq 'mcp.js' } | Select-Object -First 1
Invoke-WebRequest $js.browser_download_url -OutFile (Join-Path $plugins 'mcp.js')
Write-Host "MCP plugin $($plugin.tag_name) -> $plugins\mcp.js"
Write-Host "Done. Start it with tools/blockbench/launch.ps1"
