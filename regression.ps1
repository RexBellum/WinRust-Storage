# SPDX-License-Identifier: MIT OR Apache-2.0
# Exercise the real window and scan lifecycle with a known tree, including long Unicode paths.
$ErrorActionPreference='Stop'
$base=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$name='WinRust-test-'+[guid]::NewGuid().ToString('N')
$fixture=[IO.Path]::GetFullPath((Join-Path $base $name))
if([IO.Path]::GetFileName($fixture) -ne $name -or (Test-Path -LiteralPath $fixture)){throw 'Invalid fixture'}
[void][IO.Directory]::CreateDirectory($fixture)
try {
 [void][IO.Directory]::CreateDirectory("$fixture\empty")
 [IO.File]::WriteAllBytes("$fixture\empty.bin",[byte[]]::new(0))
 # Exceed the 1,000-file ranking limit and span multiple 512-entry scanner batches.
 for($i=0;$i -lt 1088;$i++){
  [IO.File]::WriteAllBytes("$fixture\file-$i.BIN",[byte[]]::new(60))
 }
 # Force the live map to combine folders beyond its 32 largest blocks.
 for($i=0;$i -lt 64;$i++){
  $folder=Join-Path $fixture "group $i"
  [void][IO.Directory]::CreateDirectory($folder)
  [IO.File]::WriteAllBytes("$folder\test.TmP",[byte[]]::new(8))
 }
 $long=$fixture
 for($i=0;$i -lt 12;$i++){$long=Join-Path $long ('nested-directory-'+[char]0x03BB+'-'+$i)}
 [void][IO.Directory]::CreateDirectory("\\?\$long")
 [IO.File]::WriteAllBytes("\\?\$long\no-extension",[byte[]]::new(16))
 $proc=Start-Process "$PSScriptRoot\winrust-storage.exe" -ArgumentList ('--regression "'+$fixture+'"') -WindowStyle Hidden -PassThru
 if(!$proc.WaitForExit(60000)){ $proc.Kill();$proc.WaitForExit();throw 'Regression timed out' }
 if($proc.ExitCode -ne 0){throw "Regression failed at check $($proc.ExitCode)"}
 Write-Output 'PASS: scan lifecycle, long paths, totals, navigation state, resizing, rendering and close'
}finally{
 if([IO.Path]::GetFullPath((Join-Path $base $name)) -eq $fixture -and [IO.Path]::GetFileName($fixture) -eq $name){
 [IO.Directory]::Delete("\\?\$fixture",$true)
 }
}
