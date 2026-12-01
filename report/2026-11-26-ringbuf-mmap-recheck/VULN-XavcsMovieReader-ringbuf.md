# Sony ILCE-7M5 固件 XavcsMovieReader 环形缓冲区堆越界写

**类型**: 堆越界写（CWE-787），攻击者可控内容和长度
**组件**: `libmpr.so` — `XavcsMovieReader::_read_stream_from_file`
**受影响固件**: ILCE-7M5 `35020_04.2026041302`（其他使用同一 `Mpr-Library` 的机型未核查）
**触发**: SD 卡上放置特制 MP4，在回放界面播放该文件
**可利用性**: **未确定**。代码缺陷与可达性均已指令级确认；能否达到代码执行取决于运行时环后相邻映射的性质，静态分析无法回答（见 §6）。
**定级建议**: 在可利用性确定前，按"已确认的堆越界写，影响待定"处理，不宜直接定为 RCE，也不宜降为仅 DoS。

---

## 1. 摘要

相机回放 MP4 时，`XavcsMovieReader` 把文件 `stsz` box 声明的单样本大小 `sample_size` 直接用作向 2 MB 环形缓冲区读取数据的长度。从 `stsz` 解析到 `Fsys_Read` 调用，全程没有把该长度与环容量比较。

环形缓冲区按写指针位置把请求切成一到两段。第一段始终落在环内；**第二段从环起始地址开始、长度不受环容量约束**，其 `memset` 和 `Fsys_Read` 会线性越过环末尾。

`stsz` 解析器对 `sample_size` 的唯一约束是 `< 16 MB`，因此越界量上限约 12–16 MB，内容为 MP4 `mdat` 段原始字节。

## 2. 根因

### 2.1 `stsz` 解析器：唯一检查是 16 MB 上限

`libmpr.so` `0x2a2970`：

```
2a2a40: ldp   w0, w2, [sp, #0x78]      ; w0 = sample_size (BE), w2 = sample_count
2a2a48: rev   w0, w0
2a2a58: cmp   wzr, w0, lsr #24         ; 唯一检查
2a2a64: b.ne  #0x2a29c0                ;   sample_size >> 24 != 0 → 错误 0x1000
2a2a4c: stp   w0, w2, [sp, #0x58]      ; 原值写入输出结构, 无其他钳制
```

即 `sample_size < 0x01000000`。没有按环容量、按文件大小或按任何上限钳制。

分发器 `0x2ab038` 把结果直接存进 track 节点：

```
2ab06c: ldur  x1, [x1, #-0xe4]         ; {sample_size, sample_count}
2ab070: str   x1, [x19, #0x110]        ; node+0x110 = sample_size
```

### 2.2 采样大小服务：只校验索引，不校验大小

`0x297468`：

```
2974f8: ldr   w19, [x2, #0x110]        ; sample_size
2974fc: cbz   w19, #0x297510           ; 0 → 走 per-sample 表
297500: umull x26, w19, w22            ; total = sample_size × count (零扩展, 无溢出检查)
297508: str   x26, [x25]               ; → 请求长度
```

此前的越界检查只针对 `start + count − 1 ≤ sample_count`，与单个样本大小无关。

### 2.3 长度算术：按页取整，32 位

`_read_stream_from_file` `0x152e10`，签名 `(this, file, offset, w3 = len, flag, dst)`：

```
152e50: mov   w19, w3                  ; len 截为 32 位
152e7c: bl    RingBuffer::GetWritePointer
152e90: and   x21, x0, #0x1ff          ; 写指针页内偏移
152e9c: add   w20, w19, x21            ; len + pageoff (32 位)
152eb0: add   w20, w2, w20, lsl #9     ; round_up_512
152ec4: add   w2, w27, w2              ; round_up_4096 → req
152ecc: bl    RingBuffer::ConvertToBaseList(ring, wptr 页对齐, req)
```

`req = round_up_4096(sample_size + (wptr & 0x1ff))`。没有任何一步把 `req` 与环容量比较。

### 2.4 分段：第二段长度不受环容量约束

`RingBuffer::ConvertToBaseList` `0x144da0`：

```
144df4: sub   x23, x22, x23            ; off  = ptr − base
144df8: sub   w2, w25, w23             ; remaining = size − off
144dfc: cmp   w2, w20
144e00: b.hs  #0x144e40                ; remaining ≥ len → 单段, 界内
144e0c: bl    BaseList::Add            ; seg0 = (ptr, remaining)        ← 界内
144e10: sub   w2, w20, w25             ; seg1len = len − size
144e18: add   w2, w2, w23              ;         + off
144e20: bl    BaseList::Add            ; seg1 = (base, seg1len)          ← 可超过 base+size
```

`seg1len = req − remaining + off`。当 `req + off > 2 × size` 时，`seg1` 末端超过 `base + size`。

### 2.5 越界点：seg1 的 memset 与 Fsys_Read

```
15337c: bl    BaseList::Get(1, &ptr1, &len1)
15338c: memset(ptr1, 0, len1)          ; ★ 越界零写
153394: mov   w2, w20                  ; w20 = req − seg0 已读
15339c: bl    Fsys_Read(file, ptr1, w20)   ; ★ 越界写, 内容来自 mdat
```

### 2.6 读取路径上没有剩余量检查

`RingBuffer::GetRemainSize` / `GetFreeArea` 在 `libmpr.so` 全库的调用者只有 `XavcOutBandParamDataBuffer` 和 `XavcsMovieWriter`。`XavcsMovieReader` 的文件读取路径不调用它们。

读循环 `0x15a6f0` 在调 `_read_stream_data` 前确实有一道闸门 `0x1588a0`，但它检查的是**解码器 ES 缓冲区**（`Codec::GetVideoEsWriteList` + `CheckBufferFreeSize`），那是另一块缓冲，不是被写的 2 MB 环。

## 3. 触发条件

1. 构造 MP4，`moov/trak/mdia/minf/stbl/stsz` 中 `sample_size` 为固定值（`sample_size ≠ 0`），取值在 `(2 × 2 MB − wptr, 16 MB)` 区间；实际值见 §4。
2. `mdat` 段在对应 sample 偏移处有足够的攻击者控制字节。
3. 放入 SD 卡 `PRIVATE/M4ROOT/CLIP/`，相机回放界面播放。

## 4. 溢出几何

环 `size = 0x200000`，由 `operator new[](0x200000)` 分配（`0x15d4c4`、`0x15d4d8`），`RingBuffer` 以 `size = 0x200000` 初始化（`0x15d514`）。

- seg0 = `[wptr 页对齐, base + size)`，长度 = 剩余量，**界内**。
- seg1 = `[base, base + req − remaining + off)`，**越界量 = seg1len − size**。

写指针位置决定阈值。下表为对每组 `wptr` 穷举得到的首次越界 `sample_size`：

| 写指针 `wptr` | 首次越界 `sample_size` | 该点越界量 | 备注 |
|---|---|---|---|
| `0x000000` | `0x400001` | `0x1000` | 恰为 2×size + 1 |
| `0x000200` | `0x3ff001` | `0x400` | — |
| `0x001234` | `0x3fe000` | `0x1400` | 非整页写指针；页取整回绕提前触发，此档 `memset` 越界 0x1400、`Fsys_Read` 越界 0x200 |
| `0x1ff000` | `0x3fe000` | `0x3fc000` | 写指针近环尾，seg0 仅 0x1000 |
| `0x1fffff` | `0x3fe000` | `0x3fec00` | — |

主阈值近似为 `sample_size > 2 × size − wptr`。非整页写指针时，`round_up_4096` 可使越界提前约 4 KB 发生，但该档只有 `memset` 的零写越过较多，文件数据只越过几百字节。

上限：`sample_size = 0xffffff` 时

| `wptr` | seg1 长度 | 越界量 |
|---|---|---|
| `0x000000` | `0xe00000` | **12.0 MB** |
| `0x100000` | `0x1000000` | **14.0 MB** |
| `0x1ff000` | `0x11fe000` | **16.0 MB** |

越界内容：`memset` 段为零，`Fsys_Read` 段为 `mdat` 原始字节，攻击者完全可控。越界量由 `sample_size` 控制，但实际落点受 `Fsys_Read` 返回值影响（文件不够长时少读）。

复现脚本：`ringbuf_model.py`（纯 Python，逐条对应 §2.3–2.4 的算术，带穷举断言）。

## 5. 进程环境

`/sbin/init`：

```
export MALLOC_MMAP_THRESHOLD_=131072
export MALLOC_CHECK_=3
```

- 2 MB ≥ 128 KB 阈值，环走 glibc `mmap` 独立映射，**不在主堆的 `brk` 区**，chunk 头 `size` 字段带 `IS_MMAPPED` 位。
- `MALLOC_CHECK_=3` 开启，堆一致性检查处于活跃状态。
- 进程为 root，无 `setuid`/`seccomp`/`SELinux`（据设备固件分析，本轮未独立复核）。

## 6. 可利用性：未确定

### 6.1 已确立

- 缺陷真实、路径可达（§2，§3）。
- 越界内容可控，长度可控，上限约 12–16 MB（§4）。
- 环是独立 `mmap`（§5）。

### 6.2 因此不成立的分析

- **"覆盖堆上相邻 C++ 对象的 vtable / 函数指针"**：独立 `mmap` 之后是地址空间里的下一个 `VMA`，身份由运行时 `mmap` 分配顺序决定，与 `malloc` chunk 布局无关。
- **"堆喷射提高命中率"**：喷的是主堆，打不到 `mmap` 区。
- **"无 ASLR 所以地址可写死"**：库基址稳定不等于环后那块映射的身份稳定。

### 6.3 决定性未知

环所在 `mmap` 区间之后紧邻的 `VMA` 是什么。三种可能，后果完全不同：

| 环后相邻映射 | 后果 |
|---|---|
| 未映射页 | `memset` 先崩，**DoS** |
| 另一个库或匿名映射，无函数指针、无被后续间接引用的结构 | 写坏它，大概率崩溃或功能异常，**难以利用** |
| 含函数指针、`vtable`、`GOT` 或被后续间接调用的结构的映射 | 可能可控，需逐个定位 |

静态分析无法区分。能区分的只有运行时内存视图：目标进程的 `/proc/<pid>/maps`，或一份**正在播放视频时**的进程内存快照。

一份关机/挂起状态的全内存快照已被检查：`libmpr` 已加载，但 `XavcsMovieReader` 未运行，环不存在。该快照不能用于本问题。

### 6.4 现有真机实验不足以定论

已知的两次真机实验：

| `sample_size` | 现象 | 解读 |
|---|---|---|
| 48 MB | "动态影像文件错误"，无崩溃 | **未触及溢出**。48 MB 超过 §2.1 的 16 MB 上限，在解析器即被拒。 |
| 4 MB | 前 59 帧正常，最后一帧"文件错误" | `4 MB = 0x400000` 在上限内，到达溢出路径且恰在阈值上。但未记录当时写指针、文件实际可读长度与进程状态，无法区分"溢出发生后解码器报错"与"其他前置检查拒绝"。 |

4 MB 那次是唯一真正碰到溢出路径的实验，信息不足。重做需记录 `_read_stream_from_file` 入口的 `w3` 与 `GetWritePointer` 返回值，以及播放后进程是否存活。

## 7. 修复建议

按优先级：

1. **`_read_stream_from_file`**：在调 `ConvertToBaseList` 前，若 `req > ring.size` 则返回错误。这是最小修复，直接封住越界。
2. **`RingBuffer::ConvertToBaseList`**：拒绝 `len > size` 的请求，而不只是切段。防御纵深。
3. **`stsz` 解析器**：除 `< 16 MB` 外，增加与 track 实际配置相关的上限（如按 `stsd` 的采样条目大小、或按 `mdat` 长度）。
4. **读循环闸门 `0x1588a0`**：目前只检查解码器 ES 缓冲，应同时检查流环形缓冲的 `GetRemainSize()` 是否容纳本次请求。

## 8. 时间线与状态

| 日期 | 事件 |
|---|---|
| 2026-11-10 | 首次发现，定级"可达 root"。数据流地址正确，但 `stsz` 解析器的 16 MB 检查被漏看，溢出量被高估为 ~4 GB。 |
| 2026-11-16 | 两次真机实验，结论"溢出已发生但无害"。48 MB 实验未触及溢出，该结论不成立。 |
| 2026-11-26 | 指令级复核。修正溢出量（12–16 MB）、阈值（`> 2×size − wptr`）、利用模型（环为独立 `mmap`）。撤回"可达 root"定级。 |

当前状态：

```
代码缺陷     已确认 (指令级)
可达         已确认 (回放触发)
溢出量       12–16 MB, 内容可控
可利用性     未确定 — 取决于环后相邻映射, 需运行时内存视图
```

## 附录 A: 关键地址

| 地址 (`libmpr.so`) | 函数 / 作用 |
|---|---|
| `0x2a2970` | `stsz` 解析器；`0x2a2a58` 为唯一检查 |
| `0x2ab038` | 分发器，`0x2ab070` 写 `node+0x110` |
| `0x297468` | 采样大小服务；`0x297500` `umull` |
| `0x15a4b0` | `_read_stream_data`，`0x15a674` 取 `entry.size` |
| `0x152e10` | `_read_stream_from_file`，长度算术 |
| `0x144da0` | `RingBuffer::ConvertToBaseList`，分段 |
| `0x15337c`–`0x15339c` | seg1 `memset` + `Fsys_Read`，越界点 |
| `0x15d4c4`、`0x15d4d8` | `operator new[](0x200000)` |
| `0x1588a0` | 读循环闸门（检查解码器缓冲，非环） |

## 附录 B: 证据文件

同目录下：

| 文件 | 内容 |
|---|---|
| `dis_2a2970_stsz_parser.txt` | `stsz` 解析器全文 |
| `dis_2ab038_stsz_dispatch.txt` | 分发器 |
| `dis_297468.txt` | 采样大小服务 |
| `dis_152e10.txt` | `_read_stream_from_file` 前半 |
| `dis_144da0_ConvertToBaseList.txt` | 分段逻辑 |
| `dis_153168_two_segment_path.txt` | seg0 读 |
| `dis_153360_seg1.txt` | seg1 读 |
| `dis_15d4c0_ring_alloc_init.txt` | 环分配与初始化 |
| `dis_1588a0_gate.txt`、`dis_15ce00_readloop_gate.txt` | 读循环闸门 |
| `ringbuf_model.py` | 长度算术模型 |

反汇编由 capstone 对 `libmpr.so`（sha256 `23a1cdbc…9d88a`）`.text` 直接生成，`bl` 目标已解析为符号名。
