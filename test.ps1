# SPDX-License-Identifier: MIT OR Apache-2.0
# Use a 15-byte fixture to check case folding, nested totals and filtered map behavior.
$ErrorActionPreference='Stop'
$fixture=Join-Path $env:TEMP ([guid]::NewGuid().ToString())
$child=New-Item -ItemType Directory -Path "$fixture\nested" -Force
[IO.File]::WriteAllText("$fixture\one.bin","123456789")
[IO.File]::WriteAllText("$fixture\nested\two.tmp","1234")
[IO.File]::WriteAllText("$fixture\nested\three.BIN","12")
foreach ($test in @(("--test "+[char]34+$fixture+[char]34),("--types-test "+[char]34+$fixture+[char]34),"--smoke","--navigation-test","--display-test","--appearance-test",("--report-test "+[char]34+$fixture+[char]34))) {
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
