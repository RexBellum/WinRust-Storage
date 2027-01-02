# SPDX-License-Identifier: MIT OR Apache-2.0
# Assemble both distributions in a fresh directory so stale build files cannot enter the ZIPs.
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try{
 $base='WinRust-Storage-0.9.6'
 $stage=Join-Path $PSScriptRoot ('work\pack-'+[guid]::NewGuid().ToString('N'))
 $portable=Join-Path $stage 'portable'
 $source=Join-Path $stage 'developer'
 New-Item -ItemType Directory -Path $portable,$source -Force | Out-Null
 New-Item -ItemType Directory -Path outputs -Force | Out-Null
 if((Get-Item winrust-storage.exe).VersionInfo.ProductVersion -ne '0.9.6'){throw 'Wrong version'}
 # Keep the license choice and the upstream attribution together in both distributions.
 $notices = @('LICENSE','LICENSE-MIT','LICENSE-APACHE','WinRust-MIT.txt')
 foreach ($destination in @($portable,$source)) {
   Copy-Item -LiteralPath $notices -Destination $destination
 }
 Copy-Item winrust-storage.exe $portable
 Copy-Item GUIDE.md "$portable\README.md"
 Copy-Item RELEASE.md "$portable\RELEASE.md"
 ((Get-FileHash winrust-storage.exe).Hash.ToLowerInvariant()+'  winrust-storage.exe') | Set-Content "$portable\SHA256SUMS.txt" -Encoding ascii
 Copy-Item storage.cpp,treemap.h,navigation.h,display.h,dualsense.h,appearance.h,reports.h,duplicates.h,enumeration.h,compare.ps1,setup.iss,build-setup.ps1,verify-setup.ps1,verify-host.ps1,storage.rc,storage.ico,make-icon.ps1,build.cmd,build.rs,main.rs,Cargo.toml,test.ps1,regression.ps1,profile.cpp,profile.cmd,verify-plugin.ps1,verify-private.ps1,integrate.ps1,winrust.patch,README.md,GUIDE.md,package.ps1 $source
 Copy-Item docs -Destination $source -Recurse
 Copy-Item RELEASE.md "$source\RELEASE.md"
 Compress-Archive "$portable\*" "outputs\$base-Portable.zip" -Force
 Compress-Archive "$source\*" "outputs\$base-Developer.zip" -Force
 Expand-Archive "outputs\$base-Portable.zip" "$stage\verify"
 Expand-Archive "outputs\$base-Developer.zip" "$stage\qa"
 # Verify extracted bytes, including notices, before reporting package hashes.
 foreach ($folder in @("$stage\verify","$stage\qa")) {
   foreach ($notice in $notices) {
     $copy = Join-Path $folder $notice
     if ((Get-FileHash -LiteralPath $notice).Hash -ne (Get-FileHash -LiteralPath $copy).Hash) {
       throw "License verification failed for $copy"
     }
   }
 }
 & "$stage\qa\verify-private.ps1" -PortableDirectory "$stage\verify"
 Get-FileHash "outputs\$base-*.zip"|ForEach-Object { "$($_.Hash) $($_.Path)" }
}finally{Pop-Location}
