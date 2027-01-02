# SPDX-License-Identifier: MIT OR Apache-2.0
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
 if((Get-Item .\winrust-storage.exe).VersionInfo.ProductVersion -ne '0.9.5.2'){throw 'Build 0.9.5.2 first'}
 $compiler=Get-Command ISCC.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
 if(!$compiler){$compiler=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Inno Setup 6\ISCC.exe'}
 if(!(Test-Path -LiteralPath $compiler)){throw 'Install Inno Setup 6.3 or newer and expose ISCC.exe on PATH.'}
 & $compiler /Qp setup.iss
 if($LASTEXITCODE){throw 'Setup compilation failed'}
 Get-FileHash .\outputs\WinRust-Storage-0.9.5.2-Setup-x64.exe
}finally{Pop-Location}
