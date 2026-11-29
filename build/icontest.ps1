Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win {
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] public static extern IntPtr FindWindow(string cls, string name);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetIconInfo(IntPtr icon, out ICONINFO info);
    [DllImport("gdi32.dll")] public static extern int GetObject(IntPtr h, int size, out BITMAP bm);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct ICONINFO { public bool fIcon; public int x, y; public IntPtr mask, color; }
    [StructLayout(LayoutKind.Sequential)] public struct BITMAP { public int type, width, height, stride; public ushort planes, bits; public IntPtr bits2; }
}
"@
[Win]::SetProcessDPIAware() | Out-Null
$out = "C:\BibleStudy\skrif\build"
$user = "C:\BibleStudy\skrif\user"
$keep = "$env:TEMP\skrif-user-keep"
if (Test-Path $keep) { Remove-Item $keep -Recurse -Force }
Copy-Item $user $keep -Recurse
$p = Start-Process -FilePath "C:\BibleStudy\skrif\skrif.exe" -PassThru
Start-Sleep -Milliseconds 3000
$p.Refresh()
if ($p.HasExited) { "exited early with code $($p.ExitCode)"; exit 1 }
$h = $p.MainWindowHandle
[Win]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 800
"dpi $([Win]::GetDpiForWindow($h))"
foreach ($kind in 0, 1) {
    $icon = [Win]::SendMessage($h, 0x7F, [IntPtr]$kind, [IntPtr]0)
    $info = New-Object Win+ICONINFO
    [Win]::GetIconInfo($icon, [ref]$info) | Out-Null
    $bm = New-Object Win+BITMAP
    [Win]::GetObject($info.color, [System.Runtime.InteropServices.Marshal]::SizeOf($bm), [ref]$bm) | Out-Null
    "icon $(@('small','big')[$kind]) $($bm.width)x$($bm.height)"
}
function Save-Region($name, $x, $y, $w, $hh, $zoom) {
    $bmp = New-Object System.Drawing.Bitmap $w, $hh
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($x, $y, 0, 0, $bmp.Size)
    $g.Dispose()
    $big = New-Object System.Drawing.Bitmap ($w * $zoom), ($hh * $zoom)
    $g2 = [System.Drawing.Graphics]::FromImage($big)
    $g2.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $g2.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
    $g2.DrawImage($bmp, 0, 0, $w * $zoom, $hh * $zoom)
    $g2.Dispose()
    $big.Save("$out\$name.png", [System.Drawing.Imaging.ImageFormat]::Png)
    $big.Dispose()
    $bmp
}
$r = New-Object Win+RECT
[Win]::GetWindowRect($h, [ref]$r) | Out-Null
$left = [Math]::Max($r.L, 0); $top = [Math]::Max($r.T, 0)
(Save-Region "icon-titlebar" $left $top 240 48 4).Dispose()
$tray = [Win]::FindWindow("Shell_TrayWnd", $null)
$t = New-Object Win+RECT
[Win]::GetWindowRect($tray, [ref]$t) | Out-Null
"taskbar $($t.L),$($t.T) to $($t.R),$($t.B)"
$strip = Save-Region "icon-taskbar-full" $t.L $t.T ($t.R - $t.L) ($t.B - $t.T) 1
$hit = -1
for ($x = 0; $x -lt $strip.Width -and $hit -lt 0; $x++) {
    for ($y = 0; $y -lt $strip.Height; $y++) {
        $c = $strip.GetPixel($x, $y)
        if ($c.R -gt 140 -and $c.G -lt 60 -and $c.B -lt 50) { $hit = $x; break }
    }
}
$strip.Dispose()
"red found at taskbar x $hit"
if ($hit -ge 0) { (Save-Region "icon-taskbar" ($t.L + [Math]::Max($hit - 90, 0)) $t.T 180 ($t.B - $t.T) 4).Dispose() }
$p.CloseMainWindow() | Out-Null
if (-not $p.WaitForExit(5000)) { $p.Kill(); "had to kill" } else { "closed with code $($p.ExitCode)" }
Remove-Item $user -Recurse -Force
Copy-Item $keep $user -Recurse
"user folder restored"
