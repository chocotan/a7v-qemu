#!/usr/bin/env python3
"""生成证据用 hexdump：a2 附近的写入结果（canary 区域）。"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM      # noqa: E402

import uc_common as C                                   # noqa: E402
import harness_a1 as A1                                 # noqa: E402
import harness_a2 as A2                                 # noqa: E402

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
DUMP = os.path.join(HERE, "dumps")
os.makedirs(DUMP, exist_ok=True)
A2_BASE = C.STACK_BASE + 0x100000


def dump_after_a1_run(count, real_count, real_extent, refcount):
    """重跑 harness 并抓 a2 区域；harness_a1.run 内部已构造好内存，这里直接复用其逻辑。"""
    import io
    import contextlib
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        r = A1.run(LIB, count, 1, A2_BASE, 200_000_000, False,
                   real_count=real_count, refcount=refcount, real_extent=real_extent)
    return r


def main():
    cases = [
        ("a1_c39_stub", dict(count=39, real_count=False, real_extent=False, refcount=0)),
        ("a1b_rc27_realcount", dict(count=0, real_count=True, real_extent=False, refcount=0x27)),
        ("a1c_rc27_fullreal", dict(count=0, real_count=True, real_extent=True, refcount=0x27)),
        ("a1c_rc26_fullreal", dict(count=0, real_count=True, real_extent=True, refcount=0x26)),
    ]
    for tag, kw in cases:
        r = dump_after_a1_run(**kw)
        lines = ["# %s" % tag,
                 "count_seen=%s max_end_off=%s canary_hit=%s canary_after=%s w0=%s" % (
                     r["effective_count_stored"], r["writes"]["max_end_off"],
                     r["canary_hit"], r["canary_bytes_after"], r["return_w0"]),
                 "a2=%s canary_off=0x1d0 buffer=0x1cc" % r["a2"],
                 "# 0x1c0 是尾部单 extent 写入区, 0x1cc..0x1cf 是缓冲之后的 4 字节空洞, 0x1d0 是 canary",
                 "", r["a2_hexdump"], ""]
        # 需要 uc 才能 hexdump；用 harness 返回的 entries + 重新读内存不可行，
        # 因此这里改由 harness_a1 内部 dump 的字段重建文本
        lines.append("entries[34..39]:")
        for e in r["entries"]:
            if e["i"] >= 34:
                lines.append("  i=%-2d at=0x%03x offset=0x%08x len=0x%08x (expect 0x%08x/0x%08x)" % (
                    e["i"], e["at"], e["offset"], e["length"],
                    e["expect_offset"], e["expect_length"]))
        lines.append("store_pc_histogram=%s" % r["store_pc_histogram"])
        with open(os.path.join(DUMP, tag + ".txt"), "w") as f:
            f.write("\n".join(lines) + "\n")
        print(tag, "->", r["writes"]["max_end_off"], r["canary_hit"])

    # A2: 逐记录跑，记录写出可以读回的原始字节
    for rec, n in ((0, 52), (0, 53), (3, 14), (3, 15)):
        r = A2.run(LIB, n, A2_BASE, 200_000_000, rec)
        with open(os.path.join(DUMP, "a2_rec%d_c%d.txt" % (rec, n)), "w") as f:
            f.write("record=%d base=a2+0x%x count=%d max_end_off=%s canary_hit=%s after=%s\n"
                    % (rec, 0x98 * rec, n, r["writes"]["max_end_off"],
                       r["canary_hit"], r["canary_bytes_after"]))
            f.write("head=%s\nentries[0..2]=%s\n" % (r["head"], r["entries"][:3]))
            f.write(r["a2_hexdump"] + "\n")
            f.write("hist=%s\n" % r["store_pc_histogram"])
        print("a2", rec, n, r["writes"]["max_end_off"], r["canary_hit"])


if __name__ == "__main__":
    main()
