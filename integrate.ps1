# SPDX-License-Identifier: MIT OR Apache-2.0
# Stage only into a clean checkout of the tested revision. Never modify a running installation.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Checkout,[string]$PatchOut)
$ErrorActionPreference='Stop'
$pin='bf4b412ec7bbc18fe053818cda26f765a281c5ea'
$root=(Resolve-Path -LiteralPath $Checkout).Path
$head=git -C $root rev-parse HEAD
if($LASTEXITCODE -or $head -ne $pin){throw "Expected HuhDept/WinRust at $pin"}
$dirty=git -C $root status --porcelain
if($LASTEXITCODE -or $dirty){throw 'Use a clean checkout.'}
$dst=Join-Path $root 'plugins\winrust-storage'
if(Test-Path -LiteralPath $dst){throw 'Storage directory already exists.'}
$files='Cargo.toml','main.rs','build.rs','storage.cpp','treemap.h','navigation.h','display.h','dualsense.h','appearance.h','reports.h','duplicates.h','enumeration.h','storage.ico','storage.rc','LICENSE','LICENSE-MIT','LICENSE-APACHE','WinRust-MIT.txt'
foreach($file in $files){[void](Get-Item -LiteralPath (Join-Path $PSScriptRoot $file))}
if($PatchOut){
 $PatchOut=[IO.Path]::GetFullPath($PatchOut)
 if(Test-Path -LiteralPath $PatchOut){throw 'Choose an unused patch filename.'}
}
$patch=Join-Path $PSScriptRoot 'winrust.patch'
git -C $root apply --check $patch
if($LASTEXITCODE){throw 'Patch preflight failed.'}
git -C $root apply $patch
if($LASTEXITCODE){throw 'Patch failed.'}
New-Item -ItemType Directory -Path $dst | Out-Null
foreach($file in $files){Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $dst}
[IO.File]::AppendAllText("$dst\Cargo.toml","`n[lints]`nworkspace = true`n`n[dependencies]`nwinrust-common = { path = `"../../common`" }`n")
$build=[IO.File]::ReadAllText("$dst\build.rs")
[IO.File]::WriteAllText("$dst\build.rs",$build.Replace('// WINRUST_HOST_CONFIG','println!("cargo:rustc-cfg=winrust_host"); native.define("WINRUST_HOST", None);'))
if($PatchOut){
 # Isolated index preserves the user's actual staging area and includes the binary icon.
 $old=$env:GIT_INDEX_FILE
 $index=Join-Path $env:TEMP ("storage-index-"+[guid]::NewGuid())
 try{
  $env:GIT_INDEX_FILE=$index
  git -C $root read-tree HEAD
  if($LASTEXITCODE){throw 'Temporary index failed'}
  $touched=@(Get-Content $patch | Where-Object { $_.StartsWith('+++ b/') } | ForEach-Object { $_.Substring(6) })
  git -C $root add -- $touched
  if($LASTEXITCODE){throw 'Could not stage hooks'}
  $sources=@($files|ForEach-Object {"plugins/winrust-storage/$_"})
  git -C $root add -f -- $sources
  if($LASTEXITCODE){throw 'Could not stage Storage'}
  git -C $root diff --binary --cached "--output=$PatchOut" HEAD
  if($LASTEXITCODE){throw 'Patch generation failed'}
 }finally{
  $env:GIT_INDEX_FILE=$old
  if(Test-Path -LiteralPath $index){Remove-Item -LiteralPath $index}
 }
}
Write-Output 'Storage added to this checkout only. No installation performed.'
