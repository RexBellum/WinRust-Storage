# SPDX-License-Identifier: MIT OR Apache-2.0
# Check the Cargo entry point in an already patched checkout without installing WinRust.
param([Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Checkout).Path
foreach($name in 'cargo','rustc','git'){[void](Get-Command $name -ErrorAction Stop)}
if(!(Test-Path -LiteralPath (Join-Path $root 'plugins\winrust-storage\Cargo.toml'))){throw 'First integrate into a clean v0.9.1 checkout with integrate.ps1.'}
Push-Location $root
try{
 cargo build --release --locked -p winrust-storage
 if($LASTEXITCODE){throw 'Cargo build failed'}
 $exe=Join-Path $root 'target\release\winrust-storage.exe'
 foreach($test in '--smoke','--navigation-test','--display-test','--appearance-test'){
 $p=Start-Process -FilePath $exe -ArgumentList $test -PassThru -Wait -WindowStyle Hidden
 if($p.ExitCode -ne 0){throw "$test failed with $($p.ExitCode)"}
 }
 Write-Output 'Wrapper checks passed. No components installed or removed.'
}finally{Pop-Location}

