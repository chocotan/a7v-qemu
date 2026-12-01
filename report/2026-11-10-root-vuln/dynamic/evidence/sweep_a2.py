#!/usr/bin/env python3
"""A2 sweep: 0x32a158 输出循环（写 0x33a02c 的 a2=sp+0xb8，0x27c，canary a2+0x280）。
外层 4 条记录 x21 += 0x98，这里按 --record 分别跑，避免一次跑满 4 条时互相覆盖干扰计数。"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import harness_a2 as H          # noqa: E402
import uc_common as C           # noqa: E402

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
LOGS = os.path.join(HERE, "logs")
os.makedirs(LOGS, exist_ok=True)

COUNTS = [1, 10, 11, 12, 14, 15, 16, 26, 27, 39, 40, 52, 53, 0x100, 0xFFFF]
rows = []
for rec in (0, 1, 2, 3):
    for n in COUNTS:
        r = H.run(LIB, n, C.STACK_BASE + 0x100000, 200_000_000, rec)
        tag = "a2_rec%d_c%d" % (rec, n)
        with open(os.path.join(LOGS, tag + ".json"), "w") as f:
            json.dump(r, f, indent=2, ensure_ascii=False)
        w = r["writes"]
        rows.append({"tag": tag, "record": rec, "count": n,
                     "record_base": 0x98 * rec,
                     "max_end_off": w["max_end_off"],
                     "distinct": w["bytes_written_distinct"],
                     "canary_hit": r["canary_hit"],
                     "canary_after": r["canary_bytes_after"]})
        print("%-14s count=%-6d max_end=%-7s distinct=%-7s canary=%s"
              % (tag, n, w["max_end_off"], w["bytes_written_distinct"], r["canary_hit"]))
        sys.stdout.flush()

with open(os.path.join(LOGS, "a2_summary.json"), "w") as f:
    json.dump(rows, f, indent=2, ensure_ascii=False)

print("\n第一条命中 canary 的 count（按记录）：")
for rec in (0, 1, 2, 3):
    hits = [r["count"] for r in rows if r["record"] == rec and r["canary_hit"]]
    print("  record %d (base a2+0x%02x): %s" % (rec, 0x98 * rec, min(hits) if hits else "无"))
