# SPDX-License-Identifier: MIT OR Apache-2.0
# Check the Cargo entry point in an already patched checkout without installing WinRust.
param([Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Checkout).Path
foreach($name in 'cargo','rustc','git'){[void](Get-Command $name -ErrorAction Stop)}
if(!(Test-Path -LiteralPath (Join-Path $root 'plugins\winrust-storage\Cargo.toml'))){throw 'First integrate into a clean pinned checkout with integrate.ps1.'}
Push-Location $root
try{
 cargo clippy --locked --release -p winrust-storage --all-targets -- -D warnings
 if($LASTEXITCODE){throw 'Storage lint checks failed'}
 cargo build --release --locked -p winrust-storage
 if($LASTEXITCODE){throw 'Cargo build failed'}
 $exe=Join-Path $root 'target\release\winrust-storage.exe'
 foreach($test in '--smoke','--navigation-test','--controller-test','--display-test','--fullscreen-test','--appearance-test'){
 $p=Start-Process -FilePath $exe -ArgumentList $test -PassThru -Wait -WindowStyle Hidden
 if($p.ExitCode -ne 0){throw "$test failed with $($p.ExitCode)"}
 }
 if((Get-Item $exe).VersionInfo.ProductVersion -ne '0.9.6'){throw 'Missing plugin resources'}
 Write-Output 'Wrapper checks passed'
 # The installer test targets also compile the launcher before its payload exists.
 $previous=$env:WINRUST_STUB_PAYLOAD
 try{
 $env:WINRUST_STUB_PAYLOAD='1'
 cargo test --release --locked -p plugin-launcher --test installer-desktop --test install-selection --test ui-model --test cli-list --test install-preview
 if($LASTEXITCODE){throw 'Installer tests failed'}
 }finally{$env:WINRUST_STUB_PAYLOAD=$previous}
 cargo test --release --locked -p winrust-common --lib install:: 
 if($LASTEXITCODE){throw 'Shared install registry tests failed'}
 cargo check --release --locked -p rust-explorer -p rust-shortcuts
 if($LASTEXITCODE){throw 'Explorer or shortcuts build failed'}
}finally{Pop-Location}
