# WBI 分区解码产物分析：真机内存布局与 libmpr 加载基址实证

日期：2026-11-17（深度任务）
输入（只读）：`final/a7m5-qemu/runtime/research/wbi/`（decoded/ 1225 节 + layout.json + decode-summary.json + source/ 内核源码 + test-sony-lz77）
输出：本文 + 同目录复现脚本 `solve-libmpr-base.py`

## ① WBI 本质判定（有源码证据，非猜测）

`source/kernel/power/warm.c`（Sony 2019/2022 GPL 源码）+ `include/linux/warmboot.h`：

- **WBI = Warm Boot Image，即挂起到闪存的完整 RAM 快照**（`PM_SUSPEND_DISK` + SSBOOT 快照启动），不是 "Write Back Init"，也不是内存初始化模板。
- 生成时机：相机关机/挂起时，内核把所有 saveable 物理页（跳过 free 页、kernel RO、memrsv 保留区）按物理连续段压缩（Sony LZ77，flags=9 = WBI_COMPRESS|WBI_LZ77_COMPRESS）写入 nflasha5。
- 头部结构（warmboot.h）：
  - `wb_header{fVersion="WBI2", sections, resume_vector, dVersion, sector_size=512, r_data_size, o_data_size, kern_start/size/cksum}`
  - `wb_section{addr(物理地址), rlen, olen, virt(内核线性地址), cksum, flag(WBI_SH_ZERO)}` ← **每节自带物理+虚拟地址标签**
- decode-summary.json：源 nflasha5（sha256 bac110d0...），存储 93,060,608 B → 快照 314,712,064 B（300MiB 真实 RAM），resume_vector=8,598,227,816，1225/1225 节全部解码。
- `test-sony-lz77(.c/.so)` 仅为解码器自测（输出 A7M4_SONY_LZ77_BOUNDED_SELFTEST_PASS）；`source/wbi_lz77.c|h`、`wbi_raw.c` 是解码参考实现。

**结论：WBI = 真机挂起瞬间的 300MiB 物理内存取证镜像，价值等同于一次全内存转储。**

## ② 区段/内存拓扑清单

layout.json 1225 节 → 物理内存图（每节 physical/virtual/bytes/sha256）：

| 项 | 值 |
|---|---|
| DRAM 基址 | **0x200000000（8 GiB）**，窗口 ~0x203e00000–0x230000000（≈1 GiB RAM） |
| 内核线性映射 | **virt = 0xffffff8000000000 + (phys − 0x200000000)**（1225/1225 节一致） |
| 主体驻留区 | 0x20e4c0000–0x230000000（用户进程+内核数据+页缓存）；低区 0x203e00000、0x205000000(7.5MiB)、0x2143e4000–0x215be4000(24MiB) |
| 最大单段 | 0x22b000000–0x230000000（78 MiB ×3 节，典型大池/媒体缓冲） |
| 页表 | **不在快照内**（全镜像 0 个 PTE 密集页；`saveable()` 跳过保留页）→ 物理→用户态 VA 只能靠指针取证 |
| ELF 映像 | 140 个页对齐 AArch64 DYN ELF（各库/PIE，含 libc.so.6、libcrypto.so.3、libcurl.so.4、libIMDB.so、libsencore.so 等） |

## ③ 对 delta 探测的价值：直接给出真机锚点（本报告核心成果）

### libmpr.so 真机加载基址 B = 0x0000007f5f544000（页对齐，三重实证）

1. **重定位差分指纹**：libmpr（A7M5 本体 `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`，sha256 23a1cdbc1b93f49c… 与任务给定一致）`.data.rel.ro`（vaddr 0x41ebe0）有 688 槽连续 R_AARCH64_RELATIVE 重定位。相邻槽差值与 B 无关，作指纹全镜像扫描命中 section-0410（phys 0x224523000）+0x6dbe0，**688/688 槽全部满足 mem = B + addend** → B = 0x7f5f544000。
2. **glibc link_map**（section-0375+0x1d0，phys 0x20fe431d0）：
   `l_addr=0x7f5f544000, l_name=0x555de32c60(→"libmpr.so"@phys 0x20fe43698), l_ld=0x7f5f96adc0 = B+0x426dc0(=PT_DYNAMIC 精确命中), l_next=0x555de4e9f0, l_prev=0x555de33ce0`
3. **同基址第二 link_map**（sec0375+0x550，l_ld=B+0x40f000, l_name=0x7f5facdd08）：第二个进程（fork 系）同样把 libmpr 装在 0x7f5f544000 —— 提示该基址跨进程稳定（fork 继承或 mmap 布局确定）。

### 立即可用的绝对地址

| 锚点 | 绝对 VA |
|---|---|
| libmpr ELF 头/文本基址 | 0x7f5f544000 |
| .data.rel.ro (0x41ebe0, 0xa420B) | 0x7f5f95ebe0 |
| PT_DYNAMIC / GOT 区 (0x426dc0) | **0x7f5f96adc0**（GOT 槽 = B + 文件内 got vaddr，文件已知 → 所有 GOT 条目绝对地址可直接写出） |
| libmpr 结束（memsz 0x16b128） | 0x7f5f6af128 |
| 相机应用进程堆 | **0x555de3xxxx–0x555de4xxxx**（link_map 链在此，heap 指针 0x555de34698 等） |
| libmpr 上方邻近映射 | 0x7f5f971b30…0x7f5facdd01（后续库，间距 B+0x42d730 起） |
| libmpr 数据页物理簇 | phys 0x22458d000–0x22462e000+（178 页含指向 [B,B+0x600000) 的指针）；文本页 phys 0x2274a7000(file+0x180000)、0x227527000(file+0x80000) |

### 对二分探测的直接意义

- 前人 QEMU delta=0x61de8000 证伪原因现在清楚：真机 mmap 区在 **0x7f5f_xxxxxxx**，QEMU 用了低位布局；真机堆在 0x555d_e3xxxx（0x55 段）。
- pool→libmpr 距离探测的已证区间（[0,45MB) 映射、(45,55MB) 洞、1.53GB 洞）可与 B 直接对账：pool 绝对 VA = B − delta。若 pool 也在 0x7f5f 连续 mmap 区内，delta ≈ 数十 MB 量级的候选可先验真/证伪：pool 必然落在已知映射拓扑（libmpr 上方 0x7f5f97xxxx 处的邻居库、下方 heap 0x555de3xxxx 之外的 0x7f5f 系映射）里。
- 若 SIDB pool 可由内容特征在快照中定位物理页，则用与本文相同的指针法（找指向该页的用户态指针/结构）可解出 pool 绝对 VA，delta 无需再在真机上二分。

## ④ 下一步建议

1. **解 pool VA**：用 SIDB pool 已知结构/魔数在 1225 节里 grep 物理页 → 扫描全镜像指向该页范围内候选 VA 的 qword（或 pool 自身结构里的自引用指针）→ 得 pool 绝对 VA → delta = B − pool_VA 一步定案。脚本框架已在 `solve-libmpr-base.py`（指纹法可复用）。
2. **走完整 link_map 链**：l_next=0x555de4e9f0 所在堆页不在 sec0375（该节 heap VA 覆盖不连续），在相邻 section（phys 0x20fe4xxxx 前后节）中按 va 锚点换算继续走链，可得全部 ~100 个库的基址 → 完整 mmap 图，进一步压缩 pool 候选区间。
3. **ASLR 核验**：本快照两个进程同基址；若能再取一次 WBI（不同次开机）比对 B 是否变化，判定 Sony 是否关 ASLR（相机固件常见 mmap 布局固定），决定 B 可否直接当恒定基址用于 exploit。
4. GOT 绝对地址已可写：GOT[target] = B + got_slot_vaddr（文件 section 表可查），SIDB 写原语目标地址直接可用 0x7f5f544000 族。

## 附：产物/证据指针

- 基址求解复现脚本：本目录 `solve-libmpr-base.py`（重定位差分指纹 + link_map 解析）
- 快照与账本：`final/a7m5-qemu/runtime/research/wbi/decoded/{layout.json, section-*.bin}`（只读，未改动）
- 关键 section：0410(.data.rel.ro 物理页)、0375(link_map+模块表+堆)、033/040(内核侧引用)、0076/0083/0403/0412/0510(字符串引用)
- 未执行回收：本任务只读分析；新增物仅本报告目录内 2 个文件（约数 KB）。/tmp 中过程文件（elf-scan.txt、libmpr-meta.pkl、elf-candidates.txt）已随收尾删除。
