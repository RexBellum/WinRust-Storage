# SPDX-License-Identifier: MIT OR Apache-2.0
# Disposable Windows runner only. Exercise startup, registration, repair and removal.
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:STORAGE_RUNNER -ne 'github-hosted'){throw 'Use a GitHub-hosted Windows runner.'}
$setup="$PSScriptRoot\outputs\WinRust-Storage-0.9.5.1-Setup-x64.exe"
$root="$env:LOCALAPPDATA\Programs\Bellum Labs\WinRust Storage"
$app="$root\winrust-storage.exe"
$link=Join-Path ([Environment]::GetFolderPath('Programs')) 'WinRust Storage (Bellum Labs).lnk'
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BellumLabs.WinRustStorage_is1'
foreach($path in $root,$link,$key){if(Test-Path -LiteralPath $path){throw "Existing installation at $path"}}
function Invoke-CheckedProgram([string]$file,[string]$options){
 $p=Start-Process -FilePath $file -ArgumentList $options -Wait -PassThru -WindowStyle Hidden
 if($p.ExitCode){throw "$file failed with $($p.ExitCode)"}
}
$flags='/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-'
foreach($phase in 'install','repair'){
 Invoke-CheckedProgram $setup $flags
 if(!(Test-Path -LiteralPath $link) -or (New-Object -ComObject WScript.Shell).CreateShortcut($link).TargetPath -ne $app){throw 'Start menu target mismatch'}
 if((Get-ItemProperty -LiteralPath $key).DisplayVersion -ne '0.9.5.1'){throw 'Wrong Installed Apps version'}
 if((Get-FileHash $app).Hash -ne (Get-FileHash "$PSScriptRoot\winrust-storage.exe").Hash){throw 'Wrong application bytes'}
 if(!(Test-Path "$root\GUIDE.md")){throw 'Missing guide'}
 Invoke-CheckedProgram $app '--smoke'
 if($phase -eq 'install'){
  Set-Content -LiteralPath "$root\unrelated.txt" -Value 'keep'
  Remove-Item -LiteralPath "$root\GUIDE.md"
 }
 Write-Output "Standalone $phase passed"
}
Invoke-CheckedProgram "$root\unins000.exe" $flags
foreach($path in $app,$link,$key){if(Test-Path -LiteralPath $path){throw "Stale installation item $path"}}
if((Get-Content -LiteralPath "$root\unrelated.txt") -ne 'keep'){throw 'Unrelated file lost'}
Write-Output 'Standalone uninstall passed and left an unrelated file intact'
