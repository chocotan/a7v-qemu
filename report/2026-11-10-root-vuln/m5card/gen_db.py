#!/usr/bin/env python3
"""构造一张合法的 10 MiB DATABASE.BIN（SIDB 卡上数据库）。

格式与校验算法全部取自 libmpr.so 原指令：
  * magic 16 B           = _ZN4sidb7g_magicE @ .rodata 0x377484
  * 0x28 u16 version     = 1            (0x20ec40: ldrh w25,[x19,#40]; cmp w25,#1)
  * 0x2c u32 file size   = 0xa00000     (0x20ec00: ldrsw x0,[x19,#44]; cmp x0,x3)
  * 0x30 u32 recsize / 0x34 u32 payloadsize / 0x38 u32 string blk / 0x3c u32 binary blk
  * 0x44 u32 count
  * 0x4000..0x7bff  15360 bit 位图
  * 0x7c00+4i       15 个分块校验和（覆盖 0x4000+i*0x400, 0x400）
  * 0x3ffc / 0x7ffc / 0xbffc / 0xfffc  4 个头部校验和

校验算法（原指令 sidb::CalcChecksum 0x1ead70）：
  64 位小端字累加；尾部 (len&7) 字节拼成一个字、其余补 0；64 位回绕。
存储值（原指令 msub 序列）：
  头部/分块 -> sum % 0xfffffffb（= 4294967291 = 2^32-5）  0x20ecc8 / 0x20ed4c
  记录体   -> sum % 0xfff1                              0x1f245c
"""
import argparse
import os
import sys

MAGIC = bytes.fromhex("9c0cdd8b900254017f91efcaebe3df05")
FILESIZE = 0xA00000
MOD_HDR = 4294967291          # 0xfffffffb
MOD_REC = 0xFFF1

OFF_VER = 0x28
OFF_SIZE = 0x2C
OFF_RECSIZE = 0x30
OFF_PAYLOAD = 0x34
OFF_STRBLK = 0x38
OFF_BINBLK = 0x3C
OFF_ARRBLK = 0x40
OFF_COUNT = 0x44
BITMAP = 0x4000
BITMAP_LEN = 0x3C00
CHUNK_CK = 0x7C00
HINT = 0x7C44
TYPE_CNT = 0x7C80            # [0x7c80..0x7c8c] = 4 个分类型记录数（Load 会回填）
CK0, CK1, CK2, CK3 = 0x3FFC, 0x7FFC, 0xBFFC, 0xFFFC
REC_BASE = 0x10000


def calc_checksum(buf, off=0, length=None):
    """sidb::CalcChecksum 0x1ead70 的等价实现。"""
    if length is None:
        length = len(buf) - off
    m = memoryview(buf)[off:off + length]
    n = length >> 3
    total = 0
    for i in range(n):
        total = (total + int.from_bytes(m[i * 8:i * 8 + 8], "little")) & 0xFFFFFFFFFFFFFFFF
    rem = length & 7
    if rem:
        w = int.from_bytes(bytes(m[n * 8:n * 8 + rem]), "little")
        total = (total + w) & 0xFFFFFFFFFFFFFFFF
    return total


def u16(b):
    return int.from_bytes(b, "little")


def u32(b):
    return int.from_bytes(b, "little")


def build(recsize, count, used_bits, path, payloadsize=0x90, strblk=0x95,
          binblk=0x1000, arrblk=0x1000, hint=0, rec_type=2, rec_next=0xFFFFFFFF):
    """返回 10 MiB 的 DATABASE.BIN。

    recsize  : 记录跨距（0x30，未校验）—— 决定 gp_db+0x10000+idx*recsize 落点
    count    : 记录数（0x44，未校验）—— FindNextIndex 的扫描上界
    used_bits: 位图里置 1 的索引集合；idx 由 FindNextIndex(count, hint, bitmap) 求出
    path     : 记录 0 里的媒体路径字节（同时是 CreateStringRecord 的写入内容来源）
    """
    img = bytearray(FILESIZE)
    img[0:16] = MAGIC
    img[OFF_VER:OFF_VER + 2] = (1).to_bytes(2, "little")
    img[OFF_SIZE:OFF_SIZE + 4] = FILESIZE.to_bytes(4, "little")
    img[OFF_RECSIZE:OFF_RECSIZE + 4] = recsize.to_bytes(4, "little")
    img[OFF_PAYLOAD:OFF_PAYLOAD + 4] = payloadsize.to_bytes(4, "little")
    img[OFF_STRBLK:OFF_STRBLK + 4] = strblk.to_bytes(4, "little")
    img[OFF_BINBLK:OFF_BINBLK + 4] = binblk.to_bytes(4, "little")
    img[OFF_ARRBLK:OFF_ARRBLK + 4] = arrblk.to_bytes(4, "little")
    img[OFF_COUNT:OFF_COUNT + 4] = count.to_bytes(4, "little")
    img[HINT:HINT + 4] = hint.to_bytes(4, "little")

    # 位图：bit = 记录存在
    for i in used_bits:
        img[BITMAP + (i >> 3)] |= 1 << (i & 7)

    # 记录 0：type-2（binary），带一条指向"存在"的媒体文件路径
    rec = REC_BASE
    img[rec + 0] = rec_type & 0xF
    img[rec + 4:rec + 8] = rec_next.to_bytes(4, "little")
    plen = len(path)
    img[rec + 8:rec + 10] = ((plen << 1) | 1).to_bytes(2, "little")
    img[rec + 10:rec + 10 + plen] = path
    rec_ck = calc_checksum(img, rec, payloadsize) % MOD_REC
    img[rec + payloadsize:rec + payloadsize + 2] = rec_ck.to_bytes(2, "little")

    # 15 个位图分块校验和
    for i in range(15):
        v = calc_checksum(img, BITMAP + i * 0x400, 0x400) % MOD_HDR
        img[CHUNK_CK + 4 * i:CHUNK_CK + 4 * i + 4] = v.to_bytes(4, "little")

    # 4 个头部校验和（互不覆盖，写入顺序无关）
    for off, start, length in ((CK0, 0, 0x3FFC), (CK1, 0x7C40, 0x3BC),
                               (CK2, 0x8000, 0x3FFC), (CK3, 0xC000, 0x3FFC)):
        v = calc_checksum(img, start, length) % MOD_HDR
        img[off:off + 4] = v.to_bytes(4, "little")
    return bytes(img)


def parse_checksums(img):
    return {
        "ck0@0x3ffc": u32(img[CK0:CK0 + 4]),
        "ck1@0x7ffc": u32(img[CK1:CK1 + 4]),
        "ck2@0xbffc": u32(img[CK2:CK2 + 4]),
        "ck3@0xfffc": u32(img[CK3:CK3 + 4]),
        "chunks@0x7c00[0..14]": [u32(img[CHUNK_CK + 4 * i:CHUNK_CK + 4 * i + 4]) for i in range(15)],
        "rec0_ck@0x10090": u16(img[REC_BASE + 0x90:REC_BASE + 0x92]),
    }


def selftest():
    img = build(recsize=0x20000, count=2, used_bits=[0], path=b"/PRIVATE/M4ROOT/CLIP/C0001.MP4")
    assert len(img) == FILESIZE
    assert img[0:16] == MAGIC
    # 校验和自检：重算并与落盘值比对
    ck = parse_checksums(img)
    assert ck["ck0@0x3ffc"] == calc_checksum(img, 0, 0x3FFC) % MOD_HDR
    assert ck["ck1@0x7ffc"] == calc_checksum(img, 0x7C40, 0x3BC) % MOD_HDR
    for i in range(15):
        assert ck["chunks@0x7c00[0..14]"][i] == calc_checksum(img, BITMAP + i * 0x400, 0x400) % MOD_HDR
    assert ck["rec0_ck@0x10090"] == calc_checksum(img, REC_BASE, 0x90) % MOD_REC
    # FindNextIndex 等价模型
    assert find_next_index(img, 2, 0) == 1, find_next_index(img, 2, 0)
    img3 = build(recsize=0x1000, count=3, used_bits=[0, 1], path=b"A")
    assert find_next_index(img3, 3, 0) == 2
    print("selftest OK  cksums=%s" % ck)


def find_next_index(img, count, hint):
    """sidb::headerStructure::FindNextIndex 0x1e9cd0 的等价模型（仅用于自检/预期值）。"""
    v2 = count
    v4 = v2 >> 6
    rounds = ((1 if (v2 & 0x3F) else 0) + (v2 >> 6))
    for v5 in range(rounds):
        v1 = (hint >> 6) + v5
        v3 = (v1 // v4) if v4 else 0
        idx = v1 - v3 * v4
        word = int.from_bytes(img[BITMAP + idx * 8:BITMAP + idx * 8 + 8], "little")
        if word != 0xFFFFFFFFFFFFFFFF:
            b = (hint & 0x3F) if v5 == 0 else 0
            while b != 0x40:
                if not (word >> b) & 1:
                    v3 = b + v1 * 0x40
                    v4b = (v3 // v2) if v2 else 0
                    return (v3 - v4b * v2) & 0xFFFFFFFF
                b += 1
    return 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--recsize", type=lambda x: int(x, 0), default=0x20000)
    ap.add_argument("--count", type=lambda x: int(x, 0), default=2)
    ap.add_argument("--used", default="0", help="逗号分隔的置位索引，如 0 或 0,1")
    ap.add_argument("--path", default="/PRIVATE/M4ROOT/CLIP/C0001.MP4")
    ap.add_argument("--payload", type=lambda x: int(x, 0), default=0x90)
    ap.add_argument("--strblk", type=lambda x: int(x, 0), default=0x95)
    ap.add_argument("--out", default=None)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        if not a.out:
            return
    used = [int(x, 0) for x in a.used.split(",") if x.strip() != ""]
    img = build(a.recsize, a.count, used, a.path.encode(), payloadsize=a.payload,
                strblk=a.strblk)
    if a.out:
        with open(a.out, "wb") as f:
            f.write(img)
    idx = find_next_index(img, a.count, 0)
    prod = (idx * a.recsize) & 0xFFFFFFFF          # 0x1f23d0: mul w0, w24, w0
    print("recsize=%#x count=%d used=%s len=%d idx=%d prod=%#x expect_write=+%#x" % (
        a.recsize, a.count, used, len(img), idx, prod, 0x10000 + prod))
    print(parse_checksums(img))


if __name__ == "__main__":
    main()
