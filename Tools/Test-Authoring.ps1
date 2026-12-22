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
    'Survivor.Authoring.Simulation', 'Survivor.Authoring.Snapshot', 'Survivor.Authoring.ResourceDefaults',
    'Survivor.Authoring.CaseGraph', 'Survivor.Authoring.CasePlayback',
    'Survivor.Authoring.CaseInvestigation', 'Survivor.Authoring.CaseLinks', 'Survivor.Authoring.RoomDefaults'
)
$missing = @($expected | Where-Object { $_ -notin $passed })
if ($missing.Count) { Write-Warning "Missing successful tests: $($missing -join ', ')" }
$failed = $results.Line -match 'Error:|Test Completed\. Result=(?!\{Success\})'
if ($process.ExitCode -or $missing.Count -or $failed -or !($results.Line -match 'TEST COMPLETE\. EXIT CODE: 0\b')) {
    throw "Authoring tests did not pass. See $log"
}
Write-Output "Survivor.Authoring - $($passed.Count) tests passed."

if (!$ExportDefaults) { return }

# Run the client-only check after the editor has closed. The token selects both
# the one-shot room file and the sandbox session before the normal save is read.
$folder = Join-Path $root 'Saved\Authoring'
$defaults = Get-Content -LiteralPath (Join-Path $folder 'Defaults.json') -Raw -Encoding utf8 |
    ConvertFrom-Json -AsHashtable -Depth 100
if ($defaults.formatVersion -ne 3 -or !$defaults.room) { throw 'Expected a v3 export with a room profile.' }
$room = $defaults.room
$desk = @($room.Transitions | Where-Object { $_.CameraId -eq 'Desk' })
$door = @($room.Transitions | Where-Object { $_.CameraId -eq 'Door' })
if ($room.Transitions.Count -ne 2 -or $desk.Count -ne 1 -or $door.Count -ne 1 -or
    $desk[0].ReturnView -ne 'Door' -or $door[0].ReturnView -ne 'Desk') {
    throw 'The exported room needs exactly two camera views, Desk and Door, linked both ways.'
}
$desk[0].FieldOfView = 68

# Portable cue references are asset names, not loadable object paths. Isolate
# this probe from custom clips and from any edits to the original sample.
$room.Cues = @{
    PrinterInspection = @{
        bEnabled = $true; bBuiltIn = $true; Hook = 'StationOpened'; MatchId = 'Printer'
        CameraId = 'Desk'; FieldOfView = 52; BlendSeconds = 0.12; HoldSeconds = 0.32
        FlashStrength = 0.12; TimeoutSeconds = 2; bOncePerRun = $true; bSkippable = $true
    }
}
$token = [guid]::NewGuid().ToString('N')
$preview = Join-Path $folder "Rehearsal-$token.json"
$clientLog = Join-Path $root "Saved\Logs\Rehearsal-$token.log"
$clientArguments = @(
    ('"' + $project + '"'), '/Game/Survivor/Maps/L_RoomBlockout', '-game',
    '-OfficeClicks', "-RoomPreview=$token", '-RoomCamera=Desk', '-RoomCue=PrinterInspection',
    '-RenderOffscreen', '-windowed', '-ResX=1440', '-ResY=810', '-ForceRes',
    '-unattended', '-nosplash', '-NoLiveCoding', '-NoSound', '-NoP4', '-NoAnalytics',
    '-NoCrashDialog', '-UTF8Output',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
    '-ExecCmds="t.MaxFPS 30,Automation RunTests Survivor.Rehearsal.Profile;Quit"',
    '-TestExit="Automation Test Queue Empty"', ('-abslog="' + $clientLog + '"')
)
Write-Output "Testing Survivor.Rehearsal.Profile in an isolated client. Log $clientLog"
try {
    ConvertTo-Json -InputObject $room -Depth 100 | Set-Content -LiteralPath $preview -Encoding utf8NoBOM
    $client = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $clientArguments -WindowStyle Hidden -PassThru -Wait
    if (!(Test-Path -LiteralPath $clientLog -PathType Leaf)) {
        throw "Client exited with code $($client.ExitCode) without writing $clientLog"
    }
    $lines = @(Select-String -LiteralPath $clientLog -Pattern 'ROOM_PREVIEW|ROOM_REHEARSAL_READY|Test Completed\. Result=|Error:|TEST COMPLETE\.' |
        ForEach-Object { $_.Line })
    $lines | Write-Output
    if ($client.ExitCode -or (Test-Path -LiteralPath $preview) -or
        ($lines -match 'Error:|Test Completed\. Result=(?!\{Success\})') -or
        !($lines -match 'Test Completed\. Result=\{Success\}.*Path=\{Survivor\.Rehearsal\.Profile\}') -or
        !($lines -match 'TEST COMPLETE\. EXIT CODE: 0\b')) {
        throw "Room rehearsal did not pass. See $clientLog"
    }
    Write-Output 'Survivor.Rehearsal.Profile passed.'
}
finally {
    if (Test-Path -LiteralPath $preview -PathType Leaf) { Remove-Item -LiteralPath $preview }
}
