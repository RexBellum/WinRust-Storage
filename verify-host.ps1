# SPDX-License-Identifier: MIT OR Apache-2.0
# Run only on a fresh hosted Windows VM. Never install "all" or invoke rollback.
param([Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:STORAGE_RUNNER -ne 'github-hosted'){throw 'Disposable GitHub-hosted Windows runner required.'}
$launcher="$Checkout\target\release\plugin-launcher.exe"
$target="$env:ProgramFiles\winrust-storage"
$app="$target\winrust-storage.exe"
$link=Join-Path ([Environment]::GetFolderPath('CommonPrograms')) 'WinRust Storage.lnk'
$payload="$Checkout\payload\winrust-storage.exe"
foreach($item in $target,$link){if(Test-Path -LiteralPath $item){throw 'Unexpected pre-existing installation'}}
function Invoke-HostAction([string]$options){
 $p=Start-Process -FilePath $launcher -ArgumentList $options -PassThru -Wait -WindowStyle Hidden
 if($p.ExitCode){throw "Launcher $options failed with $($p.ExitCode)"}
}
foreach($selection in 'all','winrust-storage'){
 $out=Join-Path $env:RUNNER_TEMP "preview-$selection.json"
 $p=Start-Process $launcher -ArgumentList "install $selection --dry-run --json" -Wait -PassThru -WindowStyle Hidden -RedirectStandardOutput $out
 if($p.ExitCode){throw 'Launcher preview failed'}
 $names=@((Get-Content $out -Raw|ConvertFrom-Json).components.name)
 if(!$names.Count -or ($selection -eq 'all' -and $names -contains 'winrust-storage') -or ($selection -ne 'all' -and ($names -join ',') -ne 'winrust-storage')){throw "Unexpected preview for $selection"}
}
Write-Output 'Launcher preview verified. Storage is opt-in.'
foreach($action in 'install winrust-storage --yes','update winrust-storage'){
 Invoke-HostAction $action
 if((Get-FileHash -LiteralPath $app).Hash -ne (Get-FileHash -LiteralPath $payload).Hash){throw 'Installed plugin differs from payload'}
 if(!(Test-Path -LiteralPath $link) -or (New-Object -ComObject WScript.Shell).CreateShortcut($link).TargetPath -ne $app){throw 'WinRust shortcut failed'}
 $p=Start-Process $app -ArgumentList '--smoke' -WindowStyle Hidden -PassThru -Wait
 if($p.ExitCode){throw 'Installed plugin smoke check failed'}
 Write-Output "$action passed"
}
Set-Content -LiteralPath "$target\not-owned.txt" -Value 'keep'
Invoke-HostAction 'uninstall winrust-storage'
if((Test-Path -LiteralPath $link) -or (Test-Path -LiteralPath $app) -or (Get-Content -LiteralPath "$target\not-owned.txt") -ne 'keep'){throw 'WinRust removal failed'}
Write-Output 'WinRust removal preserved unrelated data'
