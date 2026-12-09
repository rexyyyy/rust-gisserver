"""Audit SQL seed files for binary / geometry / layer data.

Checks three things:
  1. Column declarations whose type is a binary / spatial type.
  2. INSERT target columns that mention binary / spatial / raster names.
  3. Literal payloads that look like binary (hex dumps, long base64, WKB/WKT).

Reports exact file:line:column for every hit.
"""

import os
import re

SQL_DIR = r"D:\mycomputer\documents\gis-wt\thirdparty\rust-gisserver\installscript\sql"
FILES = [
    "01-init-database.sql",
    "system.sql",
    "map.sql",
    "system.en_US.sql",
    "map.en_US.sql",
]

BINARY_TYPES = re.compile(
    r"\b(bytea|blob|binary|varbinary|bit\s*varying|bit\s*\(\d+\))\b", re.I)
SPATIAL_TYPES = re.compile(
    r"\b(geometry|geography|geom|raster|box2d|box3d|sbox|tgeometry)\b", re.I)
SUSPICIOUS_COLUMN = re.compile(
    r"\b(geom|geometry|geography|shape|wkb|wkt|raster|blob|binary|data_bytes|"
    r"tile|mbtiles|image|photo|avatar|file_data|payload)\b", re.I)
BINARY_FUNC = re.compile(
    r"\b(decode|encode|convert_from|convert_to|lo_import|lo_from_bytea|"
    r"st_geomfromwkb|st_geomfromtext|st_geomfromgeojson|st_asewkb|st_astext)\s*\(",
    re.I)
HEX_LITERAL = re.compile(r"(?i)\\x[0-9a-f]{16,}")
BASE64_LITERAL = re.compile(r"(?i)'[A-Za-z0-9+/]{120,}={0,2}'")


def line_iter(path):
    with open(path, encoding="utf-8-sig", errors="replace") as fh:
        for lineno, line in enumerate(fh, 1):
            yield lineno, line.rstrip("\n\r")


for name in FILES:
    path = os.path.join(SQL_DIR, name)
    if not os.path.isfile(path):
        print(f"===== {name}: MISSING =====")
        continue

    hits = []
    for lineno, line in line_iter(path):
        stripped = line.strip()
        if stripped.startswith("--"):
            continue

        for col in BINARY_TYPES.finditer(line):
            hits.append((lineno, col.start() + 1, "BINARY_TYPE", stripped[:200]))
        for col in SPATIAL_TYPES.finditer(line):
            hits.append((lineno, col.start() + 1, "SPATIAL_TYPE", stripped[:200]))
        for col in BINARY_FUNC.finditer(line):
            hits.append((lineno, col.start() + 1, "BINARY_FUNC", stripped[:200]))
        for col in HEX_LITERAL.finditer(line):
            hits.append((lineno, col.start() + 1, "HEX_LITERAL", stripped[:200]))
        for col in BASE64_LITERAL.finditer(line):
            hits.append((lineno, col.start() + 1, "BASE64_LITERAL", stripped[:200]))

        insert = re.match(r"\s*insert\s+into\s+([^\s(]+)\s*\(([^)]*)\)", line, re.I)
        if insert:
            for col in SUSPICIOUS_COLUMN.finditer(insert.group(2)):
                hits.append((lineno, insert.start(2) + col.start() + 1,
                             "INSERT_COLUMN", stripped[:200]))

    print(f"===== {name}: {len(hits)} hits =====")
    for lineno, column, kind, snippet in hits:
        print(f"  {name}:{lineno}:{column} [{kind}] {snippet}")
    print()
