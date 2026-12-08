# -*- coding: utf-8 -*-
"""把 transparent/ 下的透明图标应用到 r-manager。

覆盖前会把原文件按相对路径备份到 backup/r-manager-original/。
只改静态资源，不动任何 .vue / .ts / 配置代码。

用法：
    python render/apply_to_manager.py
"""
from __future__ import annotations

import os
import shutil

HERE = os.path.dirname(os.path.abspath(__file__))
LOGO_ROOT = os.path.dirname(HERE)                       # rustgis-logo
THIRDPARTY = os.path.dirname(LOGO_ROOT)
MANAGER = os.path.join(THIRDPARTY, "r-manager")
SRC = os.path.join(LOGO_ROOT, "transparent")
BACKUP = os.path.join(LOGO_ROOT, "backup", "r-manager-original")

# (源文件, 目标相对 r-manager 的路径)
REPLACE = [
    ("svg/icon.svg",                   "ui/src/assets/logo/map_logo.svg"),
    ("png/icon_256.png",               "ui/src/assets/logo/logo.png"),
    ("ico/favicon.ico",                "ui/public/favicon.ico"),
    ("ico/favicon.ico",                "ui/dist/favicon.ico"),
]

# 附带资源：横排字标，供登录页 / 关于页以后使用（当前不改动页面代码）
ADD = [
    ("png/logo-horizontal-on-light.png", "ui/src/assets/logo/logo-horizontal-on-light.png"),
    ("png/logo-horizontal-on-dark.png",  "ui/src/assets/logo/logo-horizontal-on-dark.png"),
    ("svg/logo-horizontal-on-light.svg", "ui/src/assets/logo/logo-horizontal-on-light.svg"),
    ("svg/logo-horizontal-on-dark.svg",  "ui/src/assets/logo/logo-horizontal-on-dark.svg"),
    ("ico/gisserver.ico",                "ui/public/gisserver.ico"),
]

def main() -> None:
    if not os.path.isdir(MANAGER):
        raise SystemExit(f"r-manager 不存在：{MANAGER}")

    for src_rel, dst_rel in REPLACE:
        src = os.path.join(SRC, src_rel)
        dst = os.path.join(MANAGER, dst_rel)
        if not os.path.isfile(src):
            raise SystemExit(f"缺少源文件：{src}")
        if not os.path.isfile(dst):
            print(f"  跳过（目标不存在）  {dst_rel}")
            continue
        bak = os.path.join(BACKUP, dst_rel)
        os.makedirs(os.path.dirname(bak), exist_ok=True)
        if not os.path.isfile(bak):
            shutil.copy2(dst, bak)
        old = os.path.getsize(dst)
        shutil.copyfile(src, dst)
        print(f"  替换  {dst_rel:<48} {old:>7} B -> {os.path.getsize(dst):>7} B"
              f"   [备份 {os.path.relpath(bak, LOGO_ROOT)}]")

    for src_rel, dst_rel in ADD:
        src = os.path.join(SRC, src_rel)
        dst = os.path.join(MANAGER, dst_rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)
        print(f"  新增  {dst_rel:<48} {os.path.getsize(dst):>7} B")

    print("\nOK -> 备份目录:", BACKUP)


if __name__ == "__main__":
    main()
