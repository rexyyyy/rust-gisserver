$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$icoDir = 'D:/Documents/qwen-agent/q94Hxx3Y3J/default2/rustgis-logo/ico'

foreach ($f in 'rustgis.ico','favicon.ico') {
    $p = Join-Path $icoDir $f
    $bytes = [IO.File]::ReadAllBytes($p)
    Write-Output ('=== {0}  ({1} bytes) ===' -f $f, $bytes.Length)

    $ms = New-Object IO.MemoryStream(,$bytes)
    $br = New-Object IO.BinaryReader($ms)
    if ($br.ReadUInt16() -ne 0 -or $br.ReadUInt16() -ne 1) { throw 'bad ICON header' }
    $count = $br.ReadUInt16()
    Write-Output ('  reserved=0 type=1 count=' + $count)

    $dir = @()
    for ($k=0; $k -lt $count; $k++) {
        $w = $br.ReadByte(); $h = $br.ReadByte()
        $br.ReadBytes(6) | Out-Null   # reserved(2) + planes(2) + bpp(2)
        $len = [int]$br.ReadUInt32(); $off = [int]$br.ReadUInt32()
        $dir += [pscustomobject]@{ px = $(if($w -eq 0){256}else{$w}); len = $len; off = $off }
    }

    $cursor = 6 + 16*$count
    foreach ($e in $dir) {
        $contig = if ($e.off -eq $cursor) { 'contiguous' } else { "GAP(exp $cursor)" }
        $inRange = if ($e.off + $e.len -le $bytes.Length) { 'in-range' } else { 'OUT-OF-RANGE' }
        $br.BaseStream.Position = $e.off
        $sig = $br.ReadBytes(4)
        $isPng = ($sig[0] -eq 0x89 -and $sig[1] -eq 0x50 -and $sig[2] -eq 0x4E -and $sig[3] -eq 0x47)
        $detail = if ($isPng) { 'PNG' } else { 'BMP' }
        Write-Output ('  {0}px len={1} off={2} [{3}] {4} {5}' -f $e.px, $e.len, $e.off, $detail, $contig, $inRange)
        $cursor = $e.off + $e.len
    }
    Write-Output ('  data end={0} file end={1} {2}' -f $cursor, $bytes.Length, $(if($cursor -eq $bytes.Length){'EXACT'}else{'TRAILING BYTES'}))

    # decode PNG frame(s) properly via Image class
    foreach ($e in $dir) {
        $br.BaseStream.Position = $e.off
        $payload = $br.ReadBytes($e.len)
        if ($payload[0] -eq 0x89) {
            $fms = New-Object IO.MemoryStream(,$payload)
            $img = [System.Drawing.Image]::FromStream($fms)
            Write-Output ('  PNG {0}px decodes to {1}x{2} {3}' -f $e.px, $img.Width, $img.Height, $img.PixelFormat)
            $img.Dispose(); $fms.Dispose()
        }
    }
    $br.Dispose(); $ms.Dispose()

    # GDI+ Icon load (what Explorer/taskbar uses for small sizes)
    $icon = New-Object System.Drawing.Icon($p)
    Write-Output ('  GDI+ Icon default frame: {0}x{1}' -f $icon.Width, $icon.Height)
    $icon.Dispose()
}
