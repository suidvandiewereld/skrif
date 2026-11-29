Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win {
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
[Win]::SetProcessDPIAware() | Out-Null
$p = Start-Process -FilePath "C:\BibleStudy\skrif\skrif.exe" -PassThru
Start-Sleep -Milliseconds 2500
$p.Refresh()
if ($p.HasExited) { "exited early with code $($p.ExitCode)"; exit 1 }
$h = $p.MainWindowHandle
"title: $($p.MainWindowTitle)  handle: $h  memory MB: $([math]::Round($p.WorkingSet64 / 1MB))"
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
    "saved $name ${w}x${hh}"
}
Shot "win1"
$WM_KEYDOWN = 0x100; $WM_CHAR = 0x102; $WM_MOUSEWHEEL = 0x20A
foreach ($ch in "joh 3:16".ToCharArray()) { [Win]::PostMessage($h, $WM_CHAR, [IntPtr][int]$ch, [IntPtr]0) | Out-Null; Start-Sleep -Milliseconds 40 }
Start-Sleep -Milliseconds 500
Shot "win2"
[Win]::PostMessage($h, $WM_KEYDOWN, [IntPtr]0x0D, [IntPtr]0) | Out-Null
Start-Sleep -Milliseconds 1200
[Win]::PostMessage($h, $WM_KEYDOWN, [IntPtr]0x0D, [IntPtr]0) | Out-Null
Start-Sleep -Milliseconds 1500
Shot "win3"
$p.Refresh()
"cpu seconds: $([math]::Round($p.TotalProcessorTime.TotalSeconds, 2))"
$p.CloseMainWindow() | Out-Null
if (-not $p.WaitForExit(4000)) { $p.Kill(); "had to kill" } else { "closed with code $($p.ExitCode)" }
