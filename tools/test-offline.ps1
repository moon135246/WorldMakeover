# No game, third-party mods, online data or global input.
[CmdletBinding()]
param([string]$OutputRoot)
$ErrorActionPreference='Stop'
$root=Split-Path -LiteralPath $PSScriptRoot
if(!$OutputRoot){$OutputRoot=Join-Path $root 'build/tests'}
if(![IO.Path]::IsPathFullyQualified($OutputRoot)){throw 'OutputRoot must be an absolute path'}
$out=Join-Path $OutputRoot ('WorldMakeover-Offline-'+[guid]::NewGuid().ToString('N'))
$old=$env:TEMP,$env:TMP,$env:WMP_OUT,$env:WMP_TEST
try{
    $env:WMP_TEST=$out
    $env:WMP_OUT=Join-Path $out 'objects'
    $env:TEMP=$env:TMP=Join-Path $out 'tmp'
    New-Item -ItemType Directory -Path $env:TEMP -Force|Out-Null
    Write-Output "Output $out"
    & (Join-Path $PSScriptRoot 'build-plugin.cmd') --test-only
    if($LASTEXITCODE){throw "Build failed ($LASTEXITCODE)"}
    & (Join-Path $PSScriptRoot 'test-offline.cmd')
    if($LASTEXITCODE){throw "Test failed ($LASTEXITCODE). Logs in $out"}
    $logs=@(Get-ChildItem -LiteralPath $out -Directory -Filter 'test_*' | ForEach-Object {Join-Path $_.FullName 'results.log'})
    if($logs.Count -ne 11){throw 'Missing test logs'}
    foreach($log in $logs){
        if(!(Test-Path -LiteralPath $log -PathType Leaf) -or !(Get-Item -LiteralPath $log).Length){
            throw "Missing or empty test log: $log"
        }
    }
    Write-Output "PASS all eleven suites. Reports in $out"
}finally{
    $env:TEMP,$env:TMP,$env:WMP_OUT,$env:WMP_TEST=$old
}
