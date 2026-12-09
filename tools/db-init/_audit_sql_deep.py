"""Deep audit: list every column type in CREATE TABLE, and every long literal."""

import os
import re

SQL_DIR = r"D:\mycomputer\documents\gis-wt\thirdparty\rust-gisserver\installscript\sql"
FILES = ["01-init-database.sql", "system.sql", "map.sql",
         "system.en_US.sql", "map.en_US.sql"]

TYPE_RE = re.compile(r"^\s*([a-zA-Z_][a-zA-Z0-9_]*)\s+([a-zA-Z_][a-zA-Z0-9_]*(?:\s*\([^)]*\))?)", re.I)
LITERAL_RE = re.compile(r"'((?:[^']|'')*)'")
BINARY_TYPES = {"bytea", "blob", "binary", "varbinary", "bit", "geometry",
                "geography", "raster", "box2d", "box3d", "jsonb"}

for name in FILES:
    path = os.path.join(SQL_DIR, name)
    if not os.path.isfile(path):
        continue

    lines = open(path, encoding="utf-8-sig", errors="replace").read().splitlines()
    print(f"===== {name} ({len(lines)} lines) =====")

    all_types = {}
    binary_hits = []
    long_literals = []

    for lineno, line in enumerate(lines, 1):
        stripped = line.strip()
        if stripped.startswith("--"):
            continue

        m = TYPE_RE.match(stripped)
        if m and not stripped.upper().startswith(("INSERT", "UPDATE", "DELETE", "CREATE", "ALTER", "DROP", "SELECT", "GRANT")):
            col, typ = m.group(1), m.group(2)
            base_type = re.sub(r"\s*\(.*", "", typ).lower()
            all_types[base_type] = all_types.get(base_type, 0) + 1
            if base_type in BINARY_TYPES:
                binary_hits.append((lineno, col, typ, stripped[:160]))

        for lit in LITERAL_RE.finditer(line):
            value = lit.group(1)
            if len(value) >= 120:
                long_literals.append((lineno, lit.start() + 1, len(value), value[:60]))

    print("  column types:", dict(sorted(all_types.items())))
    print(f"  binary/spatial column declarations: {len(binary_hits)}")
    for lineno, col, typ, snippet in binary_hits:
        print(f"    {name}:{lineno} col={col} type={typ} | {snippet}")
    print(f"  string literals >= 120 chars: {len(long_literals)}")
    for lineno, col, length, preview in long_literals[:15]:
        print(f"    {name}:{lineno}:{col} len={length} starts={preview!r}")
    print()
