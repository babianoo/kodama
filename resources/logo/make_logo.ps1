# Makes Kodama's logo files from its geometry: a little face with leaves for
# hair, drawn like a cartoon, in ink outlines. Run it after changing anything
# here; it overwrites
#   resources/logo/logo.svg        the full mark: an egg-shaped head, two
#                                  tall eyes, a brush spiral for a mouth, and
#                                  two veined leaves draped over the crown,
#                                  with a small one standing at the top; a
#                                  thick ink outline round it all, thin ones
#                                  inside
#   resources/logo/logo_small.svg  the cut for 24 px and smaller: the same
#                                  outline, bigger eyes, an even-line mouth,
#                                  plain leaves, no inner lines
#   resources/app_icon.ico         both, as the Windows app icon
#   src/ui/logo.h                  the small cut, for the title bar
# Windows only (System.Drawing draws the icon's pictures):
#   powershell -ExecutionPolicy Bypass -File resources/logo/make_logo.ps1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

# The brand's denim, shirt-white, gold and ink
$HEAD = '#2E4A6B'
$FACE = '#F7F4EE'
$LEAF = '#D9A441'
$INK = '#1E2633'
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

# A shape is a circle, a filled polygon, or a line with round ends. Points
# are (x, y) pairs, kept in ArrayLists: a loop that outputs a pair would
# have PowerShell flatten it.
function New-Circle([double]$cx, [double]$cy, [double]$r, $fill) { @{ Kind = 'circle'; Cx = $cx; Cy = $cy; R = $r; Fill = $fill } }
function New-Polygon($points, $fill) { @{ Kind = 'polygon'; Points = @($points); Fill = $fill } }
function New-Line($points, [double]$width, $color) { @{ Kind = 'line'; Points = @($points); Width = $width; Color = $color } }

# Copies of circles and polygons, outlined: a line `width` wide along their
# edge, in `color`, with round corners. Optionally filled in another colour.
function Add-Outline($shapes, $color, [double]$width, $fill = $null) {
    foreach ($s in $shapes) {
        $copy = $s.Clone()
        if ($s.Kind -ne 'line') {
            $copy.Stroke = $color; $copy.StrokeWidth = $width
            if ($fill) { $copy.Fill = $fill }
        }
        $copy
    }
}

# The spiral as a stroke that's w0 wide at the centre and swells to w1 at
# the tail, drawn as its outline, with round ends
function Get-Brush([double]$cx, [double]$cy, [double]$R, [double]$turns, [double]$endDeg, [double]$w0, [double]$w1, $col) {
    $p = Get-Spiral $cx $cy $R $turns $endDeg 0.05
    $tmax = $p[$p.Count - 1][0]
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
    New-Polygon (@($left) + @($right)) $col
    New-Circle $first[1] $first[2] ($w0 / 2) $col
    New-Circle $last[1] $last[2] ($w1 / 2) $col
}

# The spiral as an even line, for the small cut
function Get-SpiralLine([double]$cx, [double]$cy, [double]$R, [double]$turns, [double]$endDeg, [double]$width, $col) {
    $p = Get-Spiral $cx $cy $R $turns $endDeg 0.08
    $pts = New-Object System.Collections.ArrayList
    foreach ($q in $p) { [void]$pts.Add(@($q[1], $q[2])) }
    New-Line $pts $width $col
}

# An eye: an oval rx by ry around (cx, cy), tipped rot degrees clockwise
function Get-Eye([double]$cx, [double]$cy, [double]$rx, [double]$ry, [double]$rot, $col) {
    $c = [math]::Cos($rot * [math]::PI / 180); $s = [math]::Sin($rot * [math]::PI / 180)
    $pts = New-Object System.Collections.ArrayList
    for ($i = 0; $i -lt 64; $i++) {
        $th = 2 * [math]::PI * $i / 64
        $x = $rx * [math]::Cos($th); $y = $ry * [math]::Sin($th)
        [void]$pts.Add(@(($cx + $x * $c - $y * $s), ($cy + $x * $s + $y * $c)))
    }
    New-Polygon $pts $col
}

# The head: an oval a little taller than wide, and a little narrower at the
# chin than at the brow, like an egg. a = half width, b = half height,
# k = how much the chin narrows.
function Get-Head([double]$a, [double]$b, [double]$k, $col) {
    $pts = New-Object System.Collections.ArrayList
    for ($i = 0; $i -lt 96; $i++) {
        $th = 2 * [math]::PI * $i / 96; $sn = [math]::Sin($th)
        [void]$pts.Add(@((50 + $a * [math]::Cos($th) * (1 - $k * $sn)), (50 + $b * $sn)))
    }
    New-Polygon $pts $col
}

# The top of that head, above y = ycut: a cap, drawn in ink, so no head
# shows in the notch between the leaves, where they part
function Get-Crown([double]$a, [double]$b, [double]$k, [double]$ycut, $col) {
    $pts = New-Object System.Collections.ArrayList
    for ($i = 0; $i -lt 400; $i++) {
        $th = 2 * [math]::PI * $i / 400; $sn = [math]::Sin($th)
        $y = 50 + $b * $sn
        if ($y -lt $ycut) { [void]$pts.Add(@((50 + $a * [math]::Cos($th) * (1 - $k * $sn)), $y)) }
    }
    New-Polygon $pts $col
}

# A leaf from its base (bx, by) towards its tip (tx, ty), wid wide at most,
# its midline bowed sideways by bend, and its tip curling further the same
# way. With a vein colour, a midrib and side veins branching off it.
function Get-Leaf([double]$bx, [double]$by, [double]$tx, [double]$ty, [double]$wid, [double]$bend, $col, $vein = $null, [double]$vw = 1.6) {
    # A touch smaller than the numbers say: the tip pulled 8% towards the
    # base, the width 10% narrower
    $tx = $bx + 0.92 * ($tx - $bx); $ty = $by + 0.92 * ($ty - $by)
    $dx = $tx - $bx; $dy = $ty - $by; $len = [math]::Sqrt($dx * $dx + $dy * $dy)
    $ux = $dx / $len; $uy = $dy / $len
    # The midline: a quadratic from base to tip, bowed sideways by bend
    $cx = $bx + 0.5 * $dx - $uy * $bend; $cy = $by + 0.5 * $dy + $ux * $bend
    $hmax = 0.62 * 0.9 * $wid
    # Over the last 40% the midline curls a few units further, so the tip flicks
    $hook = [math]::Sign($bend) * [math]::Min(0.11 * $len, 5.5)
    # Not $mid or $p: scriptblocks see the caller's names, so keep these apart
    $spine = {
        param([double]$t)
        $px = (1 - $t) * (1 - $t) * $bx + 2 * $t * (1 - $t) * $cx + $t * $t * $tx
        $py = (1 - $t) * (1 - $t) * $by + 2 * $t * (1 - $t) * $cy + $t * $t * $ty
        # 0.0, not 0: with an int first, Max picks its int overload
        $h = [math]::Max(0.0, ($t - 0.6) / 0.4); $h = $h * $h * $hook
        , @(($px - $uy * $h), ($py + $ux * $h))
    }
    # A point on the midline, the unit normal there, and the half width there
    $at = {
        param([double]$t)
        $s0 = & $spine $t
        $sa = & $spine ([math]::Max(0.0, $t - 0.004)); $sb = & $spine ([math]::Min(1.0, $t + 0.004))
        $gx = $sb[0] - $sa[0]; $gy = $sb[1] - $sa[1]
        $gl = [math]::Sqrt($gx * $gx + $gy * $gy)
        # Rounded at both ends, widest a little before the middle
        $hw = $hmax * [math]::Pow([math]::Max(0.0, [math]::Sin([math]::PI * [math]::Pow($t, 0.85))), 0.9)
        , @($s0[0], $s0[1], (-$gy / $gl), ($gx / $gl), $hw)
    }
    $steps = 56
    $outline = New-Object System.Collections.ArrayList
    for ($i = 0; $i -le $steps; $i++) { $v = & $at ($i / $steps); [void]$outline.Add(@(($v[0] + $v[2] * $v[4]), ($v[1] + $v[3] * $v[4]))) }
    for ($i = $steps; $i -ge 0; $i--) { $v = & $at ($i / $steps); [void]$outline.Add(@(($v[0] - $v[2] * $v[4]), ($v[1] - $v[3] * $v[4]))) }
    New-Polygon $outline $col
    if ($vein) {
        $rib = New-Object System.Collections.ArrayList
        for ($i = 2; $i -le 46; $i++) { $v = & $at ($i / $steps); [void]$rib.Add(@($v[0], $v[1])) }
        New-Line $rib $vw $vein
        $branches = @(if ($len -gt 30) { 0.2, 0.36, 0.52, 0.68 } elseif ($len -gt 14) { 0.28, 0.5 })
        for ($b = 0; $b -lt $branches.Count; $b++) {
            # Shorter towards the tip, as on a real leaf: the first pair
            # reaches 75% of the way to the edge, the last 40%, and each
            # runs less far along the leaf
            $k = if ($branches.Count -gt 1) { $b / ($branches.Count - 1) } else { 0.0 }
            $t0 = $branches[$b]; $reach = 0.75 - 0.35 * $k; $span = 0.15 - 0.065 * $k
            foreach ($side in 1, -1) {
                # A quadratic from the midrib out towards the edge, curving tipwards
                $v0 = & $at $t0; $vq = & $at ($t0 + 0.4 * $span); $ve = & $at ($t0 + $span)
                $qx = $vq[0] + $side * $vq[2] * 0.55 * $reach * $vq[4]; $qy = $vq[1] + $side * $vq[3] * 0.55 * $reach * $vq[4]
                $ex = $ve[0] + $side * $ve[2] * $reach * $ve[4]; $ey = $ve[1] + $side * $ve[3] * $reach * $ve[4]
                $branch = New-Object System.Collections.ArrayList
                for ($j = 0; $j -le 10; $j++) {
                    $u = $j / 10
                    [void]$branch.Add(@(((1 - $u) * (1 - $u) * $v0[0] + 2 * $u * (1 - $u) * $qx + $u * $u * $ex),
                                        ((1 - $u) * (1 - $u) * $v0[1] + 2 * $u * (1 - $u) * $qy + $u * $u * $ey)))
                }
                New-Line $branch ($vw * 0.65) $vein
            }
        }
    }
}

# The shapes scaled by k about (50, 50), then moved so that point lands on (x0, y0)
function Move-Shapes($shapes, [double]$x0, [double]$y0, [double]$k) {
    foreach ($sh in $shapes) {
        $pts = New-Object System.Collections.ArrayList
        foreach ($q in @($sh.Points)) { if ($q) { [void]$pts.Add(@(($x0 + $k * ($q[0] - 50)), ($y0 + $k * ($q[1] - 50)))) } }
        $moved = switch ($sh.Kind) {
            'circle' { New-Circle ($x0 + $k * ($sh.Cx - 50)) ($y0 + $k * ($sh.Cy - 50)) ($sh.R * $k) $sh.Fill }
            'polygon' { New-Polygon $pts $sh.Fill }
            'line' { New-Line $pts ($sh.Width * $k) $sh.Color }
        }
        if ($sh.Stroke) { $moved.Stroke = $sh.Stroke; $moved.StrokeWidth = $sh.StrokeWidth * $k }
        $moved
    }
}

# The full mark: the face, a little smaller and lower so the leaves sit on
# its crown, then the leaves over it: one sweeping left and one right,
# drooping past the head's sides, and a small one standing at the top.
# All of it in ink outlines, like a cartoon: first the whole silhouette in
# ink, a thick line round it, then each part with a thin line along its
# edge. Each leaf goes on whole, veins and all, so one on top hides the
# lines of the one under it. Then all of it a touch smaller, so the thick
# line stays inside the square.
function Get-FullMark {
    $head = @(Get-Head 43 48 0.09 $HEAD)
    # A mouth of one and a half turns with a fuller start, so its centre
    # stays open with a line round it
    $mouth = @(Get-Brush 50 67 16 1.5 200 3.2 6.6 $FACE)
    $leaves = @(Get-Leaf 41 23 95 50 16 -9 $LEAF $INK), @(Get-Leaf 59 22 5 51 17 9 $LEAF $INK), @(Get-Leaf 51 22 41 3 8 -3 $LEAF $INK 1.2)
    $leafPolys = @($leaves | ForEach-Object { $_ } | Where-Object { $_.Kind -eq 'polygon' })
    # Not $face: names ignore case, so that would be $FACE, the colour
    $parts = @(Add-Outline $head $INK 1.6) +
             # The crown, where the leaves part, is ink: part of the thick line
             @(Get-Crown 43 48 0.09 18 $INK) +
             @(Add-Outline (@(Get-Eye 33.5 37.5 7.6 10.4 -7 $FACE) + @(Get-Eye 66.5 40 6.6 9 6 $FACE)) $INK 1.4) +
             # The mouth's line is drawn behind it, as one, so its end caps
             # leave no seams
             @(Add-Outline $mouth $INK 2.4 $INK) + $mouth
    $all = @(Add-Outline (@(Move-Shapes $head 50 58 0.84) + $leafPolys) $INK 7 $INK) + @(Move-Shapes $parts 50 58 0.84)
    foreach ($leaf in $leaves) { $all += @(Add-Outline $leaf $INK 1.8) }
    Move-Shapes $all 50 49 0.95
}

# The small cut, to read at 16 px: the same outline, so the same egg-shaped
# head, the notch between the leaves, their drooping tips and the top leaf,
# and the thick ink line round it all, but the face a touch bigger, bigger
# eyes, a mouth of one even turn, and no veins or inner lines
function Get-SmallMark {
    $head = @(Get-Head 43 48 0.1 $HEAD)
    $leaves = @(Get-Leaf 42 20 97 46 15 -8 $LEAF) + @(Get-Leaf 58 19 3 47 16 8 $LEAF) + @(Get-Leaf 51 21 41 1 12 -3 $LEAF)
    $parts = $head + @(Get-Crown 43 48 0.1 18 $INK) +
             @(Get-Eye 32.5 39 9.6 12.6 -7 $FACE) + @(Get-Eye 67.5 41.5 8.4 11 6 $FACE) +
             @(Get-SpiralLine 50 70 13 1.05 200 8.5 $FACE)
    $all = @(Add-Outline (@(Move-Shapes $head 50 57 0.9) + $leaves) $INK 8 $INK) + @(Move-Shapes $parts 50 57 0.9) + $leaves
    Move-Shapes $all 50 48.5 0.92
}

# --- SVG ---------------------------------------------------------------

function Get-PathData($points) { 'M' + (($points | ForEach-Object { (Format-Num $_[0]) + ' ' + (Format-Num $_[1]) }) -join 'L') }

# Single quotes throughout, so it can sit in a C++ string as it is
function ConvertTo-Svg($shapes) {
    $body = foreach ($s in $shapes) {
        $line = if ($s.Stroke) { " stroke='$($s.Stroke)' stroke-width='$(Format-Num $s.StrokeWidth)' stroke-linejoin='round'" } else { '' }
        switch ($s.Kind) {
            'circle' { "<circle cx='$(Format-Num $s.Cx)' cy='$(Format-Num $s.Cy)' r='$(Format-Num $s.R)' fill='$($s.Fill)'$line/>" }
            'polygon' { "<path d='$(Get-PathData $s.Points)Z' fill='$($s.Fill)'$line/>" }
            'line' { "<path d='$(Get-PathData $s.Points)' fill='none' stroke='$($s.Color)' stroke-width='$(Format-Num $s.Width)' stroke-linecap='round' stroke-linejoin='round'/>" }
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
        $pen = $null
        if ($s.Stroke) {
            $pen = New-Object Drawing.Pen (ConvertTo-Color $s.Stroke), ([float]($s.StrokeWidth * $k))
            $pen.LineJoin = 'Round'
        }
        switch ($s.Kind) {
            'circle' {
                $brush = New-Object Drawing.SolidBrush (ConvertTo-Color $s.Fill)
                $box = @([float](($s.Cx - $s.R) * $k), [float](($s.Cy - $s.R) * $k), [float](2 * $s.R * $k), [float](2 * $s.R * $k))
                $g.FillEllipse($brush, $box[0], $box[1], $box[2], $box[3])
                if ($pen) { $g.DrawEllipse($pen, $box[0], $box[1], $box[2], $box[3]); $pen.Dispose() }
                $brush.Dispose()
            }
            'polygon' {
                $brush = New-Object Drawing.SolidBrush (ConvertTo-Color $s.Fill)
                $points = ConvertTo-PointArray $s.Points $k
                $g.FillPolygon($brush, $points)
                if ($pen) { $g.DrawPolygon($pen, $points); $pen.Dispose() }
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

// Kodama's logo, the small cut: a denim face with shirt-white eyes and
// spiral mouth, gold leaves for hair, and a thick ink line round it all,
// drawn to read at 16 to 24 px. Made by
// resources/logo/make_logo.ps1 from the same shapes as the app icon: change
// it there and run it again, rather than editing this file.
// Load it with Fl_SVG_Image(nullptr, LOGO_SMALL), then scale() it.
inline constexpr const char* LOGO_SMALL =
    "$smallSvg";
"@
[IO.File]::WriteAllText("$repo\src\ui\logo.h", $header.Replace("`r`n", "`n") + "`n", $utf8)

Write-Host "Wrote logo.svg, logo_small.svg, app_icon.ico ($($ICON_SIZES -join ', ') px) and src/ui/logo.h"
