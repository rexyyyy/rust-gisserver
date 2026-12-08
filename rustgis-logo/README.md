# gisserver / r-mapserver 图标资源

## 两套版本，别混用

| 目录 | 背景 | 用途 |
| --- | --- | --- |
| `transparent/` | **纯透明**，只有三联折叠地图 mark | 默认使用：Web 侧边栏、favicon、Windows 图标；浅色/深色主题通用 |
| `png/`、`ico/`、`svg/icon.svg`、`svg/icon-16.svg` | 深色圆角底板（#232833 → #12151C） | 存档备用：需要方块底衬的深色场景 |

所谓「黑色背景」并不是 PNG 的透明通道坏了 —— 原文件四角本来就是
`alpha=0`；问题是那块深色圆角底板覆盖了约 **85%** 的面积，放到浅色
UI 上看起来就是一个黑方块。`transparent/` 版把底板整个去掉，实测
不透明像素只占 **30~35%**，四角与图形间隙全透明。

## 重新生成（推荐）

```
C:/Users/Administrator/.workbuddy/binaries/python/versions/3.13.12/python.exe render/build_transparent.py
```

依赖 Pillow + numpy，不依赖 GDI+ / cairosvg / ImageMagick。脚本只写
`transparent/`，不会改动带底板的原版文件。几何与配色与 `svg/icon.svg`、
`render/render.ps1` 一致；1024px 母版超采样 + 预乘 alpha 的 LANCZOS
缩放，避免透明边缘被 RGB=0 污染出黑边。

`render/*.ps1` 为早期 GDI+ 生成脚本（生成的是**带底板**版本），其中
写死的旧机器路径已改为相对 `$PSScriptRoot` 推导。

## 目录

```
transparent/
  png/icon_{16,24,32,48,64,128,256,512}.png   透明方形图标
  png/logo-horizontal-on-{light,dark}.png     横排字标（原本就是透明）
  ico/favicon.ico      16/24/32/48，全 32bpp DIB 帧
  ico/gisserver.ico    16/24/32/48/64/128/256
  svg/icon.svg         透明 mark（Web 侧边栏用）
  svg/icon-16.svg      16px 简化几何
  svg/logo-horizontal-on-{light,dark}.svg
  preview.html         棋盘格 / 浅底 / 深底三栏对比
```

命名口径：`on-light` = 放在浅色背景上（深色字），
`on-dark` = 放在深色背景上（浅色字）。原 `logo_horizontal_text-*.png`
的 light/dark 命名指的是文字颜色，容易误用，此处按用途改名。

## 已应用位置（r-manager）

| 文件 | 来源 |
| --- | --- |
| `ui/src/assets/logo/map_logo.svg` | `transparent/svg/icon.svg`（侧边栏 32px） |
| `ui/src/assets/logo/logo.png` | `transparent/png/icon_256.png` |
| `ui/public/favicon.ico` | `transparent/ico/favicon.ico` |
| `ui/public/gisserver.ico` | `transparent/ico/gisserver.ico`（全尺寸，供安装器/快捷方式） |
| `ui/dist/favicon.ico`、`ui/dist/gisserver.ico` | 构建产物同步 |
| `ui/dist/assets/index-DUJ7DWD9.js` | 内联的 logo data URI 替换为透明 SVG（base64） |
| `ui/src/assets/logo/logo-horizontal-on-*.{png,svg}` | 横排字标，备登录页使用 |

> 注意：Vite 会把 <4KB 的 SVG 内联进 JS，所以只换 `dist/favicon.ico` 不够。
> 本机 `vite build --mode production`（managed node 22 + Vite 7.3.2）在
> `✓ 2471 modules transformed` 后卡了 14 分钟未产出 chunk，已终止并从备份恢复 dist，
> 改用**精准替换内联 data URI** 的方式让现有产物生效；`node --check` rc=0。
> 该 JS 文件名 hash 仍是旧的，正式发布前跑一次 `npm run build:prod` 即可。

原文件已备份到 `backup/r-manager-original/`，原 dist 整目录备份到
`backup/r-manager-original-dist/`。
