# SPDX-License-Identifier: MIT OR Apache-2.0
# Use a 15-byte fixture to check case folding, nested totals and filtered map behavior.
$ErrorActionPreference='Stop'
$fixture=Join-Path $env:TEMP ([guid]::NewGuid().ToString())
$child=New-Item -ItemType Directory -Path "$fixture\nested" -Force
[IO.File]::WriteAllText("$fixture\one.bin","123456789")
[IO.File]::WriteAllText("$fixture\nested\two.tmp","1234")
[IO.File]::WriteAllText("$fixture\nested\three.BIN","12")
foreach ($test in @(("--test "+[char]34+$fixture+[char]34),("--types-test "+[char]34+$fixture+[char]34),"--smoke","--navigation-test","--display-test")) {
 $p=Start-Process "$PSScriptRoot\winrust-storage.exe" -ArgumentList $test -PassThru -WindowStyle Hidden -Wait
 Write-Output "$test exit $($p.ExitCode)"
 if($p.ExitCode -ne 0){throw "Failed"}
}
Remove-Item -LiteralPath "$fixture\one.bin","$fixture\nested\two.tmp","$fixture\nested\three.BIN"
Remove-Item -LiteralPath "$fixture\nested"
Remove-Item -LiteralPath $fixture



