param([string[]]$Names = @("catholic", "continental", "presbyterian", "baptist", "lutheran", "other"), [int]$H = 560)
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
Push-Location C:\BibleStudy\data\traditions\scripts
python emblems.py @Names
python emblem_sheet.py | Out-Null
Pop-Location
foreach ($n in $Names) {
    & $edge --headless=new --disable-gpu --hide-scrollbars --screenshot="C:\BibleStudy\skrif\build\em-$n.png" --window-size=1150,$H "file:///C:/BibleStudy/skrif/build/emblem-$n.html" 2>$null | Out-Null
}
