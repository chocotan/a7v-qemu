# XavcsMovieReader 环形缓冲溢出：指令级复核与勘误

日期: 2026-11-26
对象: ILCE-7M5 固件 `35020_04.2026041302`，`libmpr.so`（sha256 前缀 `23a1cdbc1b93f49c`）
性质: 对 `2026-11-10-root-vuln` / `2026-11-12-root-exploit-research` / `2026-11-16-final-findings` 三份旧报告的独立复核。**旧报告原文不改，本文为当前有效结论。**
方法: 纯静态。capstone + pyelftools 逐指令反汇编，加一个与反汇编逐条对应的长度算术模型。未连接真机，未写卡，未在 `/tmp` 存材料。

## 1. 结论

| 问题 | 结论 |
|---|---|
| 代码缺陷是否存在 | **是**。`stsz.sample_size` 到 `Fsys_Read` 长度之间没有与环容量比较的检查，指令级逐环确认（§3）。 |
| 是否可达 | **是**。卡上 MP4 + 回放界面播放该文件。 |
| 溢出量 | 约 **12–15 MB**，不是旧报告写的"最多 ~4GB"（§4）。 |
| 48 MB 真机实验说明了什么 | **没有触及溢出**。48 MB 超过 `stsz` 解析器的 16 MB 上限，在入口即被拒，"文件错误"就是这个拒绝（§5）。 |
| 能否达到 root | **目前不能判定，且旧报告的利用路径不成立**。环是独立 `mmap`，不是主堆的相邻 chunk；"覆盖相邻 C++ 对象 vtable"的模型没有依据。环后面那块映射是什么，静态分析给不出答案（§6）。 |

一句话：**漏洞真实、可达；可利用性未知；旧报告"可达 root (CVSS ~7.8)"的定级缺乏依据，应降为"已确认的堆越界写，可利用性待定"。**

## 2. 对旧报告的逐条纠正

| # | 旧报告表述 | 复核结果 | 证据 |
|---|---|---|---|
| 1 | `stsz` 解析器 `sub_2a2970` "无钳制" | 地址正确，但**有且仅有一处检查**：`sample_size >> 24 == 0`，即 `sample_size < 0x01000000`（16 MB）。不是零钳制，也不是按环容量钳制。 | `0x2a2a54`–`0x2a2a64`，`dis_2a2970_stsz_parser.txt` |
| 2 | 数据流第 [3] 环 "`sub_297468` 采样服务：仅钳 count/index，不钳单个 size" | 属实。`[node+0x110]` 非 0 时 `total = sample_size × count`（`umull`，零扩展，无溢出检查）；越界检查只针对 `start+count-1 ≤ sample_count`。 | `0x2974f8`–`0x297504`、`0x2974e0`–`0x2974f4`，`dis_297468.txt` |
| 3 | 环形缓冲 "`RingBuffer::ConvertToBaseList` 不校验请求长度" | 属实。它只按"写指针到环尾的剩余量"把请求切成 1 段或 2 段，两段长度都不与环容量比较。 | `0x144df4`–`0x144e20`，`dis_144da0_ConvertToBaseList.txt` |
| 4 | "溢出阈值 `sample_size > 2 × 2MB = 4MB`" 与另一处 "`size > 0x200000` 即溢出" 两说并存 | **前者对**。主阈值 `sample_size > 2×ring − wptr_off`。seg0 永远在界内，只有 seg1 越界。非整页写指针时页对齐回绕可提前约 4 KB 触发，但那只写零。 | `ringbuf_model.py` 对 5 组 `wptr` 穷举验证 |
| 5 | "溢出大小可控（最多 ~4GB）" | **错**。受第 1 条的 16 MB 上限约束，最大约 12 MB（`wptr=0`）到 15 MB（`wptr` 近环尾）。 | 同上 |
| 6 | "溢出分两阶段，阶段 1 memset 越界写零，即使文件很小也会发生" | 需修正：seg0 的 `memset` 长度 = 剩余量，**在界内**；越界的 `memset` 和 `Fsys_Read` 都在 seg1，且 seg1 长度由请求长度决定，文件小则读得少但零写照样发生。 | `0x153380`–`0x15339c`，`dis_153360_seg1.txt` |
| 7 | "`RingBuffer Init 调用 = 0x15d3a4`"、"`0x15b0c8` 辅助函数 0x15b07c 被调用 6 次" | 这些地址都在**同一个函数** `sub_15a6f0`（读循环，2444 B）内部，不是独立分配器。实际有三处 `operator new[](0x200000)`：`0x15b0c8`、`0x15d4c4`、`0x15d4d8`；`RingBuffer` 初始化调用在 `0x15d518`（`x0=x25, x1=x26, w2=0x200000`）。 | `dis_15d4c0_ring_alloc_init.txt` |
| 8 | "48 MB 真机实验：溢出已实际发生，相机存活，相邻映射吸收破坏" | **错**。48 MB 在第 1 条被拒，没有到达 `Fsys_Read`。那个实验既没证明溢出无害，也没证明溢出发生。 | §1 第 1 条 |
| 9 | "溢出量 4 MB = `8MB − 4MB`，推荐 `sample_size = 8MB`" | 推荐值本身在 16 MB 以内，可以到达溢出；但对应溢出量应按 §4 重算，不是简单相减。 | `ringbuf_model.py` |
| 10 | "`MALLOC_MMAP_THRESHOLD_=131072` ⇒ 2 MB 环为独立 mmap" | 属实，且是本次新增的关键事实。旧报告的利用模型（堆上相邻对象、`malloc` chunk 布局）与它矛盾。 | `sbin/init` 第 16 行 |

未发现问题的部分：第 [1][2][4][5][6][7] 环的地址和"无钳制"结论（除第 1 环的 16 MB 上限外）经逐指令核对属实；`_read_stream_from_file` 的签名 `f(this, file, offset, w3=len, flag, dst)` 属实。

## 3. 完整数据流（指令级）

```
stsz box
  0x2a2970  解析 12 字节头: [sp+0x7c]=sample_size(BE), [sp+0x80]=sample_count(BE)
  0x2a2a48  rev w0, w0                               ; 大端 → 小端
  0x2a2a58  cmp wzr, w0, lsr #24  ; b.ne 0x2a29c0   ; ★ 唯一检查: sample_size < 16MB
  0x2a2a4c  stp w0, w2, [sp, #0x58]                  ; 原值写入输出结构
        ↓
  0x2ab054  bl 0x2a2970                              ; dispatcher 调用解析器
  0x2ab06c  ldur x1, [sp+0x11c]                      ; {sample_size, sample_count}
  0x2ab070  str x1, [x19, #0x110]                    ; ★ node+0x110 = sample_size, node+0x118 = count
        ↓
  0x2974f8  ldr w19, [x2, #0x110]                    ; 取 sample_size
  0x297500  umull x26, w19, w22                      ; total = sample_size × count
  0x297508  str x26, [x25]                           ; → 请求长度
        ↓
  0x15a660  ldr w3, [x0, #0xc]                       ; 队列 entry.size
  0x15a674  ldr w3, [x0, #8]  ; cbz → skip           ; 只查 != 0
  0x15a694  bl _read_stream_from_file                ; w3 = size
        ↓
  0x152e50  mov w19, w3                              ; 截为 32 位
  0x152e7c  bl RingBuffer::GetWritePointer
  0x152e90  and x21, x0, #0x1ff                      ; 页内偏移
  0x152e98  add x0, x21, w19, uxtw
  0x152eb0  add w20, w2, w20, lsl #9                 ; round_up_512(len + pageoff)
  0x152ec4  add w2, w27, w2                          ; round_up_4096 → [sp+0x78]  ★ 32 位
  0x152ecc  bl RingBuffer::ConvertToBaseList          ; (ring, wptr 页对齐, len)
        ↓
  0x144df8  sub w2, w25, w23                         ; remaining = size - (ptr - base)
  0x144dfc  cmp w2, w20  ; b.hs 0x144e40             ; remaining ≥ len → 单段
  0x144e0c  bl BaseList::Add(ptr, remaining)         ; seg0: 有界
  0x144e10  sub w2, w20, w25  ; add w2, w2, w23      ; seg1 len = len - size + (ptr-base)
  0x144e20  bl BaseList::Add(base, seg1len)          ; ★ seg1 可以超过 base+size
        ↓
  0x15337c  bl BaseList::Get(1, &ptr1, &len1)
  0x15338c  memset(ptr1, 0, len1)                    ; ★ 越界零写
  0x153394  mov w2, w20  ; w20 = round_len - seg0 已读
  0x15339c  Fsys_Read(file, ptr1, w20)               ; ★ 越界写文件内容 (mdat 原始字节)
```

补充核实：`RingBuffer::GetRemainSize` / `GetFreeArea` 在整个 `libmpr.so` 里的调用者只有 `XavcOutBandParamDataBuffer` 和 `XavcsMovieWriter`（`xref.py 0x144950 0x144cb4`），**MovieReader 的文件读取路径不调用任何剩余量检查**。读循环 `sub_15a6f0` 在 `0x15cf78` 调的闸门 `sub_1588a0` 检查的是**解码器 ES 缓冲区**（`Codec::GetVideoEsWriteList` + `CheckBufferFreeSize`），那是另一块缓冲，与被写的 2 MB 环无关。

## 4. 溢出几何

- 环容量 `ring = 0x200000`（2 MB），`operator new[](0x200000)`。
- 请求长度 `req = round_up_4096(sample_size + (wptr & 0x1ff))`，32 位运算。
- seg0 = `[wptr 页对齐, ring)`，长度 = 剩余量，**在界内**。
- seg1 = `[base, base + req − remaining + wptr_off)`，**越界量 = seg1_len − ring**。

`ringbuf_model.py` 的穷举结果（每组 `wptr` 取首次出现越界的 `sample_size`）：

| `wptr` | 首次越界 `sample_size` | 越界量 | 备注 |
|---|---|---|---|
| `0x000000` | `0x400001` | `0x1000` | 恰为 2×ring+1 |
| `0x000200` | `0x3ff001` | `0x400` | — |
| `0x001234` | `0x3fe000` | `0x1400` | 非整页，页对齐回绕提前触发；此档 memset 越界 0x1400、Fsys_Read 越界 0x200 |
| `0x1ff000` | `0x3fe000` | `0x3fc000` | 写指针近环尾，seg0 只有 0x1000 |
| `0x1fffff` | `0x3fe000` | `0x3fec00` | — |

上限：`sample_size = 0xffffff` 时越界约 12 MB（`wptr=0`，seg1 = 0xe00000）到 15 MB（`wptr≈ring`，seg1 = 0x11fe000）。

## 5. 旧真机实验的重解读

`2026-11-16-final-findings` 记录：

| 测试 | 旧解读 | 复核解读 |
|---|---|---|
| 原始视频（零修改） | 正常播放 | 不涉及 |
| `entry[59] = 4 MB` | 前 59 帧正常，最后一帧"动态影像文件错误" | `4 MB = 0x400000`，**在 16 MB 以内**，会到达溢出路径（恰在阈值上，越界量取决于当时的 `wptr`）。"文件错误"更可能来自 `Fsys_Read` 读到文件尾（entry[59] 起点后只有约 58 MB 可读，4 MB 够读，所以这点存疑，见下）或 seg1 写入后解码失败。**这是唯一一个真正触及溢出的实验，但没有记录 `wptr`、文件长度和崩溃状态，无法定论。** |
| `entry[59] = 48 MB + pattern` | "溢出已实际发生，相机存活" | `48 MB = 0x3000000`，`>> 24 = 3 ≠ 0`，在 `0x2a2a58` 被拒，返回错误码 `0x1000`。**未到达 `Fsys_Read`。** |

4 MB 那一档我不能再往前推：`ringbuf_ladder.py` 注释写"entry[59] 起点 0x7869AC，文件尾部 58 MB 可读"，4 MB 确实够读，所以"文件错误"不是因为读越界。它要么是溢出真的发生后解码器报错，要么是别的前置检查。要分清只能重做实验，且必须记录 `wptr`（在 `_read_stream_from_file` 入口下断或打日志）和进程是否存活。

## 6. 可利用性

### 已确立

- 进程为 root，无 `setuid`/`seccomp`/`SELinux`（旧报告附录 A，本轮未复核）。
- 溢出内容来自 `mdat`，攻击者可控；溢出量由 `sample_size` 控制，上限约 12–15 MB。
- `sbin/init` 第 15–17 行：`MALLOC_OPTIONS=gfffffffff`、`MALLOC_MMAP_THRESHOLD_=131072`、`MALLOC_CHECK_=3`。2 MB ≥ 128 KB 阈值 ⇒ 环是 **glibc `mmap` 的独立映射**（chunk 头 `size` 字段带 `IS_MMAPPED` 位），不在主堆的 `brk` 区里。

### 因此不成立的

- "环后面是相邻 C++ 对象的 vtable / 函数指针"——独立 `mmap` 后面是地址空间里的下一个 `VMA`，身份取决于当时 `mmap` 的分配顺序，与 `malloc` chunk 布局无关。
- "堆喷射提高命中率"——喷的是主堆，打不到 `mmap` 区。
- "`system@PLT = libmpr_base + 0x92F30` 可直接跳"——前提是有可控的间接跳转点，目前没有任何证据表明环后面存在这样的点。

### 未确立（决定能否 root 的关键）

环所在 `mmap` 区间之后紧邻的 `VMA` 是什么。可能性有三种，后果完全不同：

| 环后面是 | 后果 |
|---|---|
| 未映射页 | `memset` 先崩，**DoS**，不可利用 |
| 另一个库或匿名映射（无指针/无代码引用的数据） | 写坏它，大概率崩溃或功能异常，**难以利用** |
| 有函数指针、`vtable`、`GOT` 或被后续间接调用的结构的映射 | 可能可控，需要逐个定位 |

静态分析区分不了这三种。能区分的只有真机内存视图：`/proc/<pid>/maps`（需要 shell，目前没有），或者一份**播放状态下**的 WBI 快照。

### 关于 WBI

`2026-11-10-root-vuln/m5card/work/analyze-wbi.md` 已确认 WBI 是挂起时的 300 MiB 物理内存快照，`libmpr` 基址 `0x7f5f544000` 三重实证。但两点要注意：

1. 快照里**没有页表**，物理页到用户态虚拟地址只能靠指针反推。
2. 挂起时相机是否在播放视频，直接决定环在不在快照里。下文已核实：**不在播放，环不在**。

已执行（`wbi_find_ring.py` + `wbi_crosscheck.py`，输出见对应 `.out.txt`）：**这份快照里没有环，挂起时相机不在播放视频。**

| 检查 | 结果 |
|---|---|
| `RingBuffer` 对象（`[+0]` 指针、`[+8] = 0x200000`、`[+0x10] = 0`） | 结构候选 341 处，但 `base` 落在用户态 `mmap` 区（`0x7f..`/`0x7e..`，页对齐）的 **0 处**。候选的 `base` 全是小整数或杂项值。 |
| glibc `mmap` chunk，尺寸 `0x201000`（2 MB 请求按页取整后的尺寸） | 全镜像 668 个合法 `mmap` chunk 里只有 1 处，位于 sec 102 +0x6c000；其上下文是常量表（前四个 qword 全 0，后跟 `0x60/0xe0/0x200/0x100`，`prev_size` 不合法），不是堆 chunk。 |
| 快照是否有能力保存环 | 有。668 个 `mmap` chunk 中 467 个 ≥ 1 MB；按物理地址合并后有 16 个连续区间 ≥ 2 MB。所以这是"确实没有"，不是"没存下来"。 |
| `libmpr` 是否在用 | 是。指向 `[0x7f5f544000, +0x16c000)` 的指针 3184 个，集中在 sec 410–415，与 `analyze-wbi.md` 一致。库加载了，只是 `XavcsMovieReader` 没在跑。 |

一次被交叉验证推翻的误读：首轮扫描在 sec 2/287/494 发现 6 处 `ftyp` 字符串，我一度据此认为快照里有 MP4 文件映射。看上下文后确认它们是内核符号表里的 `fs_umode_to_ftype`、`audit_name_to_fstype_to_name`，与 MP4 无关。**没有任何证据表明挂起时相机接触过 MP4 文件。**

第一轮搜索用错的两个 `chunk` 尺寸（`0x200002`、`0x200012`）也已更正：glibc 对 `mmap` 请求按页取整，2 MB 请求的 `size` 字段是 `0x201002`。

## 7. 状态

```
代码缺陷        ✅ 确认 (指令级, 本文 §3)
可达            ✅ 确认 (回放触发; 4MB 档旧实验触及, 细节不足)
溢出量          ✅ 12–15 MB (§4)
可利用性        ⚠️ 未知 — 取决于环后 VMA 身份, 需真机内存视图
现有 WBI 快照   ✗ 不含环 (挂起时未播放, §6) → 无法用于回答可利用性
旧定级 "可达 root, CVSS ~7.8"   ✗ 撤回, 改为 "堆越界写, 可利用性待定"
```

下一步若要继续这条线，只有一个有意义的动作：取得**播放视频状态下**的进程内存视图（在回放界面播放时挂起后取 WBI，或其他能拿到 `/proc/<pid>/maps` 的途径），确定环后 `VMA`。在那之前，任何利用链设计都是猜测。现有这份快照（sha256 前缀 `bac110d0f567c79c`）不能再用于此目的。

## 8. 文件

| 文件 | 内容 |
|---|---|
| `dis_2a2970_stsz_parser.txt` | `stsz` 解析器全文 |
| `dis_2ab038_stsz_dispatch.txt` | dispatcher 把 `sample_size` 写入 `node+0x110` |
| `dis_297468.txt` | 采样大小服务（`umull` 无溢出检查） |
| `dis_15c228.txt` | 取 `MoviePresentationInfo`，调 `MakeInfoList` |
| `dis_15281c_MakeInfoList.txt` | 建 64 B 解码表条目（先写后查的那个结构，与环无关） |
| `dis_15a4b0_read_stream_data.txt` | 队列消费，取 `entry.size` 调溢出函数 |
| `dis_152e10.txt` | `_read_stream_from_file` 前半：长度算术 |
| `dis_144da0_ConvertToBaseList.txt` | 分段逻辑，无容量比较 |
| `dis_153168_two_segment_path.txt` | seg0 读（有界） |
| `dis_153360_seg1.txt` | seg1 `memset` + `Fsys_Read`（越界点） |
| `dis_15d4c0_ring_alloc_init.txt` | 三处 `new[](0x200000)` 与 `RingBuffer` 初始化调用 |
| `dis_1588a0_gate.txt`、`dis_15ce00_readloop_gate.txt` | 读循环闸门（查的是解码器 ES 缓冲，不是环） |
| `dis_1511b4_TransferInfoTable.txt` | `CheckBufferFreeSize`（闸门的比较函数） |
| `ringbuf_model.py` | 长度算术模型，带穷举断言 |
| `xref.py` | `libmpr.so` 交叉引用（PLT 感知），用法见文件头 |
| `disasm_plt.py` | 反汇编并把 `bl` 目标解析为 PLT 符号 |
| `find_stsz.py` | 按立即数/数据段定位 MP4 box tag 常量 |
| `wbi_find_ring.py` / `.out.txt` | 在 WBI 快照里搜环：`mmap` chunk 头与 `RingBuffer` 对象 |
| `wbi_crosscheck.py` / `.out.txt` | 交叉验证否定结论：全部 `mmap` chunk 直方图、连续区间、`ftyp` 上下文、sec 102 可疑头上下文 |
| `libxavcmp4_syms.txt` | `libXavcMp4` 导出符号清单（仅 14 个，解析器本体是隐藏符号） |

复现（项目根目录）：`python3 final/a7m5-re/report/2026-11-26-ringbuf-mmap-recheck/ringbuf_model.py`。`disasm_plt.py` 与 `xref.py` 依赖 `work/a7m5-raw/{d.py,plt.json,funcs.json}`，同样需在项目根目录运行。

本轮只读分析，原始固件树未改动，未执行回收。
