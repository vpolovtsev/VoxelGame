#requires -Version 5.1
[CmdletBinding()]
param([string]$CaptureRoot = 'captures', [string]$BaselineRoot)
# Inputs are originals; all labels go in the margins of new review JPEGs.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$captures = Join-Path $project 'captures'
function Resolve-CaptureRoot([string]$path) {
    if (-not [IO.Path]::IsPathRooted($path)) { $path = Join-Path $project $path }
    $path = [IO.Path]::GetFullPath($path).TrimEnd('\','/')
    if (-not ($path.Equals($captures,[StringComparison]::OrdinalIgnoreCase) -or
              $path.StartsWith($captures + '\',[StringComparison]::OrdinalIgnoreCase))) {
        throw "Capture directory must be the project's captures directory or a directory beneath it."
    }
    return $path
}
$CaptureRoot = Resolve-CaptureRoot $CaptureRoot
$baseline = @{}
if ($BaselineRoot) {
    $baselineArt = Join-Path (Resolve-CaptureRoot $BaselineRoot) 'art'
    foreach ($row in (Import-Csv -LiteralPath (Join-Path $baselineArt 'layouts.csv') -Encoding UTF8)) { $baseline[$row.region] = $row }
}
$art = Join-Path $CaptureRoot 'art'
$reference = Join-Path $project 'references\aerial'
$dest = Join-Path $art 'comparison'
$manifestPath = Join-Path $reference 'manifest.json'
$bundle = @((Join-Path $reference 'CREDITS.txt'), $manifestPath, (Join-Path $art 'layouts.csv'))
foreach ($path in $bundle) {
    if (-not [IO.File]::Exists($path)) { throw "Missing review metadata: $path" }
}
$sources = (Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json).images
$layouts = @{}
foreach ($row in (Import-Csv -LiteralPath $bundle[2] -Encoding UTF8)) {
    if (-not $row.PSObject.Properties['groundTarget']) { throw 'Regenerate the native art captures to record their ground camera targets.' }
    $layouts[$row.region] = $row
}
$scenes = @(foreach ($source in $sources) {
    $region = [IO.Path]::GetFileNameWithoutExtension($source.file)
    if (-not $layouts.ContainsKey($region)) { throw "Missing native capture registry row: $region" }
    [pscustomobject]@{
        Name = $region; Place = ($source.place -split ',',2)[0]; Source = $source; Layout = $layouts[$region]
        Photo = Join-Path $reference $source.file; Overhead = Join-Path $art "$region-overhead.bmp"; Ground = Join-Path $art "$region-ground.bmp"
    }
})
$missing = @(foreach ($scene in $scenes) {
    foreach ($path in $scene.Photo,$scene.Overhead,$scene.Ground) { if (-not [IO.File]::Exists($path)) { $path } }
})
if ($missing.Count) { throw ("Missing review images:`n" + ($missing -join "`n")) }
$credits = @($sources | ForEach-Object { $_.credit } | Select-Object -Unique)
[void][IO.Directory]::CreateDirectory($dest)
Copy-Item -LiteralPath $bundle -Destination $dest -Force

function Fit-Image($graphics, $image, [int]$x, [int]$y, [int]$width, [int]$height, [Drawing.RectangleF]$source = [Drawing.RectangleF]::Empty) {
    if ($source.IsEmpty) { $source = [Drawing.RectangleF]::new(0,0,$image.Width,$image.Height) }
    $scale = [Math]::Min($width / $source.Width, $height / $source.Height)
    $w = $source.Width * $scale; $h = $source.Height * $scale
    $target = [Drawing.RectangleF]::new(($x+($width-$w)/2), ($y+($height-$h)/2), $w, $h)
    $graphics.DrawImage($image,$target,$source,[Drawing.GraphicsUnit]::Pixel)
}
function Center-Window($image, [double]$widthFraction, [double]$heightFraction) {
    if ($widthFraction -le 0 -or $widthFraction -gt 1 -or $heightFraction -le 0 -or $heightFraction -gt 1) {
        throw 'Requested centered footprint is outside the source frame.'
    }
    $w = $image.Width * $widthFraction; $h = $image.Height * $heightFraction
    return [Drawing.RectangleF]::new((($image.Width-$w)/2), (($image.Height-$h)/2), $w, $h)
}
function New-CanvasGraphics($bitmap) {
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $graphics.Clear([Drawing.Color]::FromArgb(23,34,35))
    $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $graphics.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    return $graphics
}
function Caption($g, [string]$text, $font, $brush, [int]$x, [int]$y) {
    $g.DrawString($text,$font,$brush,[Drawing.PointF]::new($x,$y))
}

$title = [Drawing.Font]::new('Segoe UI',24,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$body = [Drawing.Font]::new('Segoe UI',17,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$small = [Drawing.Font]::new('Segoe UI',14,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$paper = [Drawing.Brushes]::WhiteSmoke
$refInk = [Drawing.Brushes]::Wheat
$gameInk = [Drawing.Brushes]::PaleTurquoise
$header = 106; $rowHeight = 377; $footer = $header + $rowHeight*$scenes.Count
$sheetHeight = $footer + 38 + 25*$credits.Count
$index = [Drawing.Bitmap]::new(1500,$sheetHeight,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
$matched = [Drawing.Bitmap]::new(1160,$sheetHeight,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
$ig = New-CanvasGraphics $index; $mg = New-CanvasGraphics $matched
$localNotice = 'Bundled beside this image: CREDITS.txt (attribution and terms), manifest.json (source records) and layouts.csv (game cameras).'
$metresPerUnit = 3.0 # Art-review convention only; never used by the simulation.
try {
    Caption $ig 'Five battlefield surveys' $title $paper 16 8
    Caption $ig 'Layout comparison, not scale-matched. Full source photographs and north-up game maps; separate oblique views show civilian districts.' $body $paper 16 42
    Caption $ig 'ORIGINAL AERIAL PHOTOGRAPH' $body $refInk 16 74
    Caption $ig 'FULL FIELDGLASS MAP' $body $gameInk 475 74
    Caption $ig 'OBLIQUE GROUND TARGET / PLAY CAMERA' $body $gameInk 932 74
    Caption $mg 'Five centered, equal-footprint comparisons' $title $paper 16 8
    Caption $mg 'Art convention: 3 m per game unit. Not a calibrated simulation scale or a reconstruction of the photographed place.' $body $paper 16 42
    Caption $mg 'ORTHOPHOTO / CENTERED CROP, NORTH UP' $body $refInk 16 74
    Caption $mg 'FIELDGLASS / SAME CENTRAL FOOTPRINT, NORTH UP' $body $gameInk 587 74
    foreach ($graphics in $ig,$mg) {
        $y = $footer
        foreach ($credit in $credits) { Caption $graphics $credit $small $refInk 16 $y; $y += 25 }
        Caption $graphics $localNotice $small $paper 16 $y
    }
    for ($i=0; $i -lt $scenes.Count; ++$i) {
        $s = $scenes[$i]; $src = $s.Source; $m = $s.Layout; $label = $s.Name.ToUpperInvariant()
        $extent = "$($m.mapUnits) x $($m.mapUnits) game units"
        $physical = $metresPerUnit * [double]$m.mapUnits
        $footprint = [Math]::Min($physical,[Math]::Min([double]$src.ground_width_m,[double]$src.ground_height_m))
        $size = $footprint.ToString('0.##',[Globalization.CultureInfo]::InvariantCulture)
        $photo = $frame = $ground = $pair = $pg = $null
        try {
            $photo = [Drawing.Image]::FromFile($s.Photo); $frame = [Drawing.Image]::FromFile($s.Overhead); $ground = [Drawing.Image]::FromFile($s.Ground)
            $pair = [Drawing.Bitmap]::new(1448,1594,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
            $pg = New-CanvasGraphics $pair
            Caption $pg "$label  /  Layout comparison, not scale-matched" $title $paper 16 9
            Caption $pg "Aerial photograph  /  $($s.Place)  /  original width $($src.ground_width_m) m" $body $refInk 16 51
            Caption $pg "$($m.map)  /  $extent  /  frame width $($m.frameUnits) units" $body $gameInk 732 51
            Fit-Image $pg $photo 16 83 700 700
            Fit-Image $pg $frame 732 83 700 700
            Caption $pg "$($src.file)  /  original photograph, no crop" $small $refInk 16 790
            Caption $pg "Seed $($m.seed) / $($m.side)v$($m.side) / $($m.weather) / north up / no common physical scale" $small $gameInk 732 790
            Caption $pg "Ground target: $($m.groundTarget)" $title $paper 16 824
            Caption $pg "Original oblique frame / center X=$($m.groundX), Z=$($m.groundZ) / footprint at center height: $($m.groundAcross) x $($m.groundDepth) game units" $body $gameInk 16 861
            Fit-Image $pg $ground 16 889 1416 640
            Caption $pg $src.credit $small $refInk 16 1538
            Caption $pg $localNotice $small $paper 16 1563
            $pairPath = Join-Path $dest "$($s.Name)-pair.jpg"
            $pair.Save($pairPath,[Drawing.Imaging.ImageFormat]::Jpeg)
            Write-Output $pairPath
            if ($BaselineRoot) {
                $old = $baseline[$s.Name]
                if (-not $old -or $old.seed -ne $m.seed -or $old.side -ne $m.side -or $old.weather -ne $m.weather -or
                    $old.mapUnits -ne $m.mapUnits -or $old.frameUnits -ne $m.frameUnits -or $old.groundYaw -ne $m.groundYaw -or
                    $old.groundElevation -ne $m.groundElevation -or $old.groundAcross -ne $m.groundAcross -or $old.groundDepth -ne $m.groundDepth) {
                    throw "Incompatible map or camera settings in baseline for $label"
                }
                # Older runs have only the selected ground plate. A new run
                # also records a locked camera, independent of its best district.
                $oldSuffix = 'ground'
                if ($old.PSObject.Properties['referenceX']) {
                    $oldSuffix = 'matched'; $oldX = $old.referenceX; $oldZ = $old.referenceZ
                } else { $oldX = $old.groundX; $oldZ = $old.groundZ }
                if ($old.PSObject.Properties['referenceY']) { $oldY = $old.referenceY }
                else {
                    # Legacy layouts omitted height, but the production camera
                    # logged its XYZ alongside the exact bitmap filename.
                    $trace = Join-Path (Split-Path -Parent $baselineArt) 'art.txt'
                    $plate = [regex]::Escape("$($s.Name)-$oldSuffix.bmp")
                    $pose = @(Select-String -LiteralPath $trace -Pattern ('"' + $plate + '"\s+\d+x\d+\s+center XYZ=\(([-.\d]+),([-.\d]+),([-.\d]+)\)'))
                    if ($pose.Count -ne 1) { throw "Cannot verify legacy camera height for $label in $trace" }
                    $xyz = $pose[0].Matches[0].Groups
                    if ($xyz[1].Value -ne $oldX -or $xyz[3].Value -ne $oldZ) { throw "Legacy trace and registry disagree for $label" }
                    $oldY = $xyz[2].Value
                }
                if ($oldX -ne $m.referenceX -or $oldY -ne $m.referenceY -or $oldZ -ne $m.referenceZ) {
                    throw "Ground camera centers differ for $label"
                }
                $before = $beforeGround = $afterGround = $change = $cg = $null
                try {
                    $before = [Drawing.Image]::FromFile((Join-Path $baselineArt "$($s.Name)-overhead.bmp"))
                    $beforeGround = [Drawing.Image]::FromFile((Join-Path $baselineArt "$($s.Name)-$oldSuffix.bmp"))
                    $afterGround = [Drawing.Image]::FromFile((Join-Path $art "$($s.Name)-matched.bmp"))
                    $change = [Drawing.Bitmap]::new(1456,1300,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
                    $cg = New-CanvasGraphics $change
                    Caption $cg "$label  /  Before and after, unchanged cameras" $title $paper 16 8
                    Caption $cg "BEFORE  /  $($old.map), seed $($old.seed), $($old.side)v$($old.side), $($old.weather)" $body $refInk 16 44
                    Caption $cg "AFTER  /  same north-up survey, then the original player-scale view" $body $gameInk 736 44
                    Fit-Image $cg $before 16 76 704 704
                    Fit-Image $cg $frame 736 76 704 704
                    Caption $cg "Oblique view, XYZ=($oldX, $oldY, $oldZ)  /  $($m.groundAcross) x $($m.groundDepth) game units at camera center" $small $paper 16 795
                    Fit-Image $cg $beforeGround 16 830 704 453
                    Fit-Image $cg $afterGround 736 830 704 453
                    $changePath = Join-Path $dest "$($s.Name)-changes.jpg"
                    $change.Save($changePath,[Drawing.Imaging.ImageFormat]::Jpeg)
                    Write-Output $changePath
                } finally {
                    foreach ($item in $cg,$change,$afterGround,$beforeGround,$before) { if ($null -ne $item) { $item.Dispose() } }
                }
            }

            $y = $header + $i*$rowHeight
            Caption $ig "$label / $($s.Place) / full $($src.ground_width_m) m frame" $small $refInk 16 $y
            Caption $ig "$($m.map) / $extent" $small $gameInk 475 $y
            Caption $ig $m.groundTarget $small $gameInk 932 $y
            Fit-Image $ig $photo 16 ($y+23) 435 341
            Fit-Image $ig $frame 475 ($y+23) 433 341
            Fit-Image $ig $ground 932 ($y+23) 552 341

            $srcRect = Center-Window $photo ($footprint / [double]$src.ground_width_m) ($footprint / [double]$src.ground_height_m)
            $gameFraction = $footprint / ($metresPerUnit * [double]$m.frameUnits)
            $gameRect = Center-Window $frame $gameFraction $gameFraction
            Caption $mg "$label / $($s.Place) / central $size x $size m of $($src.ground_width_m) m original" $small $refInk 16 $y
            Caption $mg "$($m.map) / central $size x $size m from $extent" $small $gameInk 587 $y
            Fit-Image $mg $photo 16 ($y+23) 550 341 $srcRect
            Fit-Image $mg $frame 587 ($y+23) 557 341 $gameRect
        } finally {
            foreach ($item in $pg,$pair,$ground,$frame,$photo) { if ($null -ne $item) { $item.Dispose() } }
        }
    }
    $indexPath = Join-Path $dest 'all-regions.jpg'; $matchedPath = Join-Path $dest 'matched-footprints.jpg'
    $index.Save($indexPath,[Drawing.Imaging.ImageFormat]::Jpeg); $matched.Save($matchedPath,[Drawing.Imaging.ImageFormat]::Jpeg)
    Write-Output $indexPath; Write-Output $matchedPath
    $study = [Drawing.Bitmap]::new(1736,648,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $sg = New-CanvasGraphics $study
    try {
        Caption $sg 'One editable house, same camera' $title $paper 16 9
        Caption $sg 'INTACT' $body $gameInk 16 51
        Caption $sg 'FOUR SECONDS AFTER THE ROOF AND VERGE IMPACTS' $body $gameInk 876 51
        $i=0
        foreach ($name in 'surface-intact.bmp','surface-breached.bmp') {
            $image = [Drawing.Image]::FromFile((Join-Path $art $name))
            try { Fit-Image $sg $image (16+$i*860) 82 844 529 } finally { $image.Dispose() }
            ++$i
        }
        Caption $sg 'Controlled destruction study, shipping renderer. Original full-resolution frames and native art-run measurements available in captures.' $small $paper 16 614
        $path = Join-Path $dest 'surface-study.jpg'; $study.Save($path,[Drawing.Imaging.ImageFormat]::Jpeg); Write-Output $path
    } finally { $sg.Dispose(); $study.Dispose() }
} finally {
    $mg.Dispose(); $ig.Dispose(); $matched.Dispose(); $index.Dispose(); $small.Dispose(); $body.Dispose(); $title.Dispose()
}
