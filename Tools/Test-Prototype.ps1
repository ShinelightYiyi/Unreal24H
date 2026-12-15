#Requires -Version 7.0
param(
    [string] $Engine = $(if ($env:UE_ENGINE_DIR) { $env:UE_ENGINE_DIR } else { 'D:\UE\UE_5.9\Engine' }),
    [switch] $SkipBuild
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = (Get-Item -LiteralPath "$root\EmptyProject.uproject").FullName
if (!$SkipBuild) {
    & "$Engine\Build\BatchFiles\Build.bat" EmptyProjectEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE) { throw "Editor compilation failed ($LASTEXITCODE)" }
}
$log = Join-Path $root 'Saved\Logs\OfficePlay.log'
$arguments = @(
    ('"' + $project + '"'), '/Game/Survivor/Maps/L_OfficePrototype', '-game',
    '-RenderOffscreen', '-windowed', '-ResX=1440', '-ResY=810', '-ForceRes',
    '-unattended', '-nosplash', '-NoLiveCoding', '-NoSound', '-nop4', '-NoAnalytics',
    '-OfficeShots', '-OfficeClicks', '-NoCrashDialog', '-UTF8Output',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
    '-ExecCmds="t.MaxFPS 30,Automation RunTests Survivor.;Quit"',
    '-TestExit="Automation Test Queue Empty"', ('-abslog="' + $log + '"')
)
$process = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -WindowStyle Hidden -PassThru
$process.WaitForExit()
$results = Select-String -LiteralPath $log -Pattern 'Test Completed. Result=|OFFICE_HIT|Error:|TEST COMPLETE.'
$results | ForEach-Object { $_.Line }
$passed = @($results | Where-Object { $_.Line -match 'Result=\{Success\}.*Path=\{Survivor\.' })
if ($process.ExitCode -or $passed.Count -lt 6 -or ($results.Line -match 'Error:')) {
    throw "Prototype tests did not pass. See $log"
}
Write-Output "$($passed.Count) tests passed. Screenshots in $root\Saved\Screenshots"
