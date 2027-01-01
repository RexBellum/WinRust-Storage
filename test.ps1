# SPDX-License-Identifier: MIT OR Apache-2.0
# Use a 15-byte fixture to check case folding, nested totals and filtered map behavior.
$ErrorActionPreference='Stop'
$fixture=Join-Path $env:TEMP ([guid]::NewGuid().ToString())
$child=New-Item -ItemType Directory -Path "$fixture\nested" -Force
[IO.File]::WriteAllText("$fixture\one.bin","123456789")
[IO.File]::WriteAllText("$fixture\nested\two.tmp","1234")
[IO.File]::WriteAllText("$fixture\nested\three.BIN","12")
foreach ($test in @(("--test "+[char]34+$fixture+[char]34),("--types-test "+[char]34+$fixture+[char]34),"--smoke","--navigation-test","--display-test","--appearance-test",("--copies-test "+[char]34+$fixture+[char]34),("--report-test "+[char]34+$fixture+[char]34))) {
 $p=Start-Process "$PSScriptRoot\winrust-storage.exe" -ArgumentList $test -PassThru -WindowStyle Hidden -Wait
 Write-Output "$test exit $($p.ExitCode)"
 if($p.ExitCode -ne 0){throw "Failed"}
}
$csv=@(Import-Csv -LiteralPath "$fixture\out.csv")
$report=Get-Content "$fixture\out.json" -Raw | ConvertFrom-Json
$sub=Get-Content "$fixture\nested.json" -Raw | ConvertFrom-Json
if($csv.Count -ne 3 -or ($csv | Measure-Object logical_bytes -Sum).Sum -ne 15 -or $report.files.Count -ne 3 -or $sub.files.Count -ne 2 -or ($sub.files | Measure-Object logical_bytes -Sum).Sum -ne 6){throw 'Export mismatch'}
Remove-Item -LiteralPath "$fixture\out.csv","$fixture\out.json","$fixture\nested.json"
Remove-Item -LiteralPath "$fixture\one.bin","$fixture\nested\two.tmp","$fixture\nested\three.BIN"
Remove-Item -LiteralPath "$fixture\nested"
Remove-Item -LiteralPath $fixture

# Same prefix with a different last byte must not match. Aliases share a file ID.
$tree=Join-Path $env:TEMP ([guid]::NewGuid().ToString())
[void][IO.Directory]::CreateDirectory($tree)
try{
 $big=[byte[]]::new(150000)
 foreach($name in 'a','b','c'){[IO.File]::WriteAllBytes("$tree\$name",$big)}
 $big[-1]=7
 [IO.File]::WriteAllBytes("$tree\other",$big)
 foreach($name in 'first','second'){[IO.File]::WriteAllText("$tree\$name","abcdefgh")}
 [IO.File]::WriteAllBytes("$tree\empty",[byte[]]::new(0))
 [IO.File]::WriteAllBytes("$tree\empty2",[byte[]]::new(0))
 try{[void](New-Item -ItemType HardLink -Path "$tree\alias" -Target "$tree\a" -ErrorAction Stop);Write-Output 'Testing hard link'}catch{if($env:GITHUB_ACTIONS -eq 'true'){throw};Write-Warning 'Hard link creation unavailable'}
 $p=Start-Process "$PSScriptRoot\winrust-storage.exe" -ArgumentList ('--matches-test "'+$tree+'"') -PassThru -WindowStyle Hidden -Wait
 if($p.ExitCode){throw "Duplicate check failed $($p.ExitCode)"}
 $p=Start-Process "$PSScriptRoot\winrust-storage.exe" -ArgumentList ('--compare-ui "'+$tree+'"') -PassThru -WindowStyle Hidden -Wait
 if($p.ExitCode){throw "Duplicate UI failed $($p.ExitCode)"}
 Write-Output 'PASS: byte comparison, groups, empty files and logical copy totals'
}finally{[IO.Directory]::Delete($tree,$true)}
