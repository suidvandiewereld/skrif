param([string[]]$Names)
$exe = "C:\BibleStudy\skrif\build\skrif.exe"
$out = "C:\BibleStudy\skrif\build"
$shots = [ordered]@{
    focus    = "theme light;goto Rom 9:19;focus Rom 9:22"
    verse    = "theme light;goto Rom 9:19;focus Rom 9:22;pane verse"
    word     = "theme dark;cols KJV,AFR,ORIG;goto Eph 1:3;focus Eph 1:4;word G1586"
    search   = "theme light;goto Rom 9:10;query elect*"
    conf     = "theme light;goto Rom 9:19;conf 60"
    palette  = "theme light;goto Rom 9:19;palette romans"
    help     = "theme dark;goto Gen 1:1;help"
    psalm    = "theme light;cols KJV,AFR,ORIG;goto Ps 51"
    start    = "theme light;goto Rom 1:1"
    book     = "theme light;goto Rom 1:1;book Romans"
    bookdark = "theme dark;cols KJV,AFR;goto Heb 1:1;book Hebrews;panescroll 520"
    bookps   = "theme light;goto Ps 1:1;book Psalms;panescroll 300"
    afr      = "theme light;lang af;cols AFR;goto Rom 1:1;book Romans"
    par4     = "theme light;goto Matt 14:13;parallel Matt 14:13"
    par2     = "theme light;goto 1 Kgs 3:5;parallel 1 Kgs 3:5"
    pargreek = "theme dark;goto Mark 2:1;parallel Mark 2:1;synmode"
    parpane  = "theme light;goto Luke 5:17;parallel Luke 5:17;pane sections"
    parverse = "theme light;goto Matt 26:26;focus Matt 26:26;pane verse"
    map      = "theme light;goto Acts 16:1;map"
    journey  = "theme light;goto Acts 13:1;map;journey 0"
    mapdark  = "theme dark;goto Josh 15:1;map;place Jerusalem"
    mapnear  = "theme light;goto Mark 1:1;map;mapat 35.45 32.45 140"
    palplace = "theme light;goto Acts 16:1;palette beth"
    palpar   = "theme light;goto Acts 16:1;palette feeding"
    mapwide  = "theme light;goto Gen 11:31;map;journey 4"
}
foreach ($k in $shots.Keys) {
    if ($Names -and ($Names -notcontains $k)) { continue }
    $p = Start-Process -FilePath $exe -ArgumentList '--shot', "`"$out\$k.png`"", '--size', '1560x980', '--do', "`"$($shots[$k])`"" -Wait -PassThru
    "$k exit $($p.ExitCode)"
}
