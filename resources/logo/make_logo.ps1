# Makes Kodama's logo files from its geometry: one spiral in a round head,
# "the echo". Run it after changing anything here; it overwrites
#   resources/logo/logo.svg        the full mark, a brush-like spiral
#   resources/logo/logo_small.svg  the cut for 24 px and smaller: fewer
#                                  turns, a heavy even line
#   resources/app_icon.ico         both, as the Windows app icon
#   src/ui/logo.h                  the small cut, for the title bar
# Windows only (System.Drawing draws the icon's pictures):
#   powershell -ExecutionPolicy Bypass -File resources/logo/make_logo.ps1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

# The brand's denim and shirt-white
$HEAD = '#2E4A6B'
$SPIRAL = '#F7F4EE'
# Up to this size, in pixels, the icon uses the small cut
$SMALL_MAX = 24
$ICON_SIZES = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256

$resources = Split-Path $PSScriptRoot -Parent
$repo = Split-Path $resources -Parent
$ci = [Globalization.CultureInfo]::InvariantCulture
function Format-Num($v) { ([math]::Round($v, 2)).ToString($ci) }

# Points along an Archimedean spiral on a 100 x 100 grid, as (x, y) pairs
# with the angle covered so far: the radius grows from 0 to R over `turns`,
# ending at `endDeg` (0 is right, 90 is down). Moved so its bounding box is
# centred on (cx, cy): the tail would otherwise pull it off-centre.
function Get-Spiral($cx, $cy, $R, $turns, $endDeg, $step) {
    $tmax = 2 * [math]::PI * $turns
    $phi = $endDeg * [math]::PI / 180 - $tmax
    $pts = New-Object System.Collections.ArrayList
    $t = 0.0
    while ($true) {
        if ($t -gt $tmax) { $t = $tmax }
        # Not $r: PowerShell's names ignore case, so that would be $R
        $radius = $R * $t / $tmax
        [void]$pts.Add(@($t, ($radius * [math]::Cos($t + $phi)), ($radius * [math]::Sin($t + $phi))))
        if ($t -ge $tmax) { break }
        $t += $step
    }
    $xs = $pts | ForEach-Object { $_[1] }; $ys = $pts | ForEach-Object { $_[2] }
    $ox = $cx - (($xs | Measure-Object -Minimum).Minimum + ($xs | Measure-Object -Maximum).Maximum) / 2
    $oy = $cy - (($ys | Measure-Object -Minimum).Minimum + ($ys | Measure-Object -Maximum).Maximum) / 2
    foreach ($p in $pts) { $p[1] += $ox; $p[2] += $oy }
    , $pts
}

# A shape is a circle, a filled polygon, or a line with round ends
function New-Circle($cx, $cy, $r, $fill) { @{ Kind = 'circle'; Cx = $cx; Cy = $cy; R = $r; Fill = $fill } }

# The full mark: the spiral as a stroke that's thin at the centre and
# swells towards the tail, drawn as its outline, with round ends
function Get-FullMark {
    $p = Get-Spiral 50 49 33 2.1 70 0.05
    $tmax = $p[$p.Count - 1][0]
    $w0 = 2.2; $w1 = 9
    $left = New-Object System.Collections.ArrayList; $right = New-Object System.Collections.ArrayList
    for ($i = 0; $i -lt $p.Count; $i++) {
        $a = $p[[math]::Max(0, $i - 1)]; $b = $p[[math]::Min($p.Count - 1, $i + 1)]
        $dx = $b[1] - $a[1]; $dy = $b[2] - $a[2]
        $len = [math]::Sqrt($dx * $dx + $dy * $dy); if ($len -eq 0) { $len = 1 }
        $nx = -$dy / $len; $ny = $dx / $len
        $half = ($w0 + ($w1 - $w0) * [math]::Pow($p[$i][0] / $tmax, 0.85)) / 2
        [void]$left.Add(@(($p[$i][1] + $nx * $half), ($p[$i][2] + $ny * $half)))
        [void]$right.Add(@(($p[$i][1] - $nx * $half), ($p[$i][2] - $ny * $half)))
    }
    $right.Reverse()
    $first = $p[0]; $last = $p[$p.Count - 1]
    @(
        (New-Circle 50 50 46 $HEAD),
        @{ Kind = 'polygon'; Points = (@($left) + @($right)); Fill = $SPIRAL },
        (New-Circle $first[1] $first[2] ($w0 / 2) $SPIRAL),
        (New-Circle $last[1] $last[2] ($w1 / 2) $SPIRAL)
    )
}

# The small cut: one and a bit turns, a heavy even line, a slightly bigger
# head, so it still reads as a spiral at 16 px
function Get-SmallMark {
    $p = Get-Spiral 50 50 30 1.3 60 0.12
    @(
        (New-Circle 50 50 48 $HEAD),
        @{ Kind = 'line'; Points = @($p | ForEach-Object { , @($_[1], $_[2]) }); Width = 13; Color = $SPIRAL }
    )
}

# --- SVG ---------------------------------------------------------------

function Get-PathData($points) { 'M' + (($points | ForEach-Object { (Format-Num $_[0]) + ' ' + (Format-Num $_[1]) }) -join 'L') }

# Single quotes throughout, so it can sit in a C++ string as it is
function ConvertTo-Svg($shapes) {
    $body = foreach ($s in $shapes) {
        switch ($s.Kind) {
            'circle' { "<circle cx='$(Format-Num $s.Cx)' cy='$(Format-Num $s.Cy)' r='$(Format-Num $s.R)' fill='$($s.Fill)'/>" }
            'polygon' { "<path d='$(Get-PathData $s.Points)Z' fill='$($s.Fill)'/>" }
            'line' { "<path d='$(Get-PathData $s.Points)' fill='none' stroke='$($s.Color)' stroke-width='$($s.Width)' stroke-linecap='round' stroke-linejoin='round'/>" }
        }
    }
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>" + ($body -join '') + '</svg>'
}

# --- Pictures for the icon ----------------------------------------------

function ConvertTo-Color($hex) { [Drawing.ColorTranslator]::FromHtml($hex) }
function ConvertTo-PointArray($points, $k) { [Drawing.PointF[]]@($points | ForEach-Object { New-Object Drawing.PointF ([float]($_[0] * $k)), ([float]($_[1] * $k)) }) }

# The shapes as a size x size PNG, on a clear ground. Drawn 4 times as big
# and scaled down, which smooths the edges better than drawing small.
function Get-Png($shapes, $size) {
    $big = $size * 4; $k = $big / 100.0
    $hi = New-Object Drawing.Bitmap $big, $big, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($hi)
    $g.SmoothingMode = 'AntiAlias'; $g.Clear([Drawing.Color]::Transparent)
    foreach ($s in $shapes) {
        switch ($s.Kind) {
            'circle' {
                $brush = New-Object Drawing.SolidBrush (ConvertTo-Color $s.Fill)
                $g.FillEllipse($brush, [float](($s.Cx - $s.R) * $k), [float](($s.Cy - $s.R) * $k), [float](2 * $s.R * $k), [float](2 * $s.R * $k))
                $brush.Dispose()
            }
            'polygon' {
                $brush = New-Object Drawing.SolidBrush (ConvertTo-Color $s.Fill)
                $g.FillPolygon($brush, (ConvertTo-PointArray $s.Points $k))
                $brush.Dispose()
            }
            'line' {
                $pen = New-Object Drawing.Pen (ConvertTo-Color $s.Color), ([float]($s.Width * $k))
                $pen.StartCap = 'Round'; $pen.EndCap = 'Round'; $pen.LineJoin = 'Round'
                $g.DrawLines($pen, (ConvertTo-PointArray $s.Points $k))
                $pen.Dispose()
            }
        }
    }
    $g.Dispose()
    $out = New-Object Drawing.Bitmap $size, $size, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($out)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.CompositingQuality = 'HighQuality'
    $g.Clear([Drawing.Color]::Transparent)
    $g.DrawImage($hi, 0, 0, $size, $size)
    $g.Dispose(); $hi.Dispose()
    $stream = New-Object IO.MemoryStream
    $out.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
    $out.Dispose()
    , $stream.ToArray()
}

# An .ico of PNG pictures, which Windows reads from Vista on
function Write-Ico($path, $pictures) {
    $stream = New-Object IO.MemoryStream
    $w = New-Object IO.BinaryWriter $stream
    $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$pictures.Count)
    $offset = 6 + 16 * $pictures.Count
    foreach ($p in $pictures) {
        $side = if ($p.Size -ge 256) { 0 } else { $p.Size }
        $w.Write([byte]$side); $w.Write([byte]$side); $w.Write([byte]0); $w.Write([byte]0)
        $w.Write([uint16]1); $w.Write([uint16]32)
        $w.Write([uint32]$p.Png.Length); $w.Write([uint32]$offset)
        $offset += $p.Png.Length
    }
    foreach ($p in $pictures) { $w.Write([byte[]]$p.Png) }
    $w.Flush()
    [IO.File]::WriteAllBytes($path, $stream.ToArray())
}

# --- Write it all ---------------------------------------------------------

$utf8 = New-Object Text.UTF8Encoding($false)
$full = Get-FullMark
$small = Get-SmallMark
$smallSvg = ConvertTo-Svg $small

[IO.File]::WriteAllText("$PSScriptRoot\logo.svg", (ConvertTo-Svg $full) + "`n", $utf8)
[IO.File]::WriteAllText("$PSScriptRoot\logo_small.svg", $smallSvg + "`n", $utf8)

$pictures = foreach ($size in $ICON_SIZES) {
    @{ Size = $size; Png = (Get-Png $(if ($size -le $SMALL_MAX) { $small } else { $full }) $size) }
}
Write-Ico "$resources\app_icon.ico" $pictures

$header = @"
#pragma once

// Kodama's logo, the small cut: one spiral in a round head, denim and
// shirt-white, drawn to read at 16 to 24 px. Made by
// resources/logo/make_logo.ps1 from the same shapes as the app icon: change
// it there and run it again, rather than editing this file.
// Load it with Fl_SVG_Image(nullptr, LOGO_SMALL), then scale() it.
inline constexpr const char* LOGO_SMALL =
    "$smallSvg";
"@
[IO.File]::WriteAllText("$repo\src\ui\logo.h", $header.Replace("`r`n", "`n") + "`n", $utf8)

Write-Host "Wrote logo.svg, logo_small.svg, app_icon.ico ($($ICON_SIZES -join ', ') px) and src/ui/logo.h"
