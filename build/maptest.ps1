Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win {
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hwnd, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
}
"@
[Win]::SetProcessDPIAware() | Out-Null
$user = "C:\BibleStudy\skrif\user"
$keep = "$env:TEMP\skrif-user-keep"
if (Test-Path $keep) { Remove-Item $keep -Recurse -Force }
Copy-Item $user $keep -Recurse
$p = Start-Process -FilePath "C:\BibleStudy\skrif\skrif.exe" -PassThru
Start-Sleep -Milliseconds 2500
$p.Refresh()
if ($p.HasExited) { "exited early with code $($p.ExitCode)"; exit 1 }
$h = $p.MainWindowHandle
"handle $h  memory MB $([math]::Round($p.WorkingSet64 / 1MB))"
function Shot($name) {
    $r = New-Object Win+RECT
    [Win]::GetWindowRect($h, [ref]$r) | Out-Null
    $w = $r.R - $r.L; $hh = $r.B - $r.T
    $bmp = New-Object System.Drawing.Bitmap $w, $hh
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $dc = $g.GetHdc()
    [Win]::PrintWindow($h, $dc, 2) | Out-Null
    $g.ReleaseHdc($dc)
    $g.Dispose()
    $bmp.Save("C:\BibleStudy\skrif\build\$name.png", [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    "saved $name"
}
function Get-LParam([int]$x, [int]$y) { [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF)) }
$WM_KEYDOWN = 0x100; $WM_CHAR = 0x102; $WM_MOUSEWHEEL = 0x20A; $WM_MOUSEMOVE = 0x200; $WM_LBUTTONDOWN = 0x201; $WM_LBUTTONUP = 0x202
function Send-Text($text) { foreach ($ch in $text.ToCharArray()) { [Win]::PostMessage($h, $WM_CHAR, [IntPtr][int]$ch, [IntPtr]0) | Out-Null; Start-Sleep -Milliseconds 40 } }
function Send-Key($vk) { [Win]::PostMessage($h, $WM_KEYDOWN, [IntPtr]$vk, [IntPtr]0) | Out-Null }
$cr = New-Object Win+RECT
[Win]::GetClientRect($h, [ref]$cr) | Out-Null
$cx = [int](($cr.R - 560) / 2 + 44); $cy = [int]($cr.B / 2)
Send-Text "bethel"
Start-Sleep -Milliseconds 600
Shot "live1"
Send-Key 0x0D
Start-Sleep -Milliseconds 2500
Shot "live2"
$pt = New-Object Win+POINT
$pt.X = $cx; $pt.Y = $cy
[Win]::ClientToScreen($h, [ref]$pt) | Out-Null
for ($i = 0; $i -lt 3; $i++) { [Win]::PostMessage($h, $WM_MOUSEWHEEL, [IntPtr](120 -shl 16), (Get-LParam $pt.X $pt.Y)) | Out-Null; Start-Sleep -Milliseconds 120 }
Start-Sleep -Milliseconds 1800
Shot "live3"
[Win]::PostMessage($h, $WM_LBUTTONDOWN, [IntPtr]1, (Get-LParam $cx $cy)) | Out-Null
for ($i = 1; $i -le 12; $i++) { [Win]::PostMessage($h, $WM_MOUSEMOVE, [IntPtr]1, (Get-LParam ($cx - $i * 25) ($cy - $i * 8))) | Out-Null; Start-Sleep -Milliseconds 16 }
[Win]::PostMessage($h, $WM_LBUTTONUP, [IntPtr]0, (Get-LParam ($cx - 300) ($cy - 96))) | Out-Null
Start-Sleep -Milliseconds 2200
Shot "live4"
for ($i = 0; $i -lt 6; $i++) { [Win]::PostMessage($h, $WM_MOUSEWHEEL, [IntPtr]((-120 -band 0xFFFF) -shl 16), (Get-LParam $pt.X $pt.Y)) | Out-Null; Start-Sleep -Milliseconds 90 }
Start-Sleep -Milliseconds 2000
Shot "live5"
$p.Refresh()
"memory MB $([math]::Round($p.WorkingSet64 / 1MB))  cpu seconds $([math]::Round($p.TotalProcessorTime.TotalSeconds, 2))"
Send-Key 0x1B; Start-Sleep -Milliseconds 300
Send-Key 0x1B; Start-Sleep -Milliseconds 300
Send-Key 0x1B; Start-Sleep -Milliseconds 600
Send-Text "feeding of the"
Start-Sleep -Milliseconds 700
Send-Key 0x0D
Start-Sleep -Milliseconds 1500
Shot "live6"
Send-Key 0x27; Start-Sleep -Milliseconds 900
Shot "live7"
$p.Refresh()
"memory MB $([math]::Round($p.WorkingSet64 / 1MB))  cpu seconds $([math]::Round($p.TotalProcessorTime.TotalSeconds, 2))"
$p.CloseMainWindow() | Out-Null
if (-not $p.WaitForExit(5000)) { $p.Kill(); "had to kill" } else { "closed with code $($p.ExitCode)" }
Remove-Item $user -Recurse -Force
Copy-Item $keep $user -Recurse
"user folder restored"
