@echo off
setlocal
rem Standalone editor game, without switching maps in an existing editor.
if not defined UE_ENGINE_DIR set "UE_ENGINE_DIR=D:\UE\UE_5.9\Engine"
set "PROJECT=%~dp0EmptyProject.uproject"
set "EDITOR=%UE_ENGINE_DIR%\Binaries\Win64\UnrealEditor.exe"
if not exist "%EDITOR%" (
    echo Set UE_ENGINE_DIR to your UE 5.9 Engine folder.
    pause
    exit /b 1
)
if not exist "%~dp0Binaries\Win64\UnrealEditor-EmptyProject.dll" (
    call "%UE_ENGINE_DIR%\Build\BatchFiles\Build.bat" EmptyProjectEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReloadFromIDE
    if errorlevel 1 (
        echo Build failed. Check the UnrealBuildTool log.
        pause
        exit /b 1
    )
)
"%EDITOR%" "%PROJECT%" /Game/Survivor/Maps/L_OfficePrototype -game -windowed -ResX=1440 -ResY=810 -NoLiveCoding -nosplash -nop4 -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False -abslog="%~dp0Saved\Logs\OfficePrototype.log" %*
exit /b %errorlevel%
