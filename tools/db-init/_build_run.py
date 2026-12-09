import os
import shutil
import subprocess
import sys

WORKDIR = r"D:\mycomputer\documents\gis-wt\thirdparty\rust-gisserver\tools\db-init"
BUILD = os.path.join(WORKDIR, "build3")
QT = r"D:\Qt6.8\6.8.3\msvc2022_64"
MSVC = r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207"
SDK = r"C:\Program Files (x86)\Windows Kits\10"
SDKVER = "10.0.26100.0"
MSVC_BIN = MSVC + r"\bin\HostX64\x64"
SDK_BIN = SDK + rf"\bin\{SDKVER}\x64"

env = os.environ.copy()
env["PATH"] = SDK_BIN + ";" + MSVC_BIN + ";" + env["PATH"]
env["INCLUDE"] = ";".join([
    MSVC + r"\include",
    SDK + rf"\Include\{SDKVER}\um",
    SDK + rf"\Include\{SDKVER}\shared",
    SDK + rf"\Include\{SDKVER}\ucrt",
])
env["LIB"] = ";".join([
    MSVC + r"\lib\x64",
    SDK + rf"\Lib\{SDKVER}\um\x64",
    SDK + rf"\Lib\{SDKVER}\ucrt\x64",
])

steps = [
    ["cmake", "-S", WORKDIR, "-B", BUILD, "-G", "NMake Makefiles",
     "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_PREFIX_PATH=" + QT,
     "-DCMAKE_MT=" + SDK_BIN + r"\mt.exe"],
    ["cmake", "--build", BUILD],
    [QT + r"\bin\windeployqt.exe", os.path.join(BUILD, "rgs-db-init.exe")],
]

for step in steps:
    print("=== RUN:", " ".join(step), flush=True)
    p = subprocess.run(step, env=env, cwd=WORKDIR,
                       capture_output=True, text=True, encoding="utf-8",
                       errors="replace")
    print(p.stdout[-10000:], flush=True)
    if p.stderr:
        print("STDERR:", p.stderr[-5000:], flush=True)
    if p.returncode != 0:
        print("=== FAILED:", p.returncode, flush=True)
        sys.exit(p.returncode)

# windeployqt does not copy SQL drivers; qsqlpsql.dll is required for QPSQL.
sqldrivers = os.path.join(BUILD, "sqldrivers")
os.makedirs(sqldrivers, exist_ok=True)
src = os.path.join(QT, "plugins", "sqldrivers", "qsqlpsql.dll")
dst = os.path.join(sqldrivers, "qsqlpsql.dll")
shutil.copy2(src, dst)
print("=== copied", src, "->", dst, flush=True)

print("=== BUILD OK ===", flush=True)
