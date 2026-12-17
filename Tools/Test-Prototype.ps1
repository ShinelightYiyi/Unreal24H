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
$expected = @(
    'Survivor.Model.PrinterBranches', 'Survivor.Model.Investigation', 'Survivor.Model.TimeAndSave',
    'Survivor.Model.RandomSignals', 'Survivor.Model.DiskRoundTrip', 'Survivor.Model.CommitContract',
    'Survivor.Model.SessionLifecycle', 'Survivor.Presentation.Routing', 'Survivor.Play.Walkthrough',
    'Survivor.Play.CueIntegration', 'Survivor.Model.PowerGrid', 'Survivor.Model.BoardAndRisk',
    'Survivor.Model.SurvivalDay'
)
$passed = @(
    foreach ($result in $results) {
        if ($result.Line -match 'Test Completed\. Result=\{Success\}.*Path=\{(Survivor\.[^}]+)\}') { $Matches[1] }
    }
)
$missing = @($expected | Where-Object { $_ -notin $passed })
if ($missing.Count) { Write-Warning "Missing successful tests: $($missing -join ', ')" }
$failed = $results.Line -match 'Error:|Test Completed\. Result=(?!\{Success\})'
if ($process.ExitCode -or $missing.Count -or $failed -or !($results.Line -match 'TEST COMPLETE\. EXIT CODE: 0\b')) {
    throw "Prototype tests did not pass. See $log"
}
Write-Output "$($passed.Count) tests passed. Screenshots in $root\Saved\Screenshots"
