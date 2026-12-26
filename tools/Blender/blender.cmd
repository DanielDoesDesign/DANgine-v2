@echo off
setlocal
rem Blender for DANgine level authoring (installed outside the repository).
rem   No arguments: opens Blender, with online access on (--online-mode), so the MCP add-on can start
rem   its bridge (docs/DEVTOOLS.md "Blender MCP").
rem   With arguments: passes them to Blender, for example a headless export:
rem     tools\Blender\blender.cmd -b level.blend --python-exit-code 1 --python tools\Blender\export_level.py -- --out game\sandbox\assets\levels\level.glb
rem Edit BLENDER_EXE if Blender is installed elsewhere (docs/design/BLENDER.md names the version in use).
set "BLENDER_EXE=C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
if not exist "%BLENDER_EXE%" (
    echo Blender not found at "%BLENDER_EXE%". Edit %~f0 to point at blender.exe.
    exit /b 1
)
if "%~1"=="" (
    start "" "%BLENDER_EXE%" --online-mode
    exit /b
)
"%BLENDER_EXE%" %*
