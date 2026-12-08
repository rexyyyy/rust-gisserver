# Render RustGIS logo assets to PNG using GDI+ (System.Drawing)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$png  = Join-Path $root 'png'
if (-not (Test-Path $png)) { New-Item -ItemType Directory -Path $png | Out-Null }

function C([string]$hex) {
    $h = $hex.TrimStart('#')
    [System.Drawing.Color]::FromArgb(
        [Convert]::ToInt32($h.Substring(0,2),16),
        [Convert]::ToInt32($h.Substring(2,2),16),
        [Convert]::ToInt32($h.Substring(4,2),16))
}

function RoundedRectPath([single]$x,[single]$y,[single]$w,[single]$h,[single]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r*2
    $p.AddArc($x,        $y,        $d,$d,180,90)
    $p.AddArc($x+$w-$d,  $y,        $d,$d,270,90)
    $p.AddArc($x+$w-$d,  $y+$h-$d,  $d,$d,  0,90)
    $p.AddArc($x,        $y+$h-$d,  $d,$d, 90,90)
    $p.CloseFigure()
    $p
}

function Grad([single]$x,[single]$y,[single]$w,[single]$h,[double]$angleDeg,
              [string[]]$hexes,[single[]]$positions) {
    $rect = New-Object System.Drawing.RectangleF($x,$y,$w,$h)
    $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, (C $hexes[0]), (C $hexes[-1]), [single]$angleDeg)
    $cb = New-Object System.Drawing.Drawing2D.ColorBlend
    $cb.Colors    = [System.Drawing.Color[]]($hexes | ForEach-Object { C $_ })
    $cb.Positions = $positions
    $b.InterpolationColors = $cb
    $b
}

function PF([double[]]$flat) {
    $pts = New-Object 'System.Drawing.PointF[]' ($flat.Length/2)
    for ($i=0; $i -lt $pts.Length; $i++) {
        $pts[$i] = New-Object System.Drawing.PointF ([single]$flat[2*$i], [single]$flat[2*$i+1])
    }
    $pts
}

$L  = @(8,24.5, 23,9.5, 23,39.5, 8,54.5)
$R  = @(41,24.5, 56,9.5, 56,39.5, 41,54.5)
$M  = @(39.5,54.5, 24.5,39.5, 24.5,9.5, 39.5,24.5)
$Ls = @(9,24, 23,10, 23,40, 9,54)
$Rs = @(41,24, 55,10, 55,40, 41,54)
$Ms = @(39,55, 24,40, 24,10, 39,25)

function Draw-IconFull($g) {
    $plate = Grad 1.5 1.5 61 61 45 @('#232833','#12151C') @(0,1)
    $rr = RoundedRectPath 1.5 1.5 61 61 15
    $g.FillPath($plate,$rr)
    $pen = New-Object System.Drawing.Pen((C '#3A4152'),1)
    $g.DrawPath($pen,$rr)
    $steel = Grad 8 9.5 15 45 59.04 @('#66BB6A','#2E7D32') @(0,1)
    $g.FillPolygon($steel,(PF $L))
    $steel2 = Grad 41 9.5 15 45 59.04 @('#66BB6A','#2E7D32') @(0,1)
    $g.FillPolygon($steel2,(PF $R))
    $rust = Grad 24.5 9.5 15 45 51.34 @('#F8A15C','#D9642A','#A8320C') @(0,0.55,1)
    $g.FillPolygon($rust,(PF $M))
}

function Draw-IconSmall($g) {
    $rr = RoundedRectPath 0 0 64 64 15
    $g.FillPath((New-Object System.Drawing.SolidBrush((C '#141821'))),$rr)
    $steel = Grad 9 10 14 44 59.04 @('#66BB6A','#388E3C') @(0,1)
    $g.FillPolygon($steel,(PF $Ls))
    $steel2 = Grad 41 10 14 44 59.04 @('#66BB6A','#388E3C') @(0,1)
    $g.FillPolygon($steel2,(PF $Rs))
    $rust = Grad 24 10 15 45 51.34 @('#F8A15C','#C24E1A') @(0,1)
    $g.FillPolygon($rust,(PF $Ms))
}

function Render-Icon([string]$variant,[int]$size,[string]$file) {
    $bmp = New-Object System.Drawing.Bitmap($size,$size,[System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode  = 'AntiAlias'
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.Clear([System.Drawing.Color]::Transparent)
    $k = $size/64.0
    $g.ScaleTransform([single]$k,[single]$k) | Out-Null
    if ($variant -eq 'full') { Draw-IconFull $g } else { Draw-IconSmall $g }
    $g.Dispose()
    $bmp.Save((Join-Path $png $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

# ---- horizontal wordmark ----
$ff = New-Object System.Drawing.FontFamily('Segoe UI')
function EmSizePx([single]$px) { $px }  # device-independent 1:1

function TextTop([System.Drawing.FontFamily]$fam,[int]$style,[single]$px,[single]$baseline) {
    $emH = $fam.GetEmHeight($style)
    $asc = $fam.GetCellAscent($style)
    $baseline - ($px * $asc / $emH)
}

function Render-Logo([string]$theme,[int]$scale,[string]$file) {
    $W = 420*$scale; $H = 96*$scale
    $bmp = New-Object System.Drawing.Bitmap($W,$H,[System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.ScaleTransform([single]$scale,[single]$scale) | Out-Null

    # mark (same geometry as full icon, no plate), group translate(16,16)
    $g.TranslateTransform(16,16) | Out-Null
    $green = Grad 8 9.5 15 45 59.04 @('#66BB6A','#2E7D32') @(0,1)
    $g.FillPolygon($green,(PF $L))
    $green2 = Grad 41 9.5 15 45 59.04 @('#66BB6A','#2E7D32') @(0,1)
    $g.FillPolygon($green2,(PF $R))
    $rust = Grad 24.5 9.5 15 45 51.34 @('#F8A15C','#D9642A','#A8320C') @(0,0.55,1)
    $g.FillPolygon($rust,(PF $M))
    $g.ResetTransform()
    $g.ScaleTransform([single]$scale,[single]$scale) | Out-Null

    if ($theme -eq 'light') {
        $cWord = '#1B212C'; $cAccent = '#C24E1A'; $cSub = '#6B7480'
    } else {
        $cWord = '#E8ECF3'; $cAccent = '#D9642A'; $cSub  = '#7E8797'
    }

    $sf = [System.Drawing.StringFormat]::GenericTypographic
    $boldStyle = [int][System.Drawing.FontStyle]::Bold
    $f1 = New-Object System.Drawing.Font($ff, 38, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $y1 = TextTop $ff $boldStyle 38 56
    $wGis = $g.MeasureString('gis',$f1,[System.Drawing.PointF]::Empty,$sf).Width
    $g.DrawString('gis',$f1,(New-Object System.Drawing.SolidBrush((C $cWord))),104,$y1,$sf)
    $g.DrawString('server',$f1,(New-Object System.Drawing.SolidBrush((C $cAccent))),(104+$wGis+0.5),$y1,$sf)

    $regStyle = [int][System.Drawing.FontStyle]::Regular
    $f2 = New-Object System.Drawing.Font($ff, 13, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
    $y2 = TextTop $ff $regStyle 13 78
    $x = 106.0
    foreach ($ch in 'RUST MAP SERVER'.ToCharArray()) {
        $g.DrawString([string]$ch,$f2,(New-Object System.Drawing.SolidBrush((C $cSub))),$x,$y2,$sf)
        $x += $g.MeasureString([string]$ch,$f2,[System.Drawing.PointF]::Empty,$sf).Width + 2.6
    }

    $g.Dispose()
    $bmp.Save((Join-Path $png $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

foreach ($s in 48,64,128,256,512) { Render-Icon 'full' $s ("icon_full_{0}.png" -f $s) }
foreach ($s in 16,24,32)          { Render-Icon 'small' $s ("icon_small_{0}.png" -f $s) }
Render-Logo 'dark'  2 'logo_horizontal_text-light.png'
Render-Logo 'light' 2 'logo_horizontal_text-dark.png'

Get-ChildItem $png | Select-Object Name,Length | Format-Table -AutoSize
