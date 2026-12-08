$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$png  = Join-Path $root 'png'
$icoDir = Join-Path $root 'ico'
if (-not (Test-Path $icoDir)) { New-Item -ItemType Directory -Path $icoDir | Out-Null }

function Encode-Dib([string]$file) {
    $src = New-Object System.Drawing.Bitmap((Join-Path $png $file))
    $w = $src.Width; $h = $src.Height
    $rect = New-Object System.Drawing.Rectangle(0,0,$w,$h)
    $data = $src.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $stride = [Math]::Abs($data.Stride)
    $buf = New-Object 'byte[]' ($stride * $h)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $buf, 0, $buf.Length)
    $src.UnlockBits($data); $src.Dispose()

    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    $bw.Write([uint32]40); $bw.Write([int32]$w); $bw.Write([int32]($h*2))
    $bw.Write([uint16]1); $bw.Write([uint16]32); $bw.Write([uint32]0)
    $bw.Write([uint32]($stride*$h)); $bw.Write([int32]2835); $bw.Write([int32]2835)
    $bw.Write([uint32]0); $bw.Write([uint32]0)
    $row = New-Object 'byte[]' $stride
    for ($y = $h-1; $y -ge 0; $y--) {
        [Array]::Copy($buf, $y*$stride, $row, 0, $stride)
        $bw.Write($row)
    }
    $maskStride = [int]([Math]::Ceiling($w/32.0))*4
    $bw.Write((New-Object 'byte[]' ($maskStride*$h)))
    $bw.Flush()
    $bytes = $ms.ToArray()
    $bw.Dispose(); $ms.Dispose()
    return $bytes   # byte[]; callers must capture with @() + index or use pipeline-safe assignment
}

function Build-Ico([object[]]$list, [string]$out) {
    $payload = New-Object System.IO.MemoryStream
    $meta = @()
    foreach ($e in $list) {
        if ($e.enc -eq 'png') {
            $bytes = [byte[]][IO.File]::ReadAllBytes((Join-Path $png $e.f))
        } else {
            $bytes = [byte[]](Encode-Dib $e.f)
        }
        $meta += [pscustomobject]@{ n = $e.n; off = $payload.Position; len = $bytes.Length }
        $payload.Write($bytes, 0, $bytes.Length)
    }
    $header = New-Object System.IO.MemoryStream
    $hb = New-Object System.IO.BinaryWriter($header)
    $hb.Write([uint16]0); $hb.Write([uint16]1); $hb.Write([uint16]$meta.Count)
    foreach ($m in $meta) {
        $dim = [byte]($(if ($m.n -ge 256) {0} else {$m.n}))
        $hb.Write($dim); $hb.Write($dim); $hb.Write([byte]0); $hb.Write([byte]0)
        $hb.Write([uint16]1); $hb.Write([uint16]32)
        $hb.Write([uint32]$m.len); $hb.Write([uint32](6 + 16*$meta.Count + $m.off))
    }
    $hb.Flush()
    $final = New-Object System.IO.MemoryStream
    $header.WriteTo($final); $payload.WriteTo($final)
    [IO.File]::WriteAllBytes($out, $final.ToArray())
    $hb.Dispose(); $header.Dispose(); $payload.Dispose(); $final.Dispose()
}

$full = @(
    @{n=16;  enc='dib'; f='icon_small_16.png'},
    @{n=24;  enc='dib'; f='icon_small_24.png'},
    @{n=32;  enc='dib'; f='icon_small_32.png'},
    @{n=48;  enc='dib'; f='icon_full_48.png'},
    @{n=64;  enc='dib'; f='icon_full_64.png'},
    @{n=128; enc='dib'; f='icon_full_128.png'},
    @{n=256; enc='png'; f='icon_full_256.png'}
)
$fav = ,($full | Where-Object { $_.n -le 48 })

Build-Ico $full (Join-Path $icoDir 'rustgis.ico')
Build-Ico $fav[0] (Join-Path $icoDir 'favicon.ico')
Write-Output 'packed.'
