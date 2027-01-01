# SPDX-License-Identifier: MIT OR Apache-2.0
# Verify the extracted app against its checksum, then run tests in a fresh temporary directory.
param([Parameter(Mandatory)][string]$PortableDirectory)
$ErrorActionPreference='Stop'
$dir=(Resolve-Path -LiteralPath $PortableDirectory).Path
$exe=Join-Path $dir 'winrust-storage.exe'
$hash=(Get-Content -LiteralPath (Join-Path $dir 'SHA256SUMS.txt') -First 1).Split(' ')[0]
if($hash -ne (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash){throw 'Checksum mismatch'}
if((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ne '0.5.0-rc.2'){throw 'Unexpected product version'}
$staging=Join-Path ([IO.Path]::GetTempPath()) ('Storage QA '+[guid]::NewGuid().ToString('N'))
if(Test-Path -LiteralPath $staging){throw 'Unexpected staging collision'}
[void](New-Item -ItemType Directory -Path $staging)
try {
 Copy-Item -LiteralPath $exe -Destination $staging
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'test.ps1'),(Join-Path $PSScriptRoot 'regression.ps1') -Destination $staging
 & (Join-Path $staging 'test.ps1')
 & (Join-Path $staging 'regression.ps1')
 Write-Output 'Private portable verification passed'
}finally{
 foreach($name in 'test.ps1','regression.ps1','winrust-storage.exe'){
 $path=Join-Path $staging $name
 if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path}
 }
 [IO.Directory]::Delete($staging,$false)
}
