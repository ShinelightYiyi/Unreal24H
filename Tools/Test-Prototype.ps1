#Requires -Version 7.0
param(
    [string] $Engine = $(if ($env:UE_ENGINE_DIR) { $env:UE_ENGINE_DIR } else { 'D:\UE\UE_5.9\Engine' }),
    [switch] $SkipBuild,
    [ValidateSet('Both','Room','Office')] [string] $Scene = 'Both'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = (Get-Item -LiteralPath "$root\EmptyProject.uproject").FullName
if (!$SkipBuild) {
    & "$Engine\Build\BatchFiles\Build.bat" EmptyProjectEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE) { throw "Editor compilation failed ($LASTEXITCODE)" }
}
function Invoke-SurvivorTests([string]$Map, [string]$Suite, [string]$LogName, [string[]]$Expected) {
    $log = Join-Path $root "Saved\Logs\$LogName.log"
    $arguments = @(
        ('"' + $project + '"'), "/Game/Survivor/Maps/$Map", '-game',
        '-RenderOffscreen', '-windowed', '-ResX=1440', '-ResY=810', '-ForceRes',
        '-unattended', '-nosplash', '-NoLiveCoding', '-NoSound', '-nop4', '-NoAnalytics',
        '-OfficeShots', '-OfficeClicks', '-NoCrashDialog', '-UTF8Output',
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        ('-ExecCmds="t.MaxFPS 30,Automation RunTests ' + $Suite + ';Quit"'),
        '-TestExit="Automation Test Queue Empty"', ('-abslog="' + $log + '"')
    )
    $process = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
    $results = Select-String -LiteralPath $log -Pattern 'Test Completed. Result=|OFFICE_HIT|ROOM_HIT|Error:|TEST COMPLETE.'
    $results | ForEach-Object { $_.Line }
    $passed = @(
        foreach ($result in $results) {
            if ($result.Line -match 'Test Completed\. Result=\{Success\}.*Path=\{(Survivor\.[^}]+)\}') { $Matches[1] }
        }
    )
    $missing = @($Expected | Where-Object { $_ -notin $passed })
    if ($missing.Count) { Write-Warning "Missing successful tests: $($missing -join ', ')" }
    $failed = $results.Line -match 'Error:|Test Completed\. Result=(?!\{Success\})'
    if ($process.ExitCode -or $missing.Count -or $failed -or !($results.Line -match 'TEST COMPLETE\. EXIT CODE: 0\b')) {
        throw "Prototype tests did not pass. See $log"
    }
    Write-Output "$Map - $($passed.Count) tests passed. Screenshots in $root\Saved\Screenshots"
}

if ($Scene -ne 'Room') {
    Invoke-SurvivorTests 'L_OfficePrototype' 'Survivor.Model.+Survivor.Play.+Survivor.Presentation.' 'OfficePlay' @(
        'Survivor.Model.PrinterBranches', 'Survivor.Model.Investigation', 'Survivor.Model.TimeAndSave',
        'Survivor.Model.RandomSignals', 'Survivor.Model.DiskRoundTrip', 'Survivor.Model.CommitContract',
        'Survivor.Model.SessionLifecycle', 'Survivor.Presentation.Routing', 'Survivor.Play.Walkthrough',
        'Survivor.Play.CueIntegration', 'Survivor.Model.PowerGrid', 'Survivor.Model.BoardAndRisk',
        'Survivor.Model.SurvivalDay', 'Survivor.Model.RoomInteractions', 'Survivor.Presentation.BuiltIn',
        'Survivor.Presentation.HourTransition',
        'Survivor.Model.ResourceEconomy', 'Survivor.Model.PassiveMonitors', 'Survivor.Model.ResourceBands', 'Survivor.Play.ResourceVisibility',
        'Survivor.Model.EventPlan', 'Survivor.Model.EventBranches', 'Survivor.Model.StoryVariables',
        'Survivor.Model.CaseGeneration','Survivor.Model.CaseInvestigation'
    )
}
if ($Scene -ne 'Office') {
    Invoke-SurvivorTests 'L_RoomBlockout' 'Survivor.Room.' 'RoomPlay' @(
        'Survivor.Room.Walkthrough', 'Survivor.Room.Configured', 'Survivor.Room.PrinterInspection','Survivor.Room.CaseView'
    )
}
