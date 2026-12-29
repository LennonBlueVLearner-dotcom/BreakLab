[CmdletBinding()]
param(
    [ValidateSet('Build','Game','Art','Run','Pack','Test','Input','Shots','Motion','Movie','Perf','Soak','Crowd','Impact','EditorTest','VerifyKit','Models','ObjectTest','ObjectFallback','ObjectAsync','ObjectShots','ObjectMovie','ObjectPerf','ObjectInput')]
    [string]$Mode='Build',
    [string]$Engine=$env:UE59_ENGINE, [string]$Sdk=$env:UE_SDKS_ROOT,
    [string]$Work='', [int]$Jobs=4, [int]$Width=1600, [int]$Height=900,
    [switch]$Packed, [string]$Extra='', [string]$Tag='', [string]$ProjectRoot='',
    [string]$PackRoot=''
)
$ErrorActionPreference='Stop'
$root=if($ProjectRoot){$ProjectRoot}else{Split-Path -Parent $PSScriptRoot}
if(!$Work){$Work=Join-Path $root '.work'}
$Work=[IO.Path]::GetFullPath($Work)
$proj=Join-Path $root 'BreakLab.uproject'
if(!(Test-Path -LiteralPath $proj)){throw "Invalid project path $proj"}
if(!$Engine){
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object {Test-Path -LiteralPath "$_\Binaries\Win64\UnrealEditor-Cmd.exe"} | Select-Object -First 1
}
if(!$Engine -and !$Packed){throw 'Pass -Engine <path to UE_5.9/Engine>.'}
if($Sdk){$env:UE_SDKS_ROOT=$Sdk}
New-Item -ItemType Directory -Force -Path "$Work\Temp","$Work\DDC","$Work\Output" | Out-Null
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
$env:UE_LocalDataCachePath="$Work\DDC"
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',"$Work\DDC")
function Build-BreakTarget([string]$Name) {
    & "$Engine\Build\BatchFiles\Build.bat" $Name Win64 Development "-Project=$proj" "-Log=$Work\UBT-$Name.log" -WaitMutex -NoUBA -NoUBALocal -NoHotReload -NoHotReloadFromIDE -NoXGE "-MaxParallelActions=$Jobs"
    if($LASTEXITCODE -ne 0){throw "UnrealBuildTool failed with code $LASTEXITCODE"}
}
if($Mode -eq 'Build'){Build-BreakTarget BreakLabEditor; exit 0}
if($Mode -eq 'Game'){Build-BreakTarget BreakLab; exit 0}
if($Mode -eq 'Pack'){
    Build-BreakTarget BreakLabEditor
    Build-BreakTarget BreakLab
    & "$Engine\Build\BatchFiles\RunUAT.bat" -WaitForUATMutex BuildCookRun "-project=$proj" -platform=Win64 -clientconfig=Development -skipbuild -skipbuildeditor -cook -stage -pak -package -map=/Engine/Maps/Entry -archive "-archivedirectory=$Work\Pack" -nop4 -unattended -utf8output -nodebuginfo '-additionalcookeroptions=-NoZenAutoLaunch -DDC=(Local)'
    exit $LASTEXITCODE
}
$label=if($Packed){"Pack$Mode$Tag"}else{"$Mode$Tag"}
$log="$Work\$label.log"
$dest="$Work\Output\$label"
if($Packed){
    if(!$PackRoot){$PackRoot="$Work\Pack\Windows"}
    $exe="$PackRoot\BreakLab\Binaries\Win64\BreakLab.exe"
    $flags=@()
}else{
    $exe="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $flags=@($proj,'-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch','-NoLiveCoding','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSteam','-CoreLimit=8')
}
$flags+=@('-NoSplash','-NoAnalytics','-NoCrashDialog',"-abslog=$log")
$marker='BREAKLAB_PASS'
if($Mode -in 'Art','VerifyKit','Models'){
    if($Packed){throw "Editor required"}
    $job=if($Mode -eq 'Art'){'materials'}elseif($Mode -eq 'Models'){'models'}else{'kit'}
    $flags+=@('-run=pythonscript',"-script=$root\Tools\$job.py",'-AllowCommandletRendering','-RenderOffscreen','-unattended','-NoSound','-d3d11')
    if($Mode -eq 'Art'){$flags+='-BurstAuthoring'}
    $marker='BREAKLAB_ASSETS_OK'
}elseif($Mode -eq 'EditorTest'){
    $flags+=@('-NullRHI','-unattended','-NoSound','-ExecCmds=Automation RunTests BurstLite','-TestExit=Automation Test Queue Empty',"-ReportExportPath=$dest")
    $marker='Test Completed. Result={Success}'
}else{
    $flags+=@('-game','-windowed','-ForceRes',"-ResX=$Width","-ResY=$Height",'-NoScreenMessages','-NoVSync')
    if($Mode -in 'Test','Soak','ObjectFallback'){$flags+='-NullRHI'}else{$flags+='-d3d11'}
    if($Mode -ne 'Run'){
        New-Item -ItemType Directory -Path $dest -Force | Out-Null
        $flags+=@('-unattended','-RenderOffscreen','-NoSound','-benchmark','-fps=60',"-BreakRun=$Mode","-BreakOut=$dest",'-ExecCmds=t.MaxFPS 0')
    }
}
if($Extra){$flags+=$Extra.Split(' ',[StringSplitOptions]::RemoveEmptyEntries)}
if($Mode -eq 'Run'){ & $exe @flags; exit $LASTEXITCODE }
$launch=[System.Diagnostics.ProcessStartInfo]::new()
$launch.FileName=$exe
$launch.WorkingDirectory=Split-Path -Parent $exe
$launch.UseShellExecute=$false
$launch.CreateNoWindow=$true
$launch.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
foreach($item in $flags){$launch.ArgumentList.Add($item)}
$child=[System.Diagnostics.Process]::Start($launch)
try{$child.WaitForExit(); $status=$child.ExitCode}finally{$child.Dispose()}
if((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -Pattern 'Failed to compile Material [^\r\n]*M_BL_|M_BL_[^\r\n]*Failed to compile Material|LogPython: Error:|LogAutomationController: Error:|BREAKLAB_FAIL' -Quiet)){
    Select-String -LiteralPath $log -Pattern 'Failed to compile Material [^\r\n]*M_BL_|M_BL_[^\r\n]*Failed to compile Material|LogPython: Error:|LogAutomationController: Error:|BREAKLAB_FAIL' -Context 0,3 | Select-Object -First 8
    throw "Material, runtime or automation failure. Check $log"
}
if($status -ne 0 -or !(Test-Path -LiteralPath $log) -or !(Select-String -LiteralPath $log -SimpleMatch $marker -Quiet)){
    if(Test-Path -LiteralPath $log){Get-Content -LiteralPath $log -Tail 40}
    throw "Check $log, status $status"
}
if($Mode -eq 'EditorTest'){
    $report=Join-Path $dest 'index.json'
    if(!(Test-Path -LiteralPath $report)){throw "Missing $report"}
    $tests=@((Get-Content -LiteralPath $report -Raw | ConvertFrom-Json).tests)
    if($tests.Count -lt 7 -or ($tests | Where-Object { $_.state -ne 'Success' })) {throw "Check $report"}
    Write-Output "Burst Lite automation passed $($tests.Count) tests"
}elseif($Mode -notin 'Art','VerifyKit','Models'){
    $csv=Join-Path $dest 'checks.csv'
    if(!(Test-Path -LiteralPath $csv)){throw "Missing $csv"}
    $checks=@(Import-Csv -LiteralPath $csv)
    if(!$checks.Count -or ($checks | Where-Object { $_.pass -ne '1' })){throw "Check $csv"}
}
Select-String -LiteralPath $log -Pattern 'BREAKLAB_|BurstLite\..*Result' | ForEach-Object {$_.Line}
