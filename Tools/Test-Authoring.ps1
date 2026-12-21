#Requires -Version 7.0
param(
    [string] $Engine = $(if ($env:UE_ENGINE_DIR) { $env:UE_ENGINE_DIR } else { 'D:\UE\UE_5.9\Engine' }),
    [switch] $SkipBuild,
    [switch] $ExportDefaults
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = (Get-Item -LiteralPath "$root\EmptyProject.uproject").FullName
if (!$SkipBuild) {
    & "$Engine\Build\BatchFiles\Build.bat" EmptyProjectEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE) { throw "Editor compilation failed ($LASTEXITCODE)" }
}

# EditorContext requires a separate editor process. Never run this suite with -game.
$log = Join-Path $root "Saved\Logs\Authoring-$(Get-Date -Format 'yyyyMMdd-HHmmss-fff')-$PID.log"
$arguments = @(
    ('"' + $project + '"'), '/Engine/Maps/Entry',
    '-RenderOffscreen', '-unattended', '-nosplash', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-NoAnalytics', '-NoCrashDialog', '-NoRestoreOpenAssetTabs', '-UTF8Output',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
    '-ExecCmds="t.MaxFPS 30,Automation RunTests Survivor.Authoring.;Quit"',
    '-TestExit="Automation Test Queue Empty"', ('-abslog="' + $log + '"')
)
if ($ExportDefaults) { $arguments += @('-AuthoringExportDefaults','-SurvivorAuthoring','-NoSaveLayout') }
Write-Output "Testing Survivor.Authoring in an isolated editor. Log $log"
$process = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
if (!(Test-Path -LiteralPath $log -PathType Leaf)) {
    throw "Editor exited with code $($process.ExitCode) without writing $log"
}

$results = Select-String -LiteralPath $log -Pattern 'Test Completed\. Result=|Error:|TEST COMPLETE\.'
$results | ForEach-Object { $_.Line }
$passed = @(
    foreach ($result in $results) {
        if ($result.Line -match 'Test Completed\. Result=\{Success\}.*Path=\{(Survivor\.Authoring\.[^}]+)\}') {
            $Matches[1]
        }
    }
)
$expected = @(
    'Survivor.Authoring.Workbench', 'Survivor.Authoring.Draft', 'Survivor.Authoring.IsolatedSave',
    'Survivor.Authoring.Simulation', 'Survivor.Authoring.Snapshot',
    'Survivor.Authoring.CaseGraph', 'Survivor.Authoring.CasePlayback',
    'Survivor.Authoring.CaseInvestigation', 'Survivor.Authoring.CaseLinks'
)
$missing = @($expected | Where-Object { $_ -notin $passed })
if ($missing.Count) { Write-Warning "Missing successful tests: $($missing -join ', ')" }
$failed = $results.Line -match 'Error:|Test Completed\. Result=(?!\{Success\})'
if ($process.ExitCode -or $missing.Count -or $failed -or !($results.Line -match 'TEST COMPLETE\. EXIT CODE: 0\b')) {
    throw "Authoring tests did not pass. See $log"
}
Write-Output "Survivor.Authoring - $($passed.Count) tests passed."
