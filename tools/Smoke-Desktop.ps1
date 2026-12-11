#requires -Version 5.1
#requires -PSEdition Desktop
# Run in an interactive Windows desktop. Reads only the new process's client surface.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$exe = Join-Path $root 'build\bin\Fieldglass.exe'
$captureTool = Join-Path $root 'build\bin\FieldglassWindowCapture.exe'
if (-not [IO.File]::Exists($exe)) { throw "Missing shipping executable: $exe. Build first." }
if (-not [IO.File]::Exists($captureTool)) { throw "Missing window capture probe: $captureTool. Build first." }
$run = Join-Path $root ('captures\desktop\' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff') + '-' + $PID)
$scratch = Join-Path $run '.tmp'
[void][IO.Directory]::CreateDirectory($scratch)
$trace = Join-Path $run 'trace.txt'
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$game = $null
$window = [IntPtr]::Zero
$failure = $null

function Record([string]$line) {
    [IO.File]::AppendAllText($trace, $line + [Environment]::NewLine)
    Write-Host $line
}

$native = @'
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;

namespace FieldglassDesktop {
    public sealed class Evidence {
        internal readonly int[] grid = new int[64*48];
        public int FieldColors, FieldRange, LeastRegionalDetail, Sentinel;
        public bool Complete;
        public double Difference(Evidence other) {
            if (other == null) return 0;
            int different = 0;
            for (int i = 0; i < grid.Length; ++i) {
                int a = grid[i], b = other.grid[i];
                if (Math.Abs((a>>16)-(b>>16)) + Math.Abs(((a>>8)&255)-((b>>8)&255)) + Math.Abs((a&255)-(b&255)) >= 48) ++different;
            }
            return (double)different / grid.Length;
        }
    }
    public sealed class Hud { public int Width, Height; public byte[] Bgra; }
    public static class WindowProbe {
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint owner);
        [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
        [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
        [DllImport("user32.dll")] static extern bool IsIconic(IntPtr h);
        [DllImport("user32.dll", SetLastError=true)] static extern IntPtr SendMessageTimeoutW(IntPtr h, uint msg, UIntPtr key, IntPtr data, uint flags, uint ms, out UIntPtr result);
        [DllImport("user32.dll")] static extern uint MapVirtualKeyW(uint key, uint mode);
        [DllImport("user32.dll", SetLastError=true)] static extern bool PostMessageW(IntPtr h, uint msg, UIntPtr key, IntPtr data);

        public static bool Owns(IntPtr h, int pid) {
            uint owner;
            if (h == IntPtr.Zero || GetWindowThreadProcessId(h, out owner) == 0 || owner != (uint)pid) return false;
            var name = new StringBuilder(96);
            return GetClassName(h, name, name.Capacity) > 0 && name.ToString() == "FieldglassOperationsWindow";
        }
        public static bool Ready(IntPtr h, int pid) { return Owns(h,pid) && IsWindowVisible(h) && !IsIconic(h); }
        static void NeedWindow(IntPtr h, int pid) {
            if (!Ready(h,pid)) throw new InvalidOperationException("Shipping HWND is gone, minimized, hidden or not owned by the launched PID.");
        }
        public static void Key(IntPtr h, int pid, uint vk) {
            uint data = 1u | (MapVirtualKeyW(vk, 0) << 16);
            for (uint up=0; up<=1; ++up) {
                NeedWindow(h,pid);
                UIntPtr result;
                var bits = new IntPtr(unchecked((int)(up==0 ? data : data | 0xc0000000u)));
                if (SendMessageTimeoutW(h, 0x100u+up, new UIntPtr(vk), bits, 0x23, 3000, out result) == IntPtr.Zero)
                    throw new Win32Exception(Marshal.GetLastWin32Error(), "Owned window did not accept its keyboard message.");
            }
        }
        public static bool Close(IntPtr h, int pid) { return Owns(h,pid) && PostMessageW(h,0x10,UIntPtr.Zero,IntPtr.Zero); }

        public static Evidence Inspect(Bitmap b) {
            var e = new Evidence();
            var colors = new Dictionary<int,int>();
            int width=b.Width, height=b.Height;
            int lo=255, hi=0, count=0, mode=0;
            // Four horizontal strips, four vertical strips and four quadrants.
            // Each has 768 samples. One varied terrain patch can't vouch for a blank rail or panel.
            var bands=new int[12,32]; var modes=new int[12];
            for (int y=0;y<48;++y) for (int x=0;x<64;++x) {
                Color c = b.GetPixel((x*2+1)*width/128,(y*2+1)*height/96);
                int rgb = (c.R<<16)|(c.G<<8)|c.B;
                e.grid[y*64+x] = rgb;
                if (rgb==0xff00ff) ++e.Sentinel;
                int l=(c.R*77+c.G*150+c.B*29)>>8, binL=l>>3;
                int row=y/12, col=4+x/16, corner=8+x/32+2*(y/24);
                modes[row]=Math.Max(modes[row],++bands[row,binL]);
                modes[col]=Math.Max(modes[col],++bands[col,binL]);
                modes[corner]=Math.Max(modes[corner],++bands[corner,binL]);
                // Interior field, outside the atlas/pause panel, command desk and top rails.
                if (x<32 || x>47 || y<15 || y>29) continue;
                int bin=((c.R>>3)<<10)|((c.G>>3)<<5)|(c.B>>3), n;
                colors.TryGetValue(bin,out n); colors[bin]=++n; mode=Math.Max(mode,n); ++count;
                lo=Math.Min(lo,l); hi=Math.Max(hi,l);
            }
            e.FieldColors=colors.Count; e.FieldRange=hi-lo;
            e.LeastRegionalDetail=768;
            foreach(int dominant in modes) e.LeastRegionalDetail=Math.Min(e.LeastRegionalDetail,768-dominant);
            e.Complete=e.Sentinel==0 && e.FieldColors>=6 && e.FieldRange>=12 && mode<count*.96 && e.LeastRegionalDetail>=12;
            return e;
        }
        public static Hud ReadableHud(Bitmap full, bool desk) {
            // Enlarge only the expected in-game panel for the installed, offline Windows OCR engine.
            int x=desk ? full.Width/2 : 0, y=desk ? full.Height*2/3 : 0;
            var src=new Rectangle(x,y,desk ? full.Width-x : full.Width/2,full.Height-y);
            var hud=new Hud { Width=src.Width*2, Height=src.Height*2 };
            using (var crop=new Bitmap(hud.Width,hud.Height,PixelFormat.Format32bppArgb)) {
                using (var g=Graphics.FromImage(crop)) {
                    g.InterpolationMode=InterpolationMode.HighQualityBilinear;
                    g.DrawImage(full,new Rectangle(0,0,crop.Width,crop.Height),src,GraphicsUnit.Pixel);
                }
                var data=crop.LockBits(new Rectangle(0,0,crop.Width,crop.Height),ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
                try {
                    int row=hud.Width*4; hud.Bgra=new byte[row*hud.Height];
                    for (int i=0;i<hud.Height;++i) Marshal.Copy(IntPtr.Add(data.Scan0,i*data.Stride),hud.Bgra,i*row,row);
                } finally { crop.UnlockBits(data); }
            }
            return hud;
        }
    }
}
'@

function Get-HudText($bitmap, [bool]$desk) {
    if (-not $engine) { throw 'No installed offline Windows OCR language can confirm the captured HUD. Nothing was downloaded; no visual pass.' }
    $hud = [FieldglassDesktop.WindowProbe]::ReadableHud($bitmap, $desk)
    $buffer = [System.Runtime.InteropServices.WindowsRuntime.WindowsRuntimeBufferExtensions]::AsBuffer($hud.Bgra)
    $image = [Windows.Graphics.Imaging.SoftwareBitmap]::CreateCopyFromBuffer($buffer,
        [Windows.Graphics.Imaging.BitmapPixelFormat]::Bgra8, $hud.Width, $hud.Height, [Windows.Graphics.Imaging.BitmapAlphaMode]::Ignore)
    try {
        $operation = $engine.RecognizeAsync($image)
        $task = $asTask.Invoke($null, @($operation))
        if (-not $task.Wait(5000)) { $operation.Cancel(); throw 'Offline HUD recognition timed out; no visual proof.' }
        return ($task.Result.Text -replace '[^A-Za-z0-9]+', ' ').Trim()
    } finally { ([IDisposable]$image).Dispose() }
}

function Save-ClientFrame([string]$path, [int]$deadlineMs) {
    $info = [Diagnostics.ProcessStartInfo]::new($captureTool, ('{0} {1} "{2}"' -f $window.ToInt64(),$game.Id,$path))
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardError = $true
    $probe = [Diagnostics.Process]::Start($info)
    try {
        $errors = $probe.StandardError.ReadToEndAsync()
        $ended = $probe.WaitForExit($deadlineMs)
        if (-not $ended) {
            if (-not $probe.HasExited) { $probe.Kill() }
            if (-not $probe.WaitForExit(1500)) { throw 'Could not reap the timed-out window capture helper.' }
        }
        $diagnostic = $errors.GetAwaiter().GetResult().Trim()
        if (-not $ended) { throw "Window capture helper exceeded ${deadlineMs}ms and was stopped: $diagnostic" }
        if ($probe.ExitCode -ne 0) { throw "Window compositor probe failed ($($probe.ExitCode)): $diagnostic" }
    } finally { $probe.Dispose() }
}

function Wait-InitialField {
    # Only the native preparation/handoff gets a large-map budget. A blank,
    # frozen or stale game frame still has to pass Confirm-Stage on its own.
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $sampled = $false
    while ($true) {
        $game.Refresh()
        if ($game.HasExited) { throw "Exited while preparing the initial field (exit $($game.ExitCode))." }
        if (-not [FieldglassDesktop.WindowProbe]::Ready($window, $game.Id)) { throw 'Lost the owned game window during field preparation.' }
        $caption = $game.MainWindowTitle
        if ($caption -notin 'FIELDGLASS  |  Preparing field preview','FIELDGLASS  |  Opening briefing') { break }
        if ($clock.Elapsed.TotalSeconds -ge 180) { throw "Initial field did not leave '$caption' within 180 seconds." }
        if (-not $sampled) {
            if ($caption -eq 'FIELDGLASS  |  Preparing field preview' -and -not $game.Responding) {
                throw 'The native window stopped responding during initial map preparation.'
            }
            $frame = Join-Path $scratch 'startup.bmp'
            Save-ClientFrame $frame 12000
            $bitmap = [Drawing.Bitmap]::FromFile($frame)
            try {
                $bitmap.Save((Join-Path $run '00-startup.png'), [Drawing.Imaging.ImageFormat]::Png)
                $text = Get-HudText $bitmap $false
                Record "Initial client sample: caption='$caption'; offline OCR='$text' (not a briefing pass)"
            } finally { $bitmap.Dispose() }
            $sampled = $true
        }
        Start-Sleep -Milliseconds 250
    }
    Record ("Initial wait: {0:N1}s; caption='{1}'. Verifying the rendered briefing." -f $clock.Elapsed.TotalSeconds,$caption)
}

function Confirm-Stage([string]$name, [int]$vk, [bool]$desk, [string]$label, $previous) {
    if ($vk) {
        Record "Input for ${name}: VK=$vk down/up on the owned HWND"
        [FieldglassDesktop.WindowProbe]::Key($window, $game.Id, $vk)
    }
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $bitmap = $null
    try {
        do {
            if ($game.HasExited) { throw "Exited before $name (exit $($game.ExitCode))." }
            if (-not [FieldglassDesktop.WindowProbe]::Ready($window, $game.Id)) { throw "Shipping window disappeared at $name." }
            if ($null -ne $bitmap) { $bitmap.Dispose(); $bitmap = $null }
            $frame = Join-Path $scratch 'client.bmp'
            Save-ClientFrame $frame ([Math]::Max(1,12000-[int]$clock.ElapsedMilliseconds))
            $bitmap = [Drawing.Bitmap]::FromFile($frame)
            $e = [FieldglassDesktop.WindowProbe]::Inspect($bitmap)
            $delta = $e.Difference($previous)
            $text = ''
            if ($e.Complete) { $text = Get-HudText $bitmap $desk }
            $metrics = ('{0}x{1}; interior colors={2}, luma span={3}, least regional detail={4}/768, magenta samples={5}, changed grid={6:P1}' -f
                $bitmap.Width, $bitmap.Height, $e.FieldColors, $e.FieldRange, $e.LeastRegionalDetail, $e.Sentinel, $delta)
            # Motion alone is not proof of a command: require its own distinctive readable HUD as well.
            if ($e.Complete -and ($null -eq $previous -or $delta -ge .005) -and $text -match $label) {
                $bitmap.Save((Join-Path $run "$name.png"), [Drawing.Imaging.ImageFormat]::Png)
                Record "PASS $name  VK=$vk  $metrics  HUD='$($Matches[0])'"
                return $e
            }
            Start-Sleep -Milliseconds 200
        } while ($clock.Elapsed.TotalSeconds -lt 12)
        throw "Cannot prove $name from the captured game client: $metrics. Expected HUD /$label/; offline OCR='$text'. Blank, partial or stale surfaces do not pass."
    } catch {
        if ($null -ne $bitmap) { $bitmap.Save((Join-Path $run "$name-unconfirmed.png"), [Drawing.Imaging.ImageFormat]::Png) }
        throw
    } finally { if ($null -ne $bitmap) { $bitmap.Dispose() } }
}

function Close-Fieldglass {
    # Exactly one terminal input, posted only to the original class/HWND/PID.
    # Queue acceptance does not prove delivery; observe loss of that HWND before
    # waiting for the process handle (world, audio and D3D destruction) separately.
    $game.Refresh()
    $privateMiB = [Math]::Round($game.PrivateMemorySize64 / 1MB)
    $cpu = $game.TotalProcessorTime
    Record ("Closing PID={0} HWND=0x{1:X}; private memory={2} MiB" -f $game.Id,$window.ToInt64(),$privateMiB)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    if (-not [FieldglassDesktop.WindowProbe]::Close($window,$game.Id)) {
        throw 'WM_CLOSE was not queued to the original owned HWND. No further input sent.'
    }
    while ([FieldglassDesktop.WindowProbe]::Owns($window,$game.Id)) {
        $left = 3500 - [int]$clock.ElapsedMilliseconds
        if ($left -le 0) { throw "WM_CLOSE was queued but the owned HWND still exists after 3500 ms. No second close or kill sent; PID=$($game.Id)." }
        [void]$game.WaitForExit([Math]::Min(10,$left))
    }
    $gone = $clock.ElapsedMilliseconds
    # A loaded field holds several GiB; resource teardown can take seconds
    # after the HWND disappears. Its budget must not excuse a slow UI close.
    if (-not $game.WaitForExit(10000)) {
        $game.Refresh()
        throw "WM_CLOSE queued; owned HWND gone by ${gone} ms, but PID=$($game.Id) did not exit in 10 s of drain; main window='$($game.MainWindowTitle)'. No further input or kill sent."
    }
    $exitMs = $clock.ElapsedMilliseconds
    $cpuMs = ($game.TotalProcessorTime - $cpu).TotalMilliseconds
    Record ("WM_CLOSE queued; original HWND gone by {0} ms; natural process exit by {1} ms; observed post-HWND drain={2} ms, total close CPU={3:N0} ms, exit={4}" -f
            $gone,$exitMs,($exitMs-$gone),$cpuMs,$game.ExitCode)
    if ($game.ExitCode -ne 0) { throw "Shipping process exited with $($game.ExitCode)." }
}

try {
    # Windows PowerShell Add-Type can invoke CodeDOM; keep its compiler intermediates on this project drive.
    $env:TEMP = $scratch
    $env:TMP = $scratch
    Record "Packaged desktop smoke: $exe SHA256=$((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash)"
    Record "Evidence: $run; Windows.Graphics.Capture on the launched game HWND only, cropped to its client. No desktop or audio capture."
    if (-not ('FieldglassDesktop.WindowProbe' -as [type])) {
        Add-Type -TypeDefinition $native -ReferencedAssemblies 'System.dll','System.Drawing.dll','System.Core.dll'
    }
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    [void][Windows.Media.Ocr.OcrEngine, Windows.Foundation, ContentType=WindowsRuntime]
    [void][Windows.Media.Ocr.OcrResult, Windows.Foundation, ContentType=WindowsRuntime]
    [void][Windows.Graphics.Imaging.SoftwareBitmap, Windows.Graphics.Imaging, ContentType=WindowsRuntime]
    [void][Windows.Graphics.Imaging.BitmapPixelFormat, Windows.Graphics.Imaging, ContentType=WindowsRuntime]
    [void][Windows.Graphics.Imaging.BitmapAlphaMode, Windows.Graphics.Imaging, ContentType=WindowsRuntime]
    [void][Windows.Globalization.Language, Windows.Globalization, ContentType=WindowsRuntime]
    $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage([Windows.Globalization.Language]::new('en-US'))
    if (-not $engine) { $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages() }
    $asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.IsGenericMethod -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    } | Select-Object -First 1
    $asTask = $asTask.MakeGenericMethod([Windows.Media.Ocr.OcrResult])

    $game = Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do {
        if ($game.HasExited) { throw "Shipping process exited before creating its game window (exit $($game.ExitCode))." }
        $game.Refresh()
        $candidate = $game.MainWindowHandle
        if ([FieldglassDesktop.WindowProbe]::Ready($candidate, $game.Id)) { $window = $candidate; break }
        Start-Sleep -Milliseconds 125
    } while ($clock.Elapsed.TotalSeconds -lt 30)
    if ($window -eq [IntPtr]::Zero) { throw 'No visible, non-minimized Fieldglass game window belonging to the launched PID within 30 seconds.' }
    $language = if ($engine) { $engine.RecognizerLanguage.LanguageTag } else { 'unavailable' }
    Record ('PID={0} HWND=0x{1:X}; offline OCR={2}' -f $game.Id,$window.ToInt64(),$language)
    Wait-InitialField
    $briefing = Confirm-Stage '01-briefing' 0 $false '\b(skirmish atlas|deploy to field)\b' $null
    $battle = Confirm-Stage '02-battle' 13 $true '\b(awaiting selection|command desk)\b' $briefing
    $hq = Confirm-Stage '03-headquarters' 72 $true '\bcommand house\b' $battle
    $paused = Confirm-Stage '04-pause' 80 $false '\b(field on hold|resume field)\b' $hq
    [void](Confirm-Stage '05-manual' 112 $false '\b(pocket edition|units orders|fieldcraft)\b' $paused)
} catch {
    $failure = $_.Exception.GetBaseException().Message
} finally {
    try {
        if ($null -ne $game) {
            if (-not $game.HasExited) {
                Close-Fieldglass
            } else {
                Record "Launched PID=$($game.Id) exited before the close request, exit=$($game.ExitCode)"
                if (-not $failure) { $failure = 'The shipping process exited before the requested close.' }
            }
        }
    } catch { $failure = "$failure Cleanup: $($_.Exception.GetBaseException().Message)" }
    finally {
        if ($null -ne $game) { $game.Dispose() }
        $env:TEMP = $oldTemp
        $env:TMP = $oldTmp
        [IO.Directory]::Delete($scratch, $true)
    }
}
if ($failure) { Record "FAIL: $failure"; throw $failure }
Record 'PASS: shipping executable displayed the briefing; deployment, headquarters selection, pause and the field manual each changed the visible UI. Closed cleanly.'
