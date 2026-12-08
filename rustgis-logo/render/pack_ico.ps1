$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$png  = Join-Path $root 'png'

# entries: size -> png file (small variant for <=32, full for >=48)
$entries = @(
    @{n=16;  f='icon_small_16.png'},
    @{n=24;  f='icon_small_24.png'},
    @{n=32;  f='icon_small_32.png'},
    @{n=48;  f='icon_full_48.png'},
    @{n=64;  f='icon_full_64.png'},
    @{n=128; f='icon_full_128.png'},
    @{n=256; f='icon_full_256.png'}
)

function Build-Ico([object[]]$list,[string]$out) {
    $datas = $list | ForEach-Object { [IO.File]::ReadAllBytes((Join-Path $png $_.f)) }
    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    $bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$list.Count)
    $offset = 6 + 16 * $list.Count
    for ($i=0; $i -lt $list.Count; $i++) {
        $n = $list[$i].n
        $bw.Write([byte]($(if ($n -ge 256) {0} else {$n})))
        $bw.Write([byte]($(if ($n -ge 256) {0} else {$n})))
        $bw.Write([byte]0); $bw.Write([byte]0)
        $bw.Write([uint16]1); $bw.Write([uint16]32)
        $bw.Write([uint32]$datas[$i].Length)
        $bw.Write([uint32]$offset)
        $offset += $datas[$i].Length
    }
    foreach ($d in $datas) { $bw.Write($d) }
    $bw.Flush()
    [IO.File]::WriteAllBytes($out, $ms.ToArray())
    $bw.Dispose(); $ms.Dispose()
    "{0}  {1} bytes" -f (Split-Path $out -Leaf), (Get-Item $out).Length
}

$icoDir = Join-Path $root 'ico'
if (-not (Test-Path $icoDir)) { New-Item -ItemType Directory -Path $icoDir | Out-Null }

Build-Ico $entries (Join-Path $icoDir 'rustgis.ico')
Build-Ico ($entries | Where-Object { $_.n -le 48 }) (Join-Path $icoDir 'favicon.ico')
