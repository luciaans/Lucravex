param(
    [ValidateSet(1080,2160)][int]$Height = 1080,
    [ValidateRange(1,60)][int]$Seconds = 15,
    [string]$Executable = "$PSScriptRoot/../../dist/lucravex.exe"
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path $Executable).Path
$ffmpeg = if ($env:LUCRAVEX_FFMPEG) { $env:LUCRAVEX_FFMPEG } else { (Get-Command ffmpeg.exe).Source }
$width = [int]($Height*16/9)
$token = "Lucravex-test-$([guid]::NewGuid())"
$dest = Join-Path $env:TEMP "$token.mp4"

# A separate process keeps animating while the recorder is busy. Never fall back to display capture.
$source = @'
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type -ReferencedAssemblies System.Windows.Forms,System.Drawing -TypeDefinition @"
using System;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using System.Runtime.InteropServices;
public class TestClip : Form {
    [DllImport("winmm.dll")] public static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] public static extern uint timeEndPeriod(uint ms);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr hwnd,int cmd);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr hwnd,IntPtr after,int x,int y,int w,int h,uint flags);
    int targetW,targetH;
    protected override void WndProc(ref Message m) {
        base.WndProc(ref m);
        if(m.Msg==0x24 && targetW>0) {
            Marshal.WriteInt32(m.LParam,32,targetW);
            Marshal.WriteInt32(m.LParam,36,targetH);
        }
    }
    protected override void OnShown(EventArgs e) {
        base.OnShown(e);
        ShowWindow(Handle,4);
        SetWindowPos(Handle,new IntPtr(1),160-targetW,0,targetW,targetH,16);
    }
    protected override bool ShowWithoutActivation { get { return true; } }
    Stopwatch clock = Stopwatch.StartNew();
    Timer timer = new Timer { Interval = 8 };
    public TestClip(int w,int h,string title) {
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.Manual;
        targetW=w; targetH=h;
        Bounds = new Rectangle(160-w,0,w,h);
        BackColor = Color.FromArgb(10,10,12);
        Text = title;
        DoubleBuffered = true;
        timer.Tick += delegate { if (clock.Elapsed.TotalSeconds>90) Close(); else Invalidate(new Rectangle(Width-160,0,160,160)); };
        timer.Start();
    }
    protected override void OnPaint(PaintEventArgs e) {
        int x=Width-160+(int)(clock.ElapsedMilliseconds % 1000)*128/1000;
        e.Graphics.FillRectangle(Brushes.Crimson,x,0,32,160);
        e.Graphics.DrawString(clock.ElapsedMilliseconds.ToString(),SystemFonts.DefaultFont,Brushes.White,Width-148,24);
    }
}
"@
[void][TestClip]::SetProcessDpiAwarenessContext([IntPtr](-4))
[void][TestClip]::timeBeginPeriod(1)
try { [Windows.Forms.Application]::Run([TestClip]::new(WIDTH,HEIGHT,'TITLE')) }
finally { [void][TestClip]::timeEndPeriod(1) }
'@
$source = $source.Replace('WIDTH',"$width").Replace('HEIGHT',"$Height").Replace('TITLE',$token)
$encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($source))
$fixture = Start-Process powershell.exe -WindowStyle Hidden -ArgumentList "-NoProfile -EncodedCommand $encoded" -PassThru
try {
    for ($i=0; $i -lt 50; $i++) {
        Start-Sleep -Milliseconds 100
        $fixture.Refresh()
        if ($fixture.MainWindowTitle -eq $token -and $fixture.MainWindowHandle) { break }
    }
    if (!$fixture.MainWindowHandle -or $fixture.MainWindowTitle -ne $token) { throw 'No synthetic window' }
    Start-Sleep -Milliseconds 500
    $watch = [Diagnostics.Stopwatch]::StartNew()
    & $exe record --window $fixture.MainWindowHandle.ToInt64() --duration "$($Seconds)s" --auto-zoom --out $dest
    if ($LASTEXITCODE) { throw 'Record or export failed' }
    $watch.Stop()
    "Record and export elapsed $($watch.Elapsed.TotalSeconds) s"
    $size = & py -c "import sqlite3,sys;print('%dx%d'%sqlite3.connect(sys.argv[1]).execute('SELECT width,height FROM project').fetchone())" ([IO.Path]::ChangeExtension($dest,'bf'))
    if ($LASTEXITCODE -or $size -ne "${width}x${Height}") { throw "Unexpected recording dimensions $size" }
    $progress = & $ffmpeg -v error -i $dest -progress pipe:1 -f null -
    if ($LASTEXITCODE -or $progress -notcontains "frame=$($Seconds*60)") { throw 'Decoded frame count mismatch' }
    $sourcePath = [IO.Path]::ChangeExtension($dest,'source.mkv')
    # A BGRA/RGBA swap turns the moving crimson rectangle blue.
    @'
import subprocess, sys
row = subprocess.check_output([sys.argv[1], '-v', 'error', '-i', sys.argv[2],
    '-vf', 'crop=160:1:iw-160:100', '-frames:v', '1', '-pix_fmt', 'rgba', '-f', 'rawvideo', 'pipe:1'])
if len(row) != 640 or row.count(bytes((220, 20, 60, 255))) != 32:
    raise SystemExit('Missing or miscolored crimson rectangle')
'@ | py - "$ffmpeg" "$sourcePath"
    if ($LASTEXITCODE) { throw 'Capture color check failed' }
    $frames = @(& $ffmpeg -v error -i $sourcePath -vf 'crop=160:160:iw-160:0' -f framemd5 - | Where-Object { $_ -notmatch '^#' } | ForEach-Object { ($_ -split ',')[-1].Trim() })
    if ($LASTEXITCODE -or $frames.Count -ne $Seconds*60) { throw 'Source length mismatch' }
    $block = $Seconds*20
    foreach ($part in 0..2) {
        $distinct = @($frames[($block*$part)..($block*($part+1)-1)] | Sort-Object -Unique).Count
        if ($distinct -lt 2) { throw "Frozen source in section $part" }
        "Section $part has $distinct distinct frames out of $block"
    }
    "Verified $($Seconds*60) output frames in $dest"
} finally {
    if (!$fixture.HasExited) { [void]$fixture.CloseMainWindow() }
}
