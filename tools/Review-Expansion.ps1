#requires -Version 5.1
[CmdletBinding()] param()
$ErrorActionPreference='Stop'; Set-StrictMode -Version Latest
Add-Type -AssemblyName System.Drawing
$root=Join-Path (Split-Path $PSScriptRoot -Parent) 'captures\expansion'
$art=Join-Path $root 'art';$launch=Join-Path $root 'orbital-art'
foreach($case in 'art','orbitart','expansion'){
 $trace=Join-Path $root ($case+'.txt');if(-not [IO.File]::Exists($trace) -or (Get-Content -LiteralPath $trace -Tail 1) -ne 'PASS'){throw "No completed $case run; refusing to label earlier frames as current."}
}
$journey=Get-Content -LiteralPath (Join-Path $root 'expansion.txt') -Raw
$ascent=[regex]::Matches($journey,'frame t=[\d.]+ "[^"\r\n]*(expansion-flight\d+-ascent\.bmp)"')
if(-not $ascent.Count){throw 'The played journey did not capture liftoff.'}
$flight=$ascent[$ascent.Count-1].Groups[1].Value
$plates=@(
 @((Join-Path $art 'motorpool-nato.bmp'),'Motor pool','Staged roster, production renderer'),
 @((Join-Path $art 'field-team-nato.bmp'),'Squads and support','Staged roster, production renderer'),
 @((Join-Path $launch '06-overhead-transfer.bmp'),'Payload handoff','Staged close view, unchanged geometry and light'),
 @((Join-Path $root $flight),'Launch under player control','Played desert skirmish, native HUD')
)
$missing=@($plates | Where-Object { -not [IO.File]::Exists($_[0]) });if($missing.Count){throw ('Missing native frames: '+(($missing|ForEach-Object {$_[0]}) -join '; '))}
$canvas=[Drawing.Bitmap]::new(1600,1076,[Drawing.Imaging.PixelFormat]::Format24bppRgb);$g=[Drawing.Graphics]::FromImage($canvas)
$title=[Drawing.Font]::new('Segoe UI',20,[Drawing.FontStyle]::Bold);$small=[Drawing.Font]::new('Segoe UI',12)
try {
 $g.Clear([Drawing.Color]::FromArgb(20,32,34));$g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
 for($i=0;$i -lt $plates.Count;++$i){$item=$plates[$i];$x=($i%2)*800;$y=[Math]::Floor($i/2)*538
  $g.DrawString($item[1],$title,[Drawing.Brushes]::Ivory,[single]($x+18),[single]($y+6));$g.DrawString($item[2],$small,[Drawing.Brushes]::LightGray,[single]($x+18),[single]($y+44))
  $im=[Drawing.Image]::FromFile($item[0]);try{$s=[Math]::Min(784.0/$im.Width,458.0/$im.Height);$w=[int]($im.Width*$s);$h=[int]($im.Height*$s);$r=[Drawing.Rectangle]::new([int]($x+(800-$w)/2),[int]($y+70+(458-$h)/2),$w,$h);$g.DrawImage($im,$r)}finally{$im.Dispose()}
 }
 $dest=Join-Path $root 'overview.jpg';$canvas.Save($dest,[Drawing.Imaging.ImageFormat]::Jpeg);Write-Output $dest
}finally{$g.Dispose();$canvas.Dispose();$title.Dispose();$small.Dispose()}
