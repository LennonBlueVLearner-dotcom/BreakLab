[CmdletBinding()]
param(
    [string]$Work, [string]$Package='', [string]$Engine=$env:UE59_ENGINE, [switch]$Automation,
    [string]$Sdk=$env:UE_SDKS_ROOT
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if(!$Work){$Work=Join-Path $root '.work'}
if(!$Package){$Package=Join-Path $root 'Dist\BurstLite-UE59-Win64.zip'}
if(!$Engine){
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object {Test-Path -LiteralPath "$_\Binaries\Win64\UnrealEditor-Cmd.exe"} | Select-Object -First 1
}
if(!$Engine){throw 'Pass -Engine <path to UE_5.9/Engine>.'}
if($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$exe=Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$trial=Join-Path ([IO.Path]::GetFullPath($Work)) ('Verify-'+[guid]::NewGuid().ToString('N').Substring(0,10))
New-Item -ItemType Directory -Path "$trial\Plugins","$trial\Tools","$trial\Temp" | Out-Null
$zip=[IO.Compression.ZipFile]::OpenRead($Package)
try{
    foreach($file in $zip.Entries){
        if($file.FullName -notmatch '^BurstLite/[a-zA-Z0-9_. \-/]+$' -or $file.FullName.Contains('..')){
            throw "Unexpected plugin entry $($file.FullName)"
        }
    }
}finally{$zip.Dispose()}
[IO.Compression.ZipFile]::ExtractToDirectory($Package,"$trial\Plugins")
foreach($asset in @('BP_BurstVase','BP_BurstWindow','BP_BurstAny','SM_SealedChest','SM_JadeWheel')){
    if(!(Test-Path -LiteralPath "$trial\Plugins\BurstLite\Content\Examples\$asset.uasset")){throw "Missing $asset"}
}
$proj=Join-Path $trial 'CheckBurst.uproject'
@{
    FileVersion=3
    EngineAssociation='5.9'
    Plugins=@(
        @{Name='BurstLite'; Enabled=$true},
        @{Name='ProceduralMeshComponent'; Enabled=$true},
        @{Name='AndroidFileServer'; Enabled=$false},
        @{Name='PythonScriptPlugin'; Enabled=$true; TargetAllowList=@('Editor')}
    )
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $proj -Encoding utf8NoBOM
Copy-Item -LiteralPath "$PSScriptRoot\kit.py" -Destination "$trial\Tools\kit.py"
$env:TEMP="$trial\Temp"
$env:TMP=$env:TEMP
$env:UE_LocalDataCachePath="$Work\DDC"
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',"$Work\DDC")
$flags=@($proj,'-run=pythonscript',"-script=$trial\Tools\kit.py",'-NullRHI','-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch',
         '-NoLiveCoding','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSteam','-NoSplash','-NoAnalytics',
         '-NoCrashDialog','-unattended','-NoSound','-CoreLimit=6',"-abslog=$trial\PluginCheck.log")
$launch=[System.Diagnostics.ProcessStartInfo]::new()
$launch.FileName=$exe
$launch.WorkingDirectory=$trial
$launch.UseShellExecute=$false
$launch.CreateNoWindow=$true
$launch.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
foreach($item in $flags){$launch.ArgumentList.Add($item)}
$child=[System.Diagnostics.Process]::Start($launch)
try{$child.WaitForExit(); $status=$child.ExitCode}finally{$child.Dispose()}
$log="$trial\PluginCheck.log"
$marks=@(Select-String -LiteralPath $log -Pattern 'BREAKLAB_(ASSETS_OK|BLUEPRINT)' | ForEach-Object {$_.Line})
if($status -ne 0 -or $marks.Count -ne 4 -or (Select-String -LiteralPath $log -Pattern 'LogPython: Error:|LogLinker: Error:|Failed to load /BurstLite/' -Quiet)){
    Select-String -LiteralPath $log -Pattern 'Error:|Warning: .*BurstLite|Failed to load' | Select-Object -First 8
    throw "Check $log. Exit $status"
}
$marks
if($Automation){
    $report="$trial\Automation"
    $launch.ArgumentList.Clear()
    foreach($item in $flags) {
        if($item -notmatch '^-(run=|script=|abslog=)'){$launch.ArgumentList.Add($item)}
    }
    foreach($item in @('-ExecCmds=Automation RunTests BurstLite','-TestExit=Automation Test Queue Empty',
         "-ReportExportPath=$report","-abslog=$trial\Tests.log")) { $launch.ArgumentList.Add($item) }
    $child=[System.Diagnostics.Process]::Start($launch)
    try{$child.WaitForExit(); $status=$child.ExitCode}finally{$child.Dispose()}
    if($status -ne 0 -or !(Test-Path -LiteralPath "$report\index.json")){throw "Check $trial\Tests.log"}
    $tests=(Get-Content -LiteralPath "$report\index.json" -Raw | ConvertFrom-Json).tests
    if($tests.Count -lt 7 -or ($tests | Where-Object { $_.state -ne 'Success' })) {throw "Check $report"}
    $descriptor=Get-Content -LiteralPath "$trial\Plugins\BurstLite\BurstLite.uplugin" -Raw | ConvertFrom-Json
    $modules=Get-Content -LiteralPath "$trial\Plugins\BurstLite\Binaries\Win64\UnrealEditor.modules" -Raw | ConvertFrom-Json
    [ordered]@{
        package=Split-Path -Leaf $Package
        sha256=(Get-FileHash -LiteralPath $Package -Algorithm SHA256).Hash.ToLowerInvariant()
        version=$descriptor.VersionName
        editorBuildId=$modules.BuildId
        host=Get-Content -LiteralPath $proj -Raw | ConvertFrom-Json
        assets=@($marks | ForEach-Object { $_ -replace '^.*LogPython: ','' })
        automation=@($tests | Select-Object fullTestPath,state,errors,warnings)
    } | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$trial\Standalone.json" -Encoding utf8NoBOM
    Write-Output "Standalone automation passed $($tests.Count) tests"
}
Write-Output "Standalone plugin verified in $trial"
