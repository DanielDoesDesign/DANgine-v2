@echo off
REM Path to Blender executable
set BLENDER_PATH="C:\Program Files\Blender Foundation\Blender 3.6\blender.exe"

REM Path to .blend file
set BLEND_FILE="C:\gamedev\ART\art_research\MyModel\New folder\Player_v5_Animated_Posed_DAN.blend"

REM Path to export script
set SCRIPT_FILE="C:\gamedev\ART\art_research\MyModel\New folder\rotation_render.py"

REM Run Blender in background mode
%BLENDER_PATH% -b %BLEND_FILE% -P %SCRIPT_FILE%

pause