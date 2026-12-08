# -*- coding: utf-8 -*-
"""生成纯透明背景的 gisserver / r-mapserver 图标资源。

背景说明
--------
原 png/ 与 ico/ 中的版本带一块深色圆角底板（渐变 #232833 -> #12151C，
小尺寸为 #141821）。四角虽然已经是 alpha=0，但底板覆盖了约 85% 的面积，
放到浅色侧边栏 / 登录页上就是一个黑色方块。
本脚本只绘制「三联折叠地图」mark（两片绿色 + 中间 Rust 橙），
背景完全透明，供 Web 侧边栏、favicon、Windows 图标使用。

几何与配色与 svg/icon.svg、svg/icon-16.svg、render/render.ps1 保持一致。

用法
----
    C:/Users/Administrator/.workbuddy/binaries/python/versions/3.13.12/python.exe \
        render/build_transparent.py

输出
----
    transparent/png/icon_{16,24,32,48,64,128,256,512}.png
    transparent/ico/favicon.ico      (16/24/32/48, 全 DIB 32bpp)
    transparent/ico/gisserver.ico    (16/24/32/48/64/128/256)
    transparent/svg/*.svg            (透明 mark + 原版横排字标，语义化命名)
    transparent/preview.html         (棋盘格 / 浅底 / 深底三栏预览)

依赖：Pillow、numpy。不依赖 GDI+ / cairosvg / ImageMagick。
"""
from __future__ import annotations

import os
import shutil
import struct

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "transparent")
SS = 16                      # 母版超采样：64 * 16 = 1024 px
MASTER = 64 * SS

FULL = [
    dict(pts=[(8, 24.5), (23, 9.5), (23, 39.5), (8, 54.5)],
         grad=[(0.0, "#66BB6A"), (1.0, "#2E7D32")], axis=(0, 0, 0.6, 1)),
    dict(pts=[(41, 24.5), (56, 9.5), (56, 39.5), (41, 54.5)],
         grad=[(0.0, "#66BB6A"), (1.0, "#2E7D32")], axis=(0, 0, 0.6, 1)),
    dict(pts=[(39.5, 54.5), (24.5, 39.5), (24.5, 9.5), (39.5, 24.5)],
         grad=[(0.0, "#F8A15C"), (0.55, "#D9642A"), (1.0, "#A8320C")],
         axis=(0.1, 0, 0.9, 1)),
]

SMALL = [
    dict(pts=[(9, 24), (23, 10), (23, 40), (9, 54)],
         grad=[(0.0, "#66BB6A"), (1.0, "#2E7D32")], axis=(0, 0, 0.6, 1)),
    dict(pts=[(41, 24), (55, 10), (55, 40), (41, 54)],
         grad=[(0.0, "#66BB6A"), (1.0, "#2E7D32")], axis=(0, 0, 0.6, 1)),
    dict(pts=[(39, 55), (24, 40), (24, 10), (39, 25)],
         grad=[(0.0, "#F8A15C"), (1.0, "#C24E1A")], axis=(0.1, 0, 0.9, 1)),
]

ICON_SVG = """<?xml version="1.0" encoding="UTF-8"?>
<!-- gisserver / r-mapserver 透明背景图标：只保留三联折叠地图 mark，无深色底板 -->
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <defs>
    <linearGradient id="rustM" x1="0.1" y1="0" x2="0.9" y2="1">
      <stop offset="0" stop-color="#F8A15C"/>
      <stop offset="0.55" stop-color="#D9642A"/>
      <stop offset="1" stop-color="#A8320C"/>
    </linearGradient>
    <linearGradient id="steelM" x1="0" y1="0" x2="0.6" y2="1">
      <stop offset="0" stop-color="#66BB6A"/>
      <stop offset="1" stop-color="#2E7D32"/>
    </linearGradient>
  </defs>
  <polygon points="8,24.5 23,9.5 23,39.5 8,54.5" fill="url(#steelM)"/>
  <polygon points="41,24.5 56,9.5 56,39.5 41,54.5" fill="url(#steelM)"/>
  <polygon points="39.5,54.5 24.5,39.5 24.5,9.5 39.5,24.5" fill="url(#rustM)"/>
</svg>
"""

ICON16_SVG = """<?xml version="1.0" encoding="UTF-8"?>
<!-- 16px 简化版（透明背景）：几何稍作加粗，缩小后不糊 -->
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <defs>
    <linearGradient id="rustS" x1="0.1" y1="0" x2="0.9" y2="1">
      <stop offset="0" stop-color="#F8A15C"/>
      <stop offset="1" stop-color="#C24E1A"/>
    </linearGradient>
    <linearGradient id="steelS" x1="0" y1="0" x2="0.6" y2="1">
      <stop offset="0" stop-color="#66BB6A"/>
      <stop offset="1" stop-color="#2E7D32"/>
    </linearGradient>
  </defs>
  <polygon points="9,24 23,10 23,40 9,54" fill="url(#steelS)"/>
  <polygon points="41,24 55,10 55,40 41,54" fill="url(#steelS)"/>
  <polygon points="39,55 24,40 24,10 39,25" fill="url(#rustS)"/>
</svg>
"""

PREVIEW_HTML = """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><title>gisserver 透明图标预览</title>
<style>
 body{margin:0;padding:28px 32px;background:#0e1116;color:#e8ecf3;
      font-family:"Segoe UI",system-ui,sans-serif}
 h1{font-size:18px;margin:0 0 6px;font-weight:600}
 p.sub{color:#8b94a3;font-size:13px;margin:0 0 26px}
 h2{font-size:14px;margin:26px 0 12px;font-weight:600;color:#c8d1de}
 .row{display:flex;gap:20px;flex-wrap:wrap;align-items:flex-end}
 .cell{display:flex;flex-direction:column;align-items:center;gap:8px}
 .cell span{font-size:11px;color:#8b94a3}
 .box{width:132px;height:132px;border-radius:10px;display:flex;
      align-items:center;justify-content:center}
 .checker{background-color:#fff;
   background-image:linear-gradient(45deg,#d7dce3 25%,transparent 25%),
     linear-gradient(-45deg,#d7dce3 25%,transparent 25%),
     linear-gradient(45deg,transparent 75%,#d7dce3 75%),
     linear-gradient(-45deg,transparent 75%,#d7dce3 75%);
   background-size:16px 16px;background-position:0 0,0 8px,8px -8px,-8px 0}
 .light{background:#f4f6f9}
 .dark{background:#161b23;border:1px solid #262d38}
 .plate{background:#12151C}
 .wordmark{width:auto;height:auto;padding:14px 22px}
 .wordmark img{width:420px;display:block}
 .note{font-size:12px;color:#8b94a3;line-height:1.8;margin-top:28px;
       border-top:1px solid #262d38;padding-top:14px}
 code{color:#9CC45C}
</style></head><body>
<h1>gisserver / r-mapserver — 透明背景图标</h1>
<p class="sub">只保留三联折叠地图 mark，去掉深色圆角底板；同一份文件在浅底 / 深底 / 棋盘格上都不出现黑方块。</p>

<h2>棋盘格（验证 alpha 透明）</h2>
<div class="row" id="rowCheck"></div>
<h2>浅色底（侧边栏 / 登录页）</h2>
<div class="row" id="rowLight"></div>
<h2>深色底（暗色主题 / 桌面图标）</h2>
<div class="row" id="rowDark"></div>
<h2>横排字标（原本就是透明背景）</h2>
<div class="row">
  <div class="cell"><div class="box wordmark light"><img src="png/logo-horizontal-on-light.png"></div><span>浅底 → 深色字</span></div>
  <div class="cell"><div class="box wordmark dark"><img src="png/logo-horizontal-on-dark.png"></div><span>深底 → 浅色字</span></div>
</div>
<div class="note">
透明版：<code>transparent/png/</code>、<code>transparent/ico/</code>、<code>transparent/svg/</code><br>
带底板原版（存档）：<code>png/</code>、<code>ico/</code>、<code>svg/icon.svg</code><br>
复现命令：<code>python render/build_transparent.py</code>
</div>
<script>
const sizes=[16,24,32,48,64,128,256,512];
const rows=[['rowCheck','checker'],['rowLight','light'],['rowDark','dark']];
for(const [id,cls] of rows){
  const el=document.getElementById(id);
  for(const s of sizes){
    const show=Math.min(s,110);
    const c=document.createElement('div');c.className='cell';
    c.innerHTML='<div class="box '+cls+'"><img src="png/icon_'+s+'.png" '+
      'style="width:'+show+'px;height:'+show+'px"></div><span>'+s+' px</span>';
    el.appendChild(c);
  }
}
</script></body></html>
"""


def _rgb(h: str) -> np.ndarray:
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32)


def _layer(spec: dict) -> Image.Image:
    """在超采样母版上绘制一个带线性渐变的多边形（其余区域 alpha=0）。"""
    pts = np.asarray(spec["pts"], dtype=np.float32) * SS
    lo = pts.min(axis=0)
    hi = pts.max(axis=0)
    bw, bh = hi - lo
    ax1, ay1, ax2, ay2 = spec["axis"]
    p0 = np.array([lo[0] + ax1 * bw, lo[1] + ay1 * bh], dtype=np.float32)
    p1 = np.array([lo[0] + ax2 * bw, lo[1] + ay2 * bh], dtype=np.float32)
    d = p1 - p0
    denom = float(d @ d)

    yy, xx = np.mgrid[0:MASTER, 0:MASTER].astype(np.float32)
    t = np.clip(((xx - p0[0]) * d[0] + (yy - p0[1]) * d[1]) / denom, 0.0, 1.0)

    stops = [(pos, _rgb(col)) for pos, col in spec["grad"]]
    color = np.zeros((MASTER, MASTER, 3), dtype=np.float32)
    for (pa, ca), (pb, cb) in zip(stops[:-1], stops[1:]):
        m = (t >= pa) & (t <= pb)
        u = np.clip((t - pa) / (pb - pa), 0.0, 1.0)[..., None]
        color[m] = (ca + (cb - ca) * u)[m]
    color[:] = np.clip(color, 0, 255)

    mask = Image.new("L", (MASTER, MASTER), 0)
    ImageDraw.Draw(mask).polygon([tuple(p) for p in pts], fill=255)
    alpha = np.asarray(mask, dtype=np.uint8)
    rgba = np.dstack([color.astype(np.uint8), alpha])
    return Image.fromarray(rgba, "RGBA")


def _master(specs: list[dict]) -> Image.Image:
    base = Image.new("RGBA", (MASTER, MASTER), (0, 0, 0, 0))
    for spec in specs:
        base = Image.alpha_composite(base, _layer(spec))
    return base


def _resize_premultiplied(master: Image.Image, size: int) -> Image.Image:
    """RGBa 通道预乘后再 LANCZOS，避免透明区 RGB=0 污染出黑边。"""
    return (master.convert("RGBa")
            .resize((size, size), Image.LANCZOS)
            .convert("RGBA"))


def _dib(png_path: str) -> bytes:
    """把 RGBA PNG 编成 ICO 用的 32bpp BGRA DIB（自下而上）+ 全 0 AND mask。"""
    arr = np.asarray(Image.open(png_path).convert("RGBA"))
    h, w = arr.shape[:2]
    bgra = np.dstack([arr[..., 2], arr[..., 1], arr[..., 0], arr[..., 3]])[::-1, :, :]
    hdr = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0,
                      w * 4 * h, 2835, 2835, 0, 0)
    mask_stride = ((w + 31) // 32) * 4
    # AND mask 全 0：32bpp 帧的透明完全由 alpha 通道决定
    return hdr + bgra.tobytes() + bytes(mask_stride * h)


def _ico(entries: list[tuple[int, str, bool]], out_path: str) -> None:
    payload = b""
    meta = []
    for size, path, as_png in entries:
        data = open(path, "rb").read() if as_png else _dib(path)
        meta.append((size, len(data), len(payload)))
        payload += data
    head = struct.pack("<HHH", 0, 1, len(meta))
    base_off = 6 + 16 * len(meta)
    for size, length, rel in meta:
        dim = 0 if size >= 256 else size
        head += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32,
                            length, base_off + rel)
    with open(out_path, "wb") as f:
        f.write(head + payload)


def main() -> None:
    dirs = [os.path.join(OUT, d) for d in ("png", "ico", "svg")]
    for d in dirs:
        os.makedirs(d, exist_ok=True)

    masters = {"full": _master(FULL), "small": _master(SMALL)}
    paths = {}
    for size in (16, 24, 32, 48, 64, 128, 256, 512):
        im = _resize_premultiplied(masters["small" if size <= 32 else "full"], size)
        p = os.path.join(OUT, "png", f"icon_{size}.png")
        im.save(p, "PNG", optimize=True)
        paths[size] = p

    _ico([(s, paths[s], False) for s in (16, 24, 32, 48)],
         os.path.join(OUT, "ico", "favicon.ico"))
    _ico([(s, paths[s], s >= 256) for s in (16, 24, 32, 48, 64, 128, 256)],
         os.path.join(OUT, "ico", "gisserver.ico"))

    with open(os.path.join(OUT, "svg", "icon.svg"), "w", encoding="utf-8") as f:
        f.write(ICON_SVG)
    with open(os.path.join(OUT, "svg", "icon-16.svg"), "w", encoding="utf-8") as f:
        f.write(ICON16_SVG)

    # 原横排字标本来就透明，按「用途」语义化改名后一并归档
    copies = {
        "logo-horizontal.svg": "logo-horizontal-on-dark.svg",
        "logo-horizontal-dark.svg": "logo-horizontal-on-light.svg",
    }
    for src, dst in copies.items():
        shutil.copyfile(os.path.join(ROOT, "svg", src), os.path.join(OUT, "svg", dst))
    wordmarks = {
        "logo_horizontal_text-light.png": "logo-horizontal-on-dark.png",
        "logo_horizontal_text-dark.png": "logo-horizontal-on-light.png",
    }
    for src, dst in wordmarks.items():
        shutil.copyfile(os.path.join(ROOT, "png", src), os.path.join(OUT, "png", dst))

    with open(os.path.join(OUT, "preview.html"), "w", encoding="utf-8") as f:
        f.write(PREVIEW_HTML)

    for size, p in paths.items():
        im = Image.open(p).convert("RGBA")
        a = im.getchannel("A").histogram()
        n = im.width * im.height
        print(f"  icon_{size:<3}.png  {im.width:>3}x{im.height:<3}  "
              f"alpha0={a[0] / n * 100:5.1f}%  alpha255={a[255] / n * 100:5.1f}%  "
              f"corner={im.getpixel((0, 0))}")
    for name in ("favicon.ico", "gisserver.ico"):
        p = os.path.join(OUT, "ico", name)
        print(f"  {name:<20} {os.path.getsize(p):>7} B")
    print("OK ->", OUT)


if __name__ == "__main__":
    main()
