# Run from PowerShell with .\ue.ps1 help. No profile or global PATH edits required.
param(
    [ValidateSet('help','doctor','generate','check','build','open','play','play-gpt','test','walk-floor','test-controls','test-run','test-combat','test-office','test-death','test-local','test-gpt','package','package-team','mcp','tools','skills','log','smoke')]
    [string]$Action = 'help',
    [string]$Name,
    [string]$Json = '{}',
    [ValidateSet('Apartment','Backrooms')]
    [string]$TestMap = 'Apartment'
)

$ErrorActionPreference = 'Stop'
if ($Action -eq 'help') {
    @'
.\ue.cmd doctor                Verify local UE, C++, SDK, and Python installations
.\ue.cmd generate              Regenerate Visual Studio project files
.\ue.cmd check                 Resolve Editor rules and modules without linking
.\ue.cmd build [editor|game]   Build Win64 Development (default editor)
.\ue.cmd open                  Launch the interactive editor
.\ue.cmd play                  Play Tower on the Backrooms first floor
.\ue.cmd play apartment        Play the original apartment test floor
.\ue.cmd play-gpt [apartment]  Play with GPT phone dialogue (uses OpenAI API credits)
.\ue.cmd test [capture]        Test apartment sight, doors, navigation and camera
.\ue.cmd walk-floor [capture]  Also visit all six apartments and both landings
.\ue.cmd test-controls [capture]  Test v0.01 movement on the original controls map
.\ue.cmd test-run [capture]    Check a complete v0.11 offline run
.\ue.cmd test-combat [capture] Check tactics, reinforcements and escape offline
.\ue.cmd test-combat [capture] -TestMap Backrooms   Also supported by test-run and test-death
.\ue.cmd test-office [capture] Check Backrooms 104 throws, fixtures and restart offline
.\ue.cmd test-death [capture]  Check failure and the death screen
.\ue.cmd test-local [capture]  Validate the phone via local Ollama
.\ue.cmd test-gpt [capture]    Validate the phone via GPT (uses OpenAI API credits)
.\ue.cmd package               Cook and package a standalone Win64 build
.\ue.cmd package-team [label]  Build a Win64 relay client, optionally in a fresh subfolder
.\ue.cmd mcp                   Check the live project, tools, and UE skills
.\ue.cmd tools [filter]        List matching MCP toolsets
.\ue.cmd skills [filter]       List matching editor skills
.\ue.cmd mcp <method> [@file]  Invoke an MCP meta-tool with a UTF-8 JSON file
.\ue.cmd log [path]            Summarize a log (default Saved\Logs\ProjectSande.log)
.\ue.cmd smoke                 Check project assets in a headless editor commandlet
PowerShell 7 also accepts .\ue.ps1 mcp <method> '<JSON object>'.
'@
    exit 0
}

$project = Join-Path $PSScriptRoot 'ProjectSande.uproject'
$association = (Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).EngineAssociation
if ($association -ne '5.9') { throw "Expected UE 5.9, found EngineAssociation '$association'." }

$roots = @("$HOME\Epic Games\UE_$association", "$env:ProgramFiles\Epic Games\UE_$association")
if ($env:UE_ROOT) { $roots = @($env:UE_ROOT) }
$root = $roots | Where-Object { Test-Path -LiteralPath "$_\Engine\Build\Build.version" } | Select-Object -First 1
if (!$root) { throw 'Set $env:UE_ROOT to the UE_5.9 directory containing Engine.' }
$engine = Join-Path $root 'Engine'
$ver = Get-Content -LiteralPath "$engine\Build\Build.version" -Raw | ConvertFrom-Json
if ("$($ver.MajorVersion).$($ver.MinorVersion)" -ne $association) { throw "Wrong UE version at $root" }
$batch = "$engine\Build\BatchFiles\Build.bat"
$editor = "$engine\Binaries\Win64\UnrealEditor.exe"
$cmdEditor = "$engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$python = "$engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe"
$agent = "$engine\Extras\AgentTools"
$saved = "$PSScriptRoot\Saved\AgentTools"
# Keep the editor's MCP endpoint available while an uncooked game instance runs.
$gameOnly = '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
$target = @('ProjectSandeEditor','Win64','Development',"-Project=$project",'-WaitMutex')
if ($Action -in 'play-gpt','test-gpt') { . "$PSScriptRoot\Tools\Start-TowerGPT.ps1" }

switch ($Action) {
    'doctor' {
        Write-Output "UE $association.$($ver.PatchVersion) CL $($ver.Changelist)  $engine"
        foreach ($path in @($batch, $editor, $cmdEditor, $python, "$engine\Build\BatchFiles\RunUAT.bat",
                "$engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll", "$agent\mcp\mcp_smoke.py",
                "$agent\ue_log_digest.py", "$PSScriptRoot\.codex\config.toml", "$PSScriptRoot\Tools\ue_mcp.py")) {
            if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing $path" }
        }
        $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
        $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (!$vs) { throw 'Visual Studio C++ x64 tools not found.' }
        $sdkRoot = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
        $sdks = Get-ChildItem "$sdkRoot\Lib" -Directory | Where-Object {
            Test-Path -LiteralPath "$($_.FullName)\um\x64\kernel32.lib"
        }
        if (!$sdks) { throw 'Windows x64 SDK not found.' }
        Write-Output "MSVC  $vs"
        Write-Output "Windows SDK  $($sdks.Name -join ', ')"
        & $python -B -V
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
        Write-Output "UBT, UAT, Editor and AgentTools OK. Check the live editor with .\ue.cmd mcp"
    }
    'generate' {
        & $batch -ProjectFiles "-Project=$project" -Game -Engine -Installed
        exit $LASTEXITCODE
    }
    'check' {
        [void][IO.Directory]::CreateDirectory($saved)
        & $batch @target -Mode=JsonExport "-OutputFile=$saved\ProjectSandeEditor.json"
        exit $LASTEXITCODE
    }
    'build' {
        if ($Name -eq 'game') { $target[0] = 'ProjectSande' }
        elseif ($Name -and $Name -ne 'editor') { throw 'Use build editor or build game.' }
        & $batch @target
        exit $LASTEXITCODE
    }
    'open' {
        Start-Process -FilePath $editor -ArgumentList ('"{0}"' -f $project)
    }
    { $_ -in 'play','play-gpt' } {
        $flags = @(('"{0}"' -f $project))
        if ($Name -eq 'apartment') {
            $flags += '/Game/Tower/Maps/Lvl_Apartment'
        } elseif ($Name) {
            throw "Use $Action or $Action apartment."
        }
        $flags += @('-game', $gameOnly, '-windowed', '-ResX=1600', '-ResY=900', '-NoP4')
        if ($Action -eq 'play') {
            Start-Process -FilePath $editor -ArgumentList $flags
            break
        }
        [void](Start-TowerGPT -Executable $editor -ArgumentList $flags)
    }
    { $_ -in 'package','package-team' } {
        $out = Join-Path $PSScriptRoot 'Builds\Tower-0.11'
        if ($Action -eq 'package-team') {
            $out += '-Team'
            if ($Name) {
                if ($Name -notmatch '^[A-Za-z0-9][A-Za-z0-9_-]{0,39}$' -or $Name -eq 'Windows') { throw 'Invalid build label.' }
                $out = Join-Path $out $Name
            }
        }
        # Use the project MapsToCook list for both normal and team packages.
        & "$engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$project" -noP4 -unattended -utf8output -platform=Win64 -clientconfig=Development -build -cook -stage -pak -iostore -package -archive "-archivedirectory=$out" -prereqs -NoDebugInfo
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
        if (!(Test-Path -LiteralPath "$out\Windows\ProjectSande.exe")) { throw 'Missing packaged executable.' }
        if ($Action -eq 'package-team') {
            Copy-Item -LiteralPath "$PSScriptRoot\Tools\TeamRelay\Playtest.txt" -Destination "$out\Windows\Playtest.txt"
            $config = Join-Path $out 'Windows\ProjectSande\TowerTeam.json'
            if (!(Test-Path -LiteralPath $config)) {
                [IO.File]::WriteAllText($config, '{"endpoint":"","access":""}')
            }
            Write-Output "Team client: $out\Windows\ProjectSande.exe"
            Write-Output 'Connect the relay before distributing the playtest.'
            break
        }
        Copy-Item -LiteralPath "$PSScriptRoot\Tools\PlayTowerGPT.cmd","$PSScriptRoot\Tools\Start-TowerGPT.ps1" -Destination "$out\Windows"
        $guide = Join-Path $PSScriptRoot 'Tower-Guide.md'
        if (Test-Path -LiteralPath $guide -PathType Leaf) { Copy-Item -LiteralPath $guide -Destination "$out\Windows" }
        Write-Output "Tower v0.11  $out\Windows\ProjectSande.exe"
    }
    { $_ -in 'test', 'test-controls', 'walk-floor', 'test-run', 'test-combat', 'test-office', 'test-death', 'test-local', 'test-gpt' } {
        if ($Name -and $Name -ne 'capture') { throw "Use $Action or $Action capture." }
        $suite = if ($Action -eq 'test-controls') { 'Controls' } elseif ($Action -eq 'test-office') { 'Office' } elseif ($Action -in 'test-run','test-combat','test-death','test-local','test-gpt') { 'Run' } else { 'Apartment' }
        if ($TestMap -eq 'Backrooms' -and $Action -notin 'test-run','test-death','test-combat','test-office') {
            throw 'Use -TestMap Backrooms only with an offline run, death or combat test.'
        }
        $map = if ($suite -eq 'Controls') { 'Controls' } elseif ($suite -eq 'Office') { 'Backrooms' } else { $TestMap }
        $tag = 'TOWER_' + $suite.ToUpperInvariant() + '_TEST'
        $run = Join-Path $saved $(if ($suite -eq 'Run' -and $map -eq 'Backrooms') { 'RunBackrooms' } else { $suite })
        [void][IO.Directory]::CreateDirectory($run)
        $id = if ($Name) { 'Render' } else { 'Headless' }
        if ($Action -eq 'walk-floor') { $id = "Walk$id" }
        if ($suite -eq 'Run') { $id = "$Action-$id" }
        $log = "$run\$id.log"
        $flags = @(
            ('"{0}"' -f $project), "/Game/Tower/Maps/Lvl_$map", '-game', $gameOnly, '-AgentMode', '-unattended', '-NoSound', '-NoP4',
            "-Tower${suite}Test", '-ExitTimeout=600', '-NoProgressTimeout=360',
            ('-abslog="{0}"' -f $log), ('-ResultFile="{0}\{1}.json"' -f $run, $id)
        )
        if ($Action -eq 'walk-floor') { $flags += '-TowerWalkFloor' }
        if ($suite -eq 'Office') { $flags += @('-TowerOffline', '-TowerSeed=103') }
        if ($suite -eq 'Run') {
            $flags += '-TowerSeed=103'
            if ($Action -eq 'test-combat') { $flags += '-TowerCombatTest' }
            if ($Action -eq 'test-death') { $flags += '-TowerDeathTest' }
            if ($Action -in 'test-local','test-gpt') {
                $flags += '-TowerLLMTest'
            } else { $flags += '-TowerOffline' }
            if ($Action -eq 'test-local') {
                if ($env:TOWER_TEST_PORT) { $flags += "-TowerPort=$([int]$env:TOWER_TEST_PORT)" }
            }
        }
        if ($Name) {
            $flags += @('-TowerCapture','-windowed','-ForceRes','-ResX=1600','-ResY=900','-NoScreenMessages')
        } else { $flags += '-NullRHI' }
        Write-Output "$suite test  Lvl_$map  $log"
        if ($Action -eq 'test-gpt') {
            $process = Start-TowerGPT -Executable $cmdEditor -ArgumentList $flags -Hidden
        } else {
            $process = Start-Process -FilePath $cmdEditor -ArgumentList $flags -WindowStyle Hidden -PassThru
        }
        if (!$process.WaitForExit(660000)) {
            $process.Kill()
            throw "$suite test timed out. See $log"
        }
        $marker = Select-String -LiteralPath $log -SimpleMatch $tag | Select-Object -Last 1
        if ($marker) { Write-Output $marker.Line }
        if ($process.ExitCode -ne 0) { throw "$suite test exited $($process.ExitCode). See $log" }
        $result = Get-Content -LiteralPath "$run\$id.json" -Raw | ConvertFrom-Json
        if ($marker.Line -notlike "*$tag PASS*" -or $result.log.errors -gt 0) {
            throw "$suite test failed. See $log"
        }
        if ($suite -eq 'Run' -and $marker.Line -notlike "*map=/Game/Tower/Maps/Lvl_$map*") {
            throw "Missing test result on Lvl_$map. See $log"
        }
        if ($suite -eq 'Office' -and $marker.Line -notlike '*map=/Game/Tower/Maps/Lvl_Backrooms fixtures=4 restart=1*') {
            throw "Missing Backrooms fixture or restart result. See $log"
        }
        if ($Action -eq 'test-combat') {
            $combat = Select-String -LiteralPath $log -SimpleMatch 'TOWER_COMBAT_TEST PASS' | Select-Object -Last 1
            if (!$combat -or $marker.Line -notlike '*ending=combat*') { throw "Missing combat test result. See $log" }
            Write-Output $combat.Line
        }
        if ($Action -eq 'walk-floor') {
            $walk = Select-String -LiteralPath $log -SimpleMatch 'TOWER_WALK_FLOOR PASS' | Select-Object -Last 1
            if (!$walk) { throw "Missing full floor test result. See $log" }
            Write-Output $walk.Line
        }
    }
    'log' {
        if (!$Name) { $Name = "$PSScriptRoot\Saved\Logs\ProjectSande.log" }
        & $python -B "$agent\ue_log_digest.py" $Name
        exit $LASTEXITCODE
    }
    'smoke' {
        $run = Join-Path $saved ("Smoke-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
        [void][IO.Directory]::CreateDirectory($run)
        $log = "$run\editor.log"
        $report = "$run\result.json"
        $flags = @(
            ('"{0}"' -f $project), '-AgentMode', '-unattended', '-NullRHI', '-NoSound', '-NoP4',
            '-ExitTimeout=180', '-NoProgressTimeout=90', '-run=pythonscript',
            ('-script="{0}\Tools\smoke.py"' -f $PSScriptRoot), ('-abslog="{0}"' -f $log),
            ('-ResultFile="{0}"' -f $report)
        )
        Write-Output "Smoke log  $log"
        $process = Start-Process -FilePath $cmdEditor -ArgumentList $flags -WindowStyle Hidden -PassThru
        if (!$process.WaitForExit(240000)) {
            $process.Kill()
            throw "Smoke commandlet timed out. See $log"
        }
        if ($process.ExitCode -ne 0) { throw "Smoke commandlet exited $($process.ExitCode). See $log" }
        $result = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $marker = Select-String -LiteralPath $log -SimpleMatch 'SANDE_SMOKE_OK ' | Select-Object -Last 1
        if (!$marker -or $result.reason -ne 'ok' -or $result.exit_code -ne 0 -or $result.log.errors -gt 0) {
            throw "Smoke verification failed. See $report and $log"
        }
        Write-Output $marker.Line
    }
    default {
        # Pipe JSON as UTF-8 to preserve nested quotes in Windows PowerShell 5.1.
        if ($Json.StartsWith('@')) {
            $Json = Get-Content -LiteralPath $Json.Substring(1) -Raw -Encoding UTF8
        }
        $OutputEncoding = [Text.UTF8Encoding]::new($false)
        $Json | & $python -B -X utf8 "$PSScriptRoot\Tools\ue_mcp.py" "$agent\mcp" $Action.ToLowerInvariant() $Name
        exit $LASTEXITCODE
    }
}
