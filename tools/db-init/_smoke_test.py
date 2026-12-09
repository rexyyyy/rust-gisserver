import subprocess
import time

EXE = r"D:\mycomputer\documents\gis-wt\thirdparty\rust-gisserver\tools\db-init\build2\rgs-db-init.exe"

p = subprocess.Popen([EXE])
time.sleep(4)
alive = p.poll() is None
print("=== process alive after 4s:", alive, "===")
if alive:
    p.terminate()
    try:
        p.wait(timeout=5)
        print("=== terminated cleanly ===")
    except subprocess.TimeoutExpired:
        p.kill()
        print("=== force killed ===")
else:
    print("=== exit code:", p.returncode, "===")

# Verify the SQL splitter algorithm against real scripts (same state machine as C++).
import re

SQL_DIR = r"D:\mycomputer\documents\gis-wt\thirdparty\rust-gisserver\installscript\sql"


def split_statements(sql):
    out, buf = [], []
    in_single = in_double = in_line = in_block = False
    dollar_tag = ""
    i, n = 0, len(sql)
    while i < n:
        ch = sql[i]
        nxt = sql[i + 1] if i + 1 < n else ""
        if in_line:
            buf.append(ch)
            if ch == "\n":
                in_line = False
            i += 1
            continue
        if in_block:
            buf.append(ch)
            if ch == "*" and nxt == "/":
                buf.append(nxt)
                in_block = False
                i += 1
            i += 1
            continue
        if dollar_tag:
            buf.append(ch)
            if ch == "$" and sql[i:i + len(dollar_tag)] == dollar_tag:
                if len(dollar_tag) > 1:
                    buf.append(sql[i + 1:i + len(dollar_tag)])
                i += len(dollar_tag)
                dollar_tag = ""
            else:
                i += 1
            continue
        if in_single:
            buf.append(ch)
            if ch == "'" and nxt == "'":
                buf.append(nxt)
                i += 2
                continue
            if ch == "'":
                in_single = False
            i += 1
            continue
        if in_double:
            buf.append(ch)
            if ch == '"' and nxt == '"':
                buf.append(nxt)
                i += 2
                continue
            if ch == '"':
                in_double = False
            i += 1
            continue
        if ch == "-" and nxt == "-":
            buf.extend([ch, nxt])
            in_line = True
            i += 2
            continue
        if ch == "/" and nxt == "*":
            buf.extend([ch, nxt])
            in_block = True
            i += 2
            continue
        if ch == "'":
            in_single = True
            buf.append(ch)
            i += 1
            continue
        if ch == '"':
            in_double = True
            buf.append(ch)
            i += 1
            continue
        if ch == "$":
            j = i + 1
            while j < n and (sql[j].isalnum() or sql[j] == "_"):
                j += 1
            if j < n and sql[j] == "$":
                dollar_tag = sql[i:j + 1]
                buf.append(dollar_tag)
                i += len(dollar_tag)
                continue
        if ch == ";":
            buf.append(ch)
            out.append("".join(buf).strip())
            buf = []
            i += 1
            continue
        buf.append(ch)
        i += 1
    if "".join(buf).strip():
        out.append("".join(buf).strip())
    return [s for s in out if s]


for name in ("system.sql", "map.sql", "system.en_US.sql", "map.en_US.sql"):
    path = SQL_DIR + "\\" + name
    text = open(path, encoding="utf-8-sig", errors="replace").read()
    parts = split_statements(text)
    do_parts = [s for s in parts if re.match(r"(?i)^DO\s", s)]
    broken = [s for s in parts if s.count("$$") % 2 == 1]
    print(f"{name}: statements={len(parts)}, DO_blocks={len(do_parts)}, "
          f"unbalanced_$$= {len(broken)}")
