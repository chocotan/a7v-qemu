#!/usr/bin/env python3
"""A1b sweep: 真实 0x331234 parser（含 checkIref 0x32c6c8 / 0x32c5e4）读伪造 iref，
只有 extent 取值仍为 stub；观察文件字段 reference_count -> 写循环上界。"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import harness_a1 as H          # noqa: E402
import uc_common as C           # noqa: E402

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
LOGS = os.path.join(HERE, "logs")
os.makedirs(LOGS, exist_ok=True)

rows = []
for rc in (1, 9, 0x0A, 0x26, 0x27, 0x28, 0x100, 0xFFFF):
    r = H.run(LIB, 0, 1, C.STACK_BASE + 0x100000, 200_000_000, False,
              real_count=True, refcount=rc)
    tag = "a1b_rc0x%04x" % rc
    with open(os.path.join(LOGS, tag + ".json"), "w") as f:
        json.dump(r, f, indent=2, ensure_ascii=False)
    w = r["writes"]
    rows.append({
        "tag": tag, "refcount": rc,
        "count_seen_by_loop": r["effective_count_stored"],
        "max_end_off": w["max_end_off"], "distinct": w["bytes_written_distinct"],
        "canary_hit": r["canary_hit"], "canary_after": r["canary_bytes_after"],
        "w0": r["return_w0"], "err": r["emu_error"], "trap": r["stack_chk_fail_trap"],
    })
    print("%-16s refcount=0x%04x -> count=%-6d max_end=%-7s distinct=%-7s canary=%s"
          % (tag, rc, r["effective_count_stored"], w["max_end_off"],
             w["bytes_written_distinct"], r["canary_hit"]))
    sys.stdout.flush()

with open(os.path.join(LOGS, "a1b_summary.json"), "w") as f:
    json.dump(rows, f, indent=2, ensure_ascii=False)
