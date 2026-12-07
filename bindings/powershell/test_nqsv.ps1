$s = "id name score`n1 alice 95`n2 bob 88"
$counts = $s -split "`n" | ForEach-Object { ($_ -split " +").Count } | Select-Object -Unique
if ($counts.Count -ne 1 -or $counts[0] -ne 3) { exit 1 }
Write-Output "POWERSHELL_NQSV_OK"
