$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try{
 $base='WinRust-Storage-0.5-RC2'
 $stage=Join-Path $PSScriptRoot ('work\pack-'+[guid]::NewGuid().ToString('N'))
 $portable=Join-Path $stage 'portable'
 $source=Join-Path $stage 'developer'
 New-Item -ItemType Directory -Path $portable,$source -Force | Out-Null
 New-Item -ItemType Directory -Path outputs -Force | Out-Null
 if((Get-Item winrust-storage.exe).VersionInfo.ProductVersion -ne '0.5.0-rc.2'){throw 'Wrong version'}
 Copy-Item winrust-storage.exe,LICENSE,WinRust-MIT.txt $portable
 Copy-Item GUIDE.md "$portable\README.md"
 Copy-Item RELEASE.md "$portable\RELEASE.md"
 ((Get-FileHash winrust-storage.exe).Hash.ToLowerInvariant()+'  winrust-storage.exe') | Set-Content "$portable\SHA256SUMS.txt" -Encoding ascii
 Copy-Item storage.cpp,storage.rc,storage.ico,make-icon.ps1,build.cmd,build.rs,main.rs,Cargo.toml,test.ps1,regression.ps1,profile.cpp,profile.cmd,verify-plugin.ps1,verify-private.ps1,integrate.ps1,winrust.patch,WinRust-MIT.txt,README.md,GUIDE.md,LICENSE,package.ps1 $source
 Copy-Item RELEASE.md "$source\RELEASE.md"
 Compress-Archive "$portable\*" "outputs\$base-Portable.zip" -Force
 Compress-Archive "$source\*" "outputs\$base-Developer.zip" -Force
 Expand-Archive "outputs\$base-Portable.zip" "$stage\verify"
 Expand-Archive "outputs\$base-Developer.zip" "$stage\qa"
 & "$stage\qa\verify-private.ps1" -PortableDirectory "$stage\verify"
 Get-FileHash "outputs\$base-*.zip"|ForEach-Object { "$($_.Hash) $($_.Path)" }
}finally{Pop-Location}
