@echo off
setlocal
rem Use the Tools menu instead if the project is already open.
if not defined UE_ENGINE_DIR set "UE_ENGINE_DIR=D:\UE\UE_5.9\Engine"
set "PROJECT=%~dp0EmptyProject.uproject"
set "EDITOR=%UE_ENGINE_DIR%\Binaries\Win64\UnrealEditor.exe"
if not exist "%EDITOR%" (
    echo Set UE_ENGINE_DIR to your UE 5.9 Engine folder.
    pause
    exit /b 1
)
if not exist "%~dp0Binaries\Win64\UnrealEditor-SurvivorEditor.dll" (
    call "%UE_ENGINE_DIR%\Build\BatchFiles\Build.bat" EmptyProjectEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReloadFromIDE
    if errorlevel 1 (
        echo Build failed. Check the UnrealBuildTool log.
        pause
        exit /b 1
    )
)
"%EDITOR%" "%PROJECT%" -SurvivorAuthoring -NoLiveCoding %*
exit /b %errorlevel%
