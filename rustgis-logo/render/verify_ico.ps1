$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$icoDir = Join-Path $root 'ico'
$checkDir = Join-Path $icoDir '_check'
if (-not (Test-Path $checkDir)) { New-Item -ItemType Directory -Path $checkDir | Out-Null }

$sizes = 16,24,32,48,64,128,256

foreach ($f in 'rustgis.ico','favicon.ico') {
    $p = Join-Path $icoDir $f
    $avail = if ($f -eq 'rustgis.ico') { $sizes } else { 16,24,32,48 }
    Write-Output ('--- {0} ({1} bytes) ---' -f $f, (Get-Item $p).Length)
    foreach ($s in $avail) {
        $icon = New-Object System.Drawing.Icon($p, $s, $s)
        $b = $icon.ToBitmap()
        $tag = if ($b.Width -eq $s) { 'OK' } else { ('MISMATCH -> ' + $b.Width) }
        $b.Save((Join-Path $checkDir ('{0}_{1}px.png' -f ($f -replace '\.ico$',''), $s)), [System.Drawing.Imaging.ImageFormat]::Png)
        Write-Output ('  request {0}px: decoded {1}px  [{2}]  alpha={3}' -f $s, $b.Width, $tag, $b.PixelFormat)
        $icon.Dispose(); $b.Dispose()
    }
}
Write-Output 'verify done.'
