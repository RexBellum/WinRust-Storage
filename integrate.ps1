# SPDX-License-Identifier: MIT OR Apache-2.0
# Modify only a clean, pinned WinRust checkout. The patch registers the optional component.
param([Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Checkout).Path
$tag=git -C $root describe --tags --exact-match HEAD
if($LASTEXITCODE -or $tag -ne 'v0.9.1'){throw 'Use a clean WinRust v0.9.1 checkout.'}
$dirty=git -C $root status --porcelain
if($LASTEXITCODE -or $dirty){throw 'Use a clean working tree.'}
$dst=Join-Path $root 'plugins\winrust-storage'
if(Test-Path -LiteralPath $dst){throw 'Plugin directory already exists.'}
git -C $root apply --check "$PSScriptRoot\winrust.patch"
if($LASTEXITCODE){throw 'Patch check failed.'}
git -C $root apply "$PSScriptRoot\winrust.patch"
if($LASTEXITCODE){throw 'Patch failed.'}
New-Item -ItemType Directory -Path $dst | Out-Null
foreach($file in 'Cargo.toml','main.rs','build.rs','storage.cpp','LICENSE','LICENSE-MIT','LICENSE-APACHE','WinRust-MIT.txt'){
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $dst
}
Write-Output 'Source integrated. No installation performed.'
