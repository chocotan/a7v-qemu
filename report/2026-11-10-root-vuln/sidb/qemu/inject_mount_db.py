#!/usr/bin/env python3
"""Replace the 10 MiB DATABASE.BIN inside a test FAT image in place.

The existing image_mmca-rce.fat stores the DB contiguously; this script verifies
the old DB occurs exactly once and overwrites it with the new image.  It does not
modify FAT metadata because the file size is unchanged.
"""
import hashlib, sys
from pathlib import Path

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def main(base, old_db, new_db, out):
    img = bytearray(Path(base).read_bytes())
    old = Path(old_db).read_bytes()
    new = Path(new_db).read_bytes()
    if len(old) != len(new):
        raise SystemExit('old/new DB sizes differ')
    pos = img.find(old)
    if pos < 0 or img.find(old, pos + 1) >= 0:
        raise SystemExit('old DB not found exactly once')
    img[pos:pos + len(new)] = new
    Path(out).write_bytes(img)
    print('offset', hex(pos), 'old', sha(old_db), 'new', sha(new_db), 'out', sha(out))

if __name__ == '__main__':
    if len(sys.argv) != 5:
        raise SystemExit('usage: inject_mount_db.py BASE_FAT OLD_DB NEW_DB OUT_FAT')
    main(*sys.argv[1:])
