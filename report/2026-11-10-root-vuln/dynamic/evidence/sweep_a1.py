#!/usr/bin/env python3
"""A1 sweep driver: 同一 harness 跑不同 count / slot 组合，落 JSON + 汇总表。"""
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

CASES = [(c, 1) for c in (1, 9, 10, 12, 38, 39, 40, 0x100, 0xffff)] + [(10, 4), (39, 4)]

rows = []
for count, slots in CASES:
    r = H.run(LIB, count, slots, C.STACK_BASE + 0x100000, 200_000_000, False)
    tag = "a1_c%d_slots%d" % (count, slots)
    with open(os.path.join(LOGS, tag + ".json"), "w") as f:
        json.dump(r, f, indent=2, ensure_ascii=False)
    w = r["writes"]
    rows.append({
        "tag": tag,
        "count": count,
        "slots": slots,
        "w0": r["return_w0"],
        "max_end_off": w["max_end_off"],
        "max_end_off_nomemset": r["writes_excluding_memset"]["max_end_off"],
        "distinct_nomemset": r["writes_excluding_memset"]["bytes_written_distinct"],
        "loop_max_end": r["writes_loop_only"]["max_end_off"],
        "loop_distinct": r["writes_loop_only"]["bytes_written_distinct"],
        "loop_events": r["writes_loop_only"]["events"],
        "distinct_bytes": w["bytes_written_distinct"],
        "events": w["events"],
        "canary_hit": r["canary_hit"],
        "canary_after": r["canary_bytes_after"],
        "post_canary_untouched": r["post_canary_untouched"],
        "trap": r["stack_chk_fail_trap"],
        "err": r["emu_error"],
        "hit_pc": r["canary_first_hit_pc"],
        "hist": r["store_pc_histogram"],
    })
    print("%-18s count=%-6d loop_max_end=%-7s loop_bytes=%-7s all_max_end=%-7s canary=%-5s after=%s"
          % (tag, count, r["writes_loop_only"]["max_end_off"],
             r["writes_loop_only"]["bytes_written_distinct"], w["max_end_off"],
             r["canary_hit"], r["canary_bytes_after"]))
    sys.stdout.flush()

with open(os.path.join(LOGS, "a1_summary.json"), "w") as f:
    json.dump(rows, f, indent=2, ensure_ascii=False)

hdr = ("| count | slots | 写循环 store 数 | 写循环覆盖字节 | 写循环最高偏移(相对 a2) | 全部写入最高偏移 | 命中 canary(a2+0x1d0) | canary 事后 | 0x33448c 返回 w0 |\n"
       "|---|---|---|---|---|---|---|---|---|\n")
lines = [hdr]
for r in rows:
    lines.append("| %d (0x%x) | %d | %d | %s | %s | %s | %s | `%s` | %d |\n" % (
        r["count"], r["count"], r["slots"], r["loop_events"], r["loop_distinct"],
        r["loop_max_end"], r["max_end_off"],
        "是" if r["canary_hit"] else "否", r["canary_after"], r["w0"]))
with open(os.path.join(LOGS, "a1_summary.md"), "w") as f:
    f.writelines(lines)
print("".join(lines))
