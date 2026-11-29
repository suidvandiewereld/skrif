param([string]$Label = "run")
$exe = "C:\BibleStudy\skrif\build\skrif.exe"
$cases = [ordered]@{
    dense = "theme light;goto Josh 15:1;map;place Jerusalem"
    wide  = "theme light;goto Acts 16:1;map"
}
foreach ($k in $cases.Keys) {
    $out = "C:\BibleStudy\skrif\build\bench-$Label-$k.txt"
    $p = Start-Process -FilePath $exe -ArgumentList '--bench', "`"$out`"", '--do', "`"$($cases[$k])`"" -Wait -PassThru
    "== $k (exit $($p.ExitCode))"
    if (Test-Path $out) { Get-Content $out }
}
