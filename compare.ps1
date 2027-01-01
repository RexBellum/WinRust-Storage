# SPDX-License-Identifier: MIT OR Apache-2.0
# Alternate the first reader each round. Always validate the workload before comparing times.
param([Parameter(Mandatory)][string]$Folder,[ValidateRange(3,31)][int]$Rounds=5)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Folder).Path
$timings=@{standard=@();batch=@()}
$expected=$null
for($i=0;$i -le $Rounds;$i++){
 $order=if($i%2){'batch','standard'}else{'standard','batch'}
 foreach($mode in $order){
  $params=@($root)
  if($mode -eq 'batch'){$params+='--batch'}
  $result=& "$PSScriptRoot\profile.exe" @params
  if($LASTEXITCODE -or $result -notmatch '^batched (\d+) (bytes \d+ files \d+ folders \d+ skipped \d+) elapsed_us (\d+)'){throw "Profile failed: $result"}
  if(!$expected){$expected=$Matches[2]}
  if($expected -ne $Matches[2]){throw "Different totals. Retry on a stable folder. $result"}
  if($mode -eq 'batch' -and $Matches[1] -eq '0'){throw 'No batched reads. Select a fixed NTFS volume.'}
  if($i){$timings[$mode]+=[int]$Matches[3]}
  Write-Output "$i $mode $result"
 }
}
foreach($mode in 'standard','batch'){
 $sorted=@($timings[$mode]|Sort-Object)
 $median=($sorted[[int][math]::Floor(($Rounds-1)/2)]+$sorted[[int][math]::Floor($Rounds/2)])/2
 Write-Output "$mode median $median us"
}
