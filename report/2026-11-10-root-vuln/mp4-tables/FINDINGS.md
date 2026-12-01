# A7M5 `libmpr.so` — MP4 / XAVC 容器表解析只读审计

日期：2026-11-10（并发 worker，方向：MP4/XAVC 容器表）
目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（本轮核验一致）
方式：**只读静态反编译 + 原指令核对**。未运行 VM/真机，未修改原件，未使用 `/tmp`。
所有地址为未重定位 VA（DYN 文件内 VA）。

---

## 0. 结论先行

### 0.1 直接回答本轮的必答问题

> **是否存在“文件 count → 越界写（堆/栈）→ 控制流”的链？**

**在本轮审计的 MP4/XAVC 容器表路径上，没有找到。** 这些表解析器是防御式写法：
每个由文件给出的 `entry_count` 都必须与 `box_payload_size / element_size` **精确相等**
（`udiv` + `msub` + `cmp` 双条件），因此 count 无法独立膨胀；每个变长元素（AVC/HEVC 参数集 NAL）
的拷贝缓冲按**已校验过的长度**单独分配，不存在固定槽位数组。

**能找到的最强后果是 DoS（内存放大），不是内存破坏：**

| 编号 | 类型 | 地址 | 后果 | 置信度 |
|---|---|---|---|---|
| **F1** | 校验缺口（未证可利用） | `0x2c67f8` `cbz x3,0x2c683c` | `stsz` 在 `payload==0` 时**跳过** `count == payload/4` 交叉校验，`sample_count` 变成完全不受约束的 u32，而 per-sample 表为空 | 高（指令已核） |
| **F2** | 堆内存放大 DoS | `0x2aa144` `mov x2,#0xb8` | `moov` 内 `trak` 数量无上限，每个 8 字节 `trak` 盒头分配 **184 B** + 8 B 分配器头 ⇒ **约 24×** 放大；全在 root 进程堆上 | 高 |
| **F3** | 循环次数由文件声明（低） | `0x2c820c` 的 `for (v6=0; v6<v2; v6++)` | `sbgp` 组数 `v2` 是文件里的 u32，循环次数不设上限，但每轮必须成功解析一个真实盒 → 由文件长度兜住 | 中高 |

**没有 OOB 读被证成可回显**；没有 OOB 写；没有 UAF。

### 0.2 逐条回答 7 项任务

| # | 问题 | 答案 | 关键指令 |
|---|---|---|---|
| 1 | `stco/co64` entry_count 上限？`count*4/8` 32 位乘法？循环受双重约束？`count=0x40000000` 溢出？ | **安全**。entry_count 不单独采信，必须等于 `(boxsize-hdr)/esize`（`udiv`+`msub`+`cmp`）；表中条目**一律按 8 字节 u64 存**（`v6*8`），不按 4/8 变宽；每节点分配 = `count*4|8`（64 位寄存器运算，无回绕）。**`count=0x40000000` 不可构造**：需要 `payload = count*8 = 8 GiB`，而 `boxsize` 已被夹到父盒剩余 ≤ 文件长度。 | `0x2c6af4/0x2c6af8/0x2c6b00/0x2c6b04` |
| 2 | `stsz` 的 `sample_size`/`sample_count`；`sample_size==0` 分支；表项读取越界？ | **校验缺口 F1**：`payload!=0` 时 `count == payload/4` 强校验；`payload==0` 时**整段跳过**，count 可任意。消费端 `0x297468` 仍有 `[obj+0x118] >= start+count-1` 与“缓存块剩余条数”双重检查，越界读数**未证**。`sample_size!=0` 时 `umull` 64 位乘积无回绕。 | `0x2c67f8`、`0x2974f0`、`0x297500`、`0x297590` |
| 3 | `avcC`/`hvcC` 的 `numOfArrays`/`numOfNalus`/NAL `length` | **安全**。`avcC`: `numSPS = byte5 & 0x1f`，`numPPS = byte6`（整字节）；每个 NAL 用 `(p[0]<<8|p[1])` 做长度，先校验 `2 <= 剩余` 且 `len <= 剩余-2`，再 `alloc(len)` + `memcpy(len, len)`。`hvcC`: `numOfArrays = byte22`，数组内 `numNalus` = u16 BE，同样走同一校验函数。**目标结构是固定 0x40/0x30 字节，但其中只有指针，NAL 数据另分配——没有固定槽位。** | `0x2a3dec`（共用校验）、`0x2afd54`、`0x2afe2c` |
| 4 | `stsd` entry_count / 每 entry box size / 嵌套深度 | **安全**。`0x28e2fc` 硬性要求 `*entry_count == 1`，否则返回 2；视频 entry 类型白名单 `mp4v`/`PNG `/`encv`；样本描述固定 `memcpy(0x38)` 到栈缓冲；子盒遍历以“样本描述盒尾”为硬上界（`end-cur <= 7` 退出），每类子盒最多认一次（`if (already) skip`）。 | `0x28e2fc`、`0x2af90c..0x2af9a4` |
| 5 | `moov`/`trak` 数量是否固定数组？ | **无固定数组**（因此无数组越界），但**无上限**，`trak` 链表逐条 `alloc(0xb8)` → **F2 放大 DoS**。 | `0x2aa140` + `stp x28,x28,[x20,#160]` 链表挂接 |
| 6 | `elst/stts/ctts/stsc/stss` 等 | `elst` **完全没有解析器**（全镜像 `.text/.data/.rodata` 无 `elst` 常量/字符串）→ 编辑列表被忽略。`stts/ctts/stsc/stsz/stco/co64/stss/sdtp/sbgp/saiz/saio/subs` 全在 `0x2c820c` 里顺序解析，每个都以 `(offset, remaining)` 递归收窄并 `if (consumed <= avail)` 复查。**未发现 32 位乘法写或固定数组。** | `0x2c820c` |
| 7 | 可达性 | **不需要用户播放**。`mpr::GetMovieProperties`（appFw 导入）→ `mpr::IntegPlayGetRecordInfo` → `mpr::IntegPlayGetRecordInfoFromMp4` → `sub_2ead38`(open) + `sub_2ea088`(parse) → `sub_2798b8` → `sub_2ab7a8`(ftyp→moov) → `sub_2a9d04`(moov 子盒) → `sub_2aa140`(trak) → `sub_2c820c`(stbl 表)。 | `0xe9a44`、`0xe801c`、`0xe7d08`、`0xe7f0c` |

### 0.3 root 可能性判断

**不能。** 本轮没有产出任何写原语；能拿到的最强原语是“按文件长度线性放大的堆分配”。
在该进程是 root、PIE、partial RELRO、无 PAC/BTI 的前提下，**一旦**有任意写就能直接 ROP，
但本轮证据不支持，因此 **不宣称 root**，也不宣称“MP4 不存在 bug”——只声明这 7 个具体表路径已审完且未发现。

---

## 1. 目标与可达性（任务 7）

### 1.1 解析器在 AP 用户态 root，且入口在“取记录信息”这条路上

```text
appFw.so  ──导入──> mpr::GetMovieProperties        (0xe9750, 948 B)
   │
   └─ 0xe9a44  bl mpr::IntegPlayGetRecordInfo      (0xe7f78)
        └─ 0xe801c  bl mpr::IntegPlayGetRecordInfoFromMp4   (0xe7c5c, 796 B)
             ├─ 0xe7d08  bl sub_2ead38   ; Fsys_Open + calloc(0x20000) 读缓冲
             └─ 0xe7f0c  bl sub_2ea088   ; ftyp/moov/trak 主解析
                  ├─ 0x2e1cac  校验 brand "XAVC" (0x58415643)
                  ├─ 0x2e1cec  兼容 brand 表 (XAVC/mp42)
                  └─ 0x2798b8  →  0x27998c bl sub_2ab7a8
                        └─ 0x2ab9c4 bl sub_2a9d04   ; moov 子盒
                             └─ 0x2aa180 bl sub_2abf14  ; trak 子盒（tkhd/mdia/edts）
                                  └─ … → sub_2c820c     ; stbl 表集
                                       └─ 0x2c834c bl sub_2c66f4  ; stsz
                                       └─ 0x2c8380 bl sub_2c69e8  ; stco/co64
```

`sub_2ea088` 的全部 8 个调用者（`kuna xrefs --to 0x2ea088`）：

| 调用点 | 所属函数 | 语义 |
|---|---|---|
| `0xd1e34` | `mpr::RotateMovie` (0xd1c0c) | 旋转影片（编辑） |
| `0xe2b30` | `mpr::IntegMediaGetRecordInfoFromMp4` (0xe2880) | **媒体库取记录信息** |
| `0xe7f0c` | `mpr::IntegPlayGetRecordInfoFromMp4` (0xe7c5c) | **播放侧取记录信息** |
| `0x110830` | `mpr::GetRecordInfoFromMp4` (0x11076c) | 通用取记录信息 |
| `0x15bbac` | `sub_15b2ec` | 内部（导出封装） |
| `0x15f774` | `sub_15f5e8` | 内部 |
| `0x169980` | `sub_168c3c` | 内部 |
| `0x27022c` | `libMp4Signature::GetSignatureInfo` (0x26fcfc) | **数字签名/完整性信息** |

`mpr::GetMovieProperties` 由 `appFw.so` 以 `*UND*` 导入（`objdump -T` 已核），
`GetDigitalSignatureInfoForMovie` 同样是导入符号。因此：

- **不需要用户点开/播放**：任何“取影片属性/时长/分辨率/签名信息”的调用都会走完整容器解析；
- 与静图路径（`mpr::ReadStillImage`）是完全对偶的结构，静图那条已证由 `MtpwIfDbWrapper::getObjProperty` 在
  **PTP 属性查询**时触发；MP4 这条由 `GetMovieProperties` 触发，属于同一类触发面；
- 无 setuid/seccomp/SELinux（沿用主报告 §2 结论），解析器即 root。

**置信度：高**（调用指令逐条核对，符号为 `.dynsym` 导出的真实 C++ 名字）。

### 1.2 I/O 不是一次性整文件映射，越界读会被读失败挡住

`0x292630` 是带窗口缓存的“按偏移读”：

```asm
; 0x292630 入口保存流状态 (0x30 B)，循环
2926xx: cmp   x?, x?          ; 已读 < 请求
       b.hs  ...
       ...  bl 0x293954        ; 实际 Fsys_Read 填窗口
       ...
       *a4 = 实际读到字节数
```

所有调用者都做 `if (requested != got) return 0x101;`（例如 `0x2c6ad4`、`0x2c67d4`）。
所以“盒 size 声明得比文件大”只会导致 `0x101`，不会读到相邻内存。

---

## 2. `stco` / `co64`（任务 1）

### 2.1 解析器 = `sub_2c69e8 → sub_2c6890`（不是写入器）

上一轮把 `0x299120` 当作 `stco/co64`。**该结论需要修正**：`0x299120/0x299100` 位于
`sub_299058`（0x299058..0x299434），属于“采样时间/音频参数换算”，它比较 `[x19+0x130]` 是否为 `co64`
只是为了挑选元素宽度 8 而非常规 4——**不在 stbl 解析链上**。
同理 `sub_2de25c`（含 `co64`/`stco` 两个常量）是 **muxer 写入路径**：
它从内存里的 u64 偏移表按 `4|8` 字节大端序列化后写文件（`sub_2b2b58` 是“写”），
`sub_2c1fb8` 则扫描 u64 偏移表判断“是否有 >32 位偏移，需要升 co64”。
两者都不消费卡上文件。

**真正的读取器**是 `sub_2c69e8`（`stco`/`co64` 解析），由 `sub_2c820c+0x174`（stbl）调用。

### 2.2 关键指令链（全部取原编码，见 `evidence/verify_sites.py`）

```asm
; --- 选元素宽度 ---
2c6a68: 528c6de1   mov  w1, #0x636f
2c6a6c: 72ae6e81   movk w1, #0x7374, lsl #16     ; "stco"
2c6a70: 6b01001f   cmp  w0, w1
2c6a74: 540001a0   b.eq 2c6aa8                    ; -> w26 = 4
2c6a78: 5286c681   mov  w1, #0x3634
2c6a7c: 72ac6de1   movk w1, #0x636f, lsl #16     ; "co64"
2c6a80: 6b01001f   cmp  w0, w1
2c6a84: 54000640   b.eq 2c6b4c                    ; -> w26 = 8
2c6a88: 52802020   mov  w0, #0x101                ; 其它类型：错误
2c6aa8: 5280009a   mov  w26, #4
2c6b4c: 5280011a   mov  w26, #8

; --- 读 version/flags + entry_count，并做双重校验 ---
2c6ad8: f9403fe0   ldr  x0, [sp,#120]             ; box size
2c6ae0: 2a1a03e1   mov  w1, w26                   ; 4 或 8
2c6ae4: b94087e2   ldr  w2, [sp,#132]             ; entry_count (文件, BE)
2c6ae8: cb130000   sub  x0, x0, x19               ; payload = size - hdr(8/16+8)
2c6af0: 5ac00842   rev  w2, w2
2c6af4: 9ac10803   udiv x3, x0, x1                ; payload / esize
2c6af8: 9b018060   msub x0, x3, x1, x0            ; payload % esize
2c6afc: b5fffc60   cbnz x0, 2c6a88                ; 余数非 0 -> 0x101
2c6b00: eb22407f   cmp  x3, w2, uxtw              ; 推导条数 == 声明条数
2c6b04: 54fffc21   b.ne 2c6a88
```

⇒ **`entry_count` 完全被 `(boxsize - hdr)/esize` 决定**，不可能出现“count 大而表小”。
`count = 0x40000000` 要求 `payload = 0x200000000`（8 GiB），而 `sub_2c5b28` 已把
`size = min(declared_size, parent_remaining)`（见 §4.1），文件不可能提供 8 GiB 的 moov。

### 2.3 表填充：每节点按 count 分配，循环受 count 约束

```asm
; sub_2c6890(ctx, file, count=a2, esize=a3, outlist=a4, &n, &total)
2c6890: ...  for (v6 = 0; v6 != a2; v6++) {          ; 严格 count 次
          err = sub_292630(a0, a1, &v3, a3, &v2);    ; 每次恰读 esize 字节
          if (err) goto out;
          if (a3 != v2) { err = 0x101; goto out; }
          v8 += a3;
          value = bswap(esize 宽度);
          err = sub_2c1894(a0, value, a4 + 0xd0);    ; 追加到分块链表
        }
```

`sub_2c1894`（追加，`evidence/list_append_2c1894.c`）：

```c
v1 = table[1];                       // 每块容量
if (table[2] && *table[2] < v1) goto append;   // 当前块还有空位
else { alloc(0x18) node; alloc(v1<<3) data; link; }
append:  data[(*cur) * 8] = value;   // 8 字节 u64 槽
         *cur += 1;
```

- **容量是常量 1000**，由 `sub_2c2274`（轨迹对象构造）直接写入：
  `*(u32*)(v1+0x40)=1000; *(u32*)(v1+0x64)=1000; …`（共 11 处，`evidence/track_create_2c2274.c`）。
  因此 `v1<<3 = 8000`，**不存在 32 位回绕**。
- 表项**统一按 8 字节 u64 存放**，与 `co64` 无关——这一点由 `sub_2c1fb8` 直接证实：
  `v1 = v6 * 8; *(u64*)(table + v1)` 且 `v6 < *v4`（节点条数）。所以 4 GiB 以上的 chunk offset
  也能正确承载，不会因 4 字节截断而算错偏移。

**结论（任务 1）：`stco`/`co64` 无整数溢出、无越界写、无越界读。置信度：高。**

---

## 3. `stsz` 补充（任务 2）

### 3.1 解析器 `sub_2c66f4`

```asm
2c67d8: f94043e3   ldr  x3, [sp,#128]        ; box size
2c67dc: 91003294   add  x20, x20, #0xc       ; hdr + 12
2c67e0: 2951e7e7   ldp  w7, w25, [sp,#140]   ; w7 = sample_size, w25 = sample_count
2c67e4: cb140063   sub  x3, x3, x20          ; payload
2c67e8: 5ac00b39   rev  w25, w25
2c67f0: f240047f   tst  x3, #3               ; payload 必须 4 字节对齐
2c67f4: 54fffca1   b.ne 2c6788               ; -> 0x101
2c67f8: b4000223   cbz  x3, 2c683c           ; ★ payload==0 -> 跳过交叉校验
2c6800: d342fc63   lsr  x3, x3, #2            ; payload/4
2c6804: eb39407f   cmp  x3, w25, uxtw
2c6808: 54fffc01   b.ne 2c6788               ; 条数必须相等
2c6828: 97ffff36   bl   2c6500               ; 读 count 个 u32（RLE 压缩入表）
2c683c: 5ac008fc   rev  w28, w7
2c6840: 291666dc   stp  w28, w25, [x22,#176] ; [obj+0xb0]=sample_size, [obj+0xb4]=sample_count
```

### 3.2 F1：`payload == 0` 时交叉校验被整段跳过

`0x2c67f8` 的 `cbz x3, 0x2c683c` 使 `sample_size=0, sample_count=0xffffffff, payload=0` 的
`stsz` **被接受**，落库为 `[obj+0xb0]=0, [obj+0xb4]=0xffffffff`，而 per-sample 表是空的。

逐级追踪这个“count 有值、表为空”的组合，**没有找到越界**：

```asm
; 0x297468 —— “求 [start, start+count) 的采样字节和”
2974d8: f9408044   ldr  x4, [x2,#256]     ; 表对象必须非空，否则 0x1000
2974e0: b9411845   ldr  w5, [x2,#280]     ; 缓存的 sample_count
2974e4: 34000885   cbz  w5, 2975f4        ; count==0 -> 0x200
2974e8: 510006c4   sub  w4, w22, #1       ; ★ 32 位：(count-1)
2974ec: 0b030084   add  w4, w4, w3        ;       + start
2974f0: 6b0400bf   cmp  w5, w4
2974f4: 54000843   b.cc 2975fc           ; sample_count < 末索引 -> 0x1000
2974f8: b9411053   ldr  w19, [x2,#272]    ; sample_size
2974fc: 340000b3   cbz  w19, 297510       ; ==0 -> 走表
297500: 9bb67e7a   umull x26, w19, w22    ; ★ 固定 size：64 位乘积，无回绕
297508: f900033a   str  x26, [x25]        ; *out = size*count
```

`sample_size != 0` 分支：唯一可能的 32 位回绕点是 `0x2974ec` 的 `(count-1)+start`。
`start=1, count=0xffffffff` 时 `w4 = 0xffffffff`，要求 `sample_count >= 0xffffffff`；
随后主循环 `cmp w19,w22; b.cs` 用 `w22=count` 作上界，每读一个元素前**再查缓存块**：

```asm
297570: b8404401   ldr  w1, [x0], #4       ; 读表项
297574: 11000673   add  w19, w19, #1
297578: 8b01035a   add  x26, x26, x1
29757c: 6b16027f   cmp  w19, w22
297580: 54fffc22   b.cs 297504            ; 到 count 结束
297584: b9402e81   ldr  w1, [x20,#44]      ; ★ 当前缓存块有效条数
297588: 0b150263   add  w3, w19, w21
29758c: 6b03003f   cmp  w1, w3
297590: 54ffff08   b.hi 297570            ; 只有 idx < 块内条数才读
297594: ...                                 ; 否则 2970f4 / 2988b8 换块
```

即：**读表项前必定确认 `idx < 块内条数`，换块失败即返回错误**。
`payload==0` 时块内条数为 0，第一次换块就拿不到数据 → 返回错误码，不会落成越界读。

**结论（任务 2）：`
sample_size==0 且 payload==0` 这条不一致状态可达，但下游有第二道 bounds 检查，
本轮未证出越界读/写。F1 记为“校验缺口 / 未证可利用”。置信度：高（指令已核），可利用性：低。**

---

## 4. `avcC` / `hvcC`（任务 3）

### 4.1 子盒遍历的上界来自盒头，且盒 size 被夹到父盒剩余

`sub_2af87c`（3308 B，样本描述子盒遍历，帧 0x210，canary 在 `sp+0x208`）：

```asm
2af90c: f9403be1   ldr  x1, [sp,#112]   ; 当前偏移
2af910: f9406be0   ldr  x0, [sp,#208]   ; 父盒尾（= 起始 + 样本描述 size）
2af914: cb010003   sub  x3, x0, x1
2af918: f1001c7f   cmp  x3, #0x7
2af91c: 54000068   b.hi 2af928          ; 剩余 <= 7 就退出（无死循环）
2af93c: 97fff32a   bl   2ac5e4          ; 读下一个子盒头
```

盒 size 的钳制在 `sub_2c5b28`（`evidence/boxhdr_2c5b28.c`）：

```c
if (7 < a3) {                       // a3 = 父盒剩余字节
    read 8; size = bswap32(); type = bswap32();
    if (size == 1) { if (a3 < 0x10) err; read largesize; hdr += 8; }
    if (7 <= size - 1) {            // size == 0 或 >= 8
        if (!size) size = a3;       // size 0 => 到父盒尾
        if (hdr <= size) {
            if (a3 < size) size = a3;   // ★ 夹到父盒剩余
            *out_type = type; *out_size = size; *out_hdr = hdr;
        }
    }
}
return 0x1000;                      // 其余一律拒绝
```

### 4.2 `avcC` 的处理：固定 0x40 结构体 + 每 NAL 独立分配

```asm
2afd34: aa150340   orr  x0, x26, x21
2afd38: b5ffe360   cbnz x0, 2af9a4     ; 已设置过就跳过（同类子盒只认一次）
2afd40: 528c8ca0   mov  w0, #0x6465     ; "vide"
2afd48: 6b00031f   cmp  w24, w0        ; 必须 video handler
2afd50: aa1303e0   mov  x0, x19
2afd54: d2800802   mov  x2, #0x40       ; ★ 目标结构体 = 64 B（固定）
2afd60: 97ff8ddd   bl   2934d4          ; alloc
2afd7c: 97ffd08b   bl   2a3fa8          ; 解析 AVCDecoderConfigurationRecord -> sp+0x1a0
```

`sub_2a3fa8`（`evidence/avcC_2a3fa8.c`）：

```c
if (6 <= a3) {                                  // 至少 6 字节
    p = buf + off; end = p + a3;
    s = alloc(0x48);                            // 解析结果结构 72 B
    s[0..5] = p[0..5];
    n = p[5] & 0x1f;                            // numOfSequenceParameterSets
    err = sub_2a3dec(ctx, buf, (p+6)-buf, end-(p+6), n, &s[8]);
    if (1 <= end - (buf + consumed)) {
        m = buf[consumed];                      // numOfPictureParameterSets（整字节）
        err = sub_2a3dec(ctx, buf, ..., m, &s[0x20]);
        /* 0x100/0x110/… 高 profile 扩展段，仅当 profile 命中白名单 */
        sub_293cac(ctx, out, 0x48, s);          // 拷 0x48 到调用者栈缓冲
    }
}
```

`sub_2a3dec`（`evidence/nalarray_2a3dec.c`）——**这是所有 NAL 拷贝的唯一入口**：

```c
head = alloc(0x20);
i = 0; cur = p;
while (i != count && 2 <= (end - cur)) {        // ① 至少还有 2 字节读长度
    node = alloc(0x18);
    len  = (cur[0] << 8) | cur[1];              // ② u16 BE
    if (end - (cur + 2) < 0 || (end - (cur + 2)) < len) return 0x1000;   // ③ 长度校验
    buf = alloc(len);                            // ④ 按已校验长度分配
    memcpy(buf, cur + 2, len);                   // ⑤ 拷贝长度 == 分配长度
    append(node(buf, len));
    cur += 2 + len;
    i++;
}
head->consumed = cur - base;  head->remaining = end - cur;
memcpy(out32, head, 0x20);
```

- `count` 最大分别 31（SPS）与 255（PPS 整字节），但**真正的上限是 `avail/2`**（每次至少消耗 2 字节），
  所以节点数 ≤ `a3/2`，与盒大小成正比；
- `len` 是 u16（≤ 0xffff），分配与拷贝严格等长；
- 没有“固定 4 槽/16 槽”的数组，也没有把多个 NAL 拼进一个固定缓冲。

### 4.3 `hvcC` 的处理：固定 0x30 结构体 + 同一 NAL 校验函数

```asm
2afe0c: aa140340   orr  x0, x26, x20
2afe10: b5ffdca0   cbnz x0, 2af9a4
2afe18: 528c8ca0   mov  w0, #0x6465     ; "vide"
2afe20: 6b00031f   cmp  w24, w0
2afe28: aa1303e0   mov  x0, x19
2afe2c: d2800602   mov  x2, #0x30       ; ★ 目标结构体 = 48 B（固定）
2afe54: 97ffd167   bl   2a43f0          ; 解析 HEVCDecoderConfigurationRecord
```

`sub_2a43f0`（`evidence/hvcC_2a43f0.c`）：要求 `0x17 <= a3`，拷 23 字节头部，
`v2 = v1[0x16]`（`numOfArrays`，u8）→ `sub_2a4210`。

`sub_2a4210`（`evidence/hevc_arrays_2a4210.c`）：

```c
for (i = 0; i != numOfArrays && 3 <= (end - cur); i++) {
    node = alloc(0x20);                      // 固定 32 B 数组头
    node[0] = cur[0] >> 7;                   // array_completeness
    node[1] = cur[0] & 0x3f;                 // NAL_unit_type
    n = (cur[1] << 8) | cur[2];              // numNalus（u16 BE）
    err = sub_2a3dec(ctx, base, (cur+3)-base, end-(cur+3), n, &node[8]);  // 同一校验函数
}
```

**结论（任务 3）：`avcC`/`hvcC` 的 `numOfArrays`/`numOfNalus`/`length` 全部先校验后分配，
目标结构是固定大小但其内只有指针。未发现固定槽位溢出或未校验拷贝。置信度：高。**

### 4.4 调用者栈缓冲放得下（排除误判）

`sub_2a3fa8` 把 0x48 字节写到调用者给的 `a4`，`sub_2a43f0` 写 0x30 字节：

| 调用点 | 目标 | 需要 | 帧内可用 | 判定 |
|---|---|---|---|---|
| `0x2afd7c` | `sp+0x1a0` | `0x1a0+0x48 = 0x1e8` | 帧 0x210，canary @ `0x208` | 放得下 |
| `0x2afe54` | `sp+0x170` | `0x170+0x30 = 0x1a0` | 同上 | 放得下 |

---

## 5. `stsd` 样本描述（任务 4）

`sub_28e2fc`（`evidence/stsd_28e2fc.c`）：

```c
if (!a0->field_0x58) return 2;
if (sub_2b7650(...)) ...
if (sub_2b7724(...)) ...
if (v4) {
    if (*v4 != 1) return 2;                       // ★ entry_count 必须恰为 1
    if ((flags & 1) && entry_type != 'mp4v' && entry_type != 'PNG ' && entry_type != 'encv')
        return 1;                                 // ★ 类型白名单
    if ((flags >> 1) & 1) {
        u32 n = a4[1];
        if (!n || (n & 0xffff0000)) return 1;      // 半字校验
        if (sub_293310(...)) ...;
        if (!v7) return 2;
    }
    sub_293ccc(ctx, v5, 0, 0x40);
    v5[0] = *v4;                                  // 只有 1
    sub_293cac(ctx, v6, 0x38, a4);                 // ★ 固定 0x38 拷贝
    return sub_2ca014(ctx, v4, flags, v5);
}
```

- `entry_count` 被硬限制为 1，**不存在 `count` 驱动的样本描述数组**；
- 每条样本描述固定 `0x38` 字节拷到栈，长度与结构体大小一致；
- 子盒遍历（`sub_2af87c`）以样本描述盒尾为上界，且每类子盒只认一次（`orr`+`cbnz` 检查）。

**结论（任务 4）：无 entry_count 溢出、无嵌套深度失控（每层都用盒尾收缩区间，深度受盒大小/8 限制）。置信度：高。**

---

## 6. `moov` / `trak` 数量（任务 5）——F2

`sub_2aa140`（`evidence/trak_2aa140.dis`）：

```asm
2aa140: aa1303e0   mov  x0, x19
2aa144: d2801702   mov  x2, #0xb8        ; ★ 每条 trak 分配 184 B
2aa14c: 97ffa4e2   bl   2934d4           ; alloc
2aa150: aa0003fc   mov  x28, x0
2aa154: b50000a0   cbnz x0, 2aa168
2aa158: 52802002   mov  w2, #0x100        ; 分配失败 -> 0x100
...
2aa180: 94000765   bl   2abf14           ; 解析 trak 子盒（tkhd/mdia/edts）
2aa1bc: f9005b9f   str  xzr, [x28,#176]   ; next = NULL
2aa1c0: f9405280   ldr  x0, [x20,#160]    ; 链表头 [moov+0xa0]
2aa1c4: b5000060   cbnz x0, 2aa1d0
2aa1c8: a90a729c   stp  x28, x28, [x20,#160]   ; 空表：head = tail = node
2aa1d0: f9405680   ldr  x0, [x20,#168]    ; tail
2aa1d4: f900581c   str  x28, [x0,#176]    ; tail->next = node
2aa1d8: f9405680   ldr  x0, [x20,#168]
2aa1dc: f9405800   ldr  x0, [x0,#176]
2aa1e0: f9005680   str  x0, [x20,#168]    ; tail = node
```

- **没有固定数组、没有条数上限**，所以不存在“第 33 条 trak 覆盖相邻字段”这类漏洞；
- 但每条 `trak` 只消耗文件里 **8 字节**（空 `trak` 盒头即可，`sub_2c5b28` 接受 `size==8`），
  却分配 `0xb8 = 184` 字节 + 分配器 8 字节头 ≈ **24× 放大**；
- 若 `trak` 内还有 `mdia/minf/stbl`，`sub_2c2274` 还会再 `alloc(0x1f0)`（496 B）轨迹对象
  （`sub_2c0804` 里 `if (!*(long*)(v2+0x170)) sub_2c2274(...)`）。

⇒ 一个 100 MB 的 `moov`（全空 `trak`）可让 root 进程分配约 2.4 GB → **可靠 OOM/进程被杀**。
这是本轮唯一“稳定可复现量级”的后果，但属 DoS，不是内存破坏。

**结论（任务 5）：无固定数组溢出；有无上限的堆放大 DoS（F2）。置信度：高。**

---

## 7. 其余表（任务 6）

### 7.1 `elst` 完全没有实现

对 `.text/.data/.rodata` 全量搜索 4CC 字符串与 `movz/movk` 立即数（`evidence/scan4cc_exact.py`
+ 原始字符串搜索）：**`elst`、`sidx`、`tfhd`、`trun` 均无任何出现**。
⇒ 编辑列表 / 分段索引 / 分片盒在本库里**不解析**（对攻击者而言是“无攻击面”，对功能而言是“被忽略”）。

### 7.2 `stbl` 表集是一个顺序、区间收缩的解析器

`sub_2c820c`（`evidence/stbl_stub_2c820c.c`）按固定顺序调用，每个调用都带 `(offset, remaining)`：

```c
v3 = sub_2c5dd4(...);   if (v1 <= a3)          // stts   (0x2c5dd4)
v3 = sub_2c6058(...);   if (v1 <= a3)          // ctts   (0x2c6058)
v3 = sub_2c6398(...);   if (v1 <= a3)          // stsc   (0x2c6398)
v3 = sub_2c66f4(...);   if (v1 <= a3)          // stsz   (0x2c66f4)
v3 = sub_2c69e8(...);   if (v1 <= a3)          // stco/co64
v3 = sub_2c6c94(...);   if (v1 <= a3)          // stss   (0x2c6c94)
v3 = sub_2c6f50(...);   if (v1 <= a3)          // sdtp   (0x2c6f50)
if ([a4+0x130]) { sub_2c761c (saio); sub_2c7894 (saiz); sub_2c7b5c; }
if ([a4+0x134]) { sub_2c7d7c; }
v2 = 读 u32;  v1 += 4;
for (v6 = 0; v6 < v2; v6++) {                 // ★ F3：组数由文件 u32 给出
    sub_2c73d4(a0, a1, a2 + v1, a3 - v1, a5, 0, &v1);   // sbgp
    if (a3 < v1) return 0x1000;
}
if ([a5+0x1a8]) sub_2c7f28(...);              // subs
```

`stts`/`ctts`/`stsc`/`stss` 各自都走与 `stsz`/`stco` 相同的三段式（`sub_2c5b28` 读头 →
读 version/flags → `payload % esize == 0 && payload/esize == count` → `sub_2c6500`/`sub_2c5dd4` 逐条读）。
逐条读的通用函数 `sub_2c6500`（`evidence/tblfill_2c6500.c`）里，元素宽度只可能是 1/2/4，
`payload/esize == count` 已在调用方校验，写入走 `sub_2c17b8`（RLE）→ `sub_2c1290`（展开）：

```c
// sub_2c1290
if (!table[3] || table[2] <= table[3][0])        // table[2] = 块容量
    err = sub_2c11cc(ctx, table[2], 4, &table[0x10], &table[0x18]);
node = table[3];
node_data[node[0] * 4] = value;                  // 索引 < 块内条数
node[0] += 1;
```

### 7.3 唯一的 32 位乘法点：`sub_2c11cc`（已排除）

```asm
2c1214: 1b187ee2   mul  w2, w23, w24       ; 分配字节数 = 容量 × 元素宽度（32 位）
2c1220: 97ff48ad   bl   2934d4
```

`w23` = 块容量。**容量是常量 1000**（`sub_2c2274` 写入 `[obj+0x40]/[+0x64]/[+0x90]/[+0xb8]/…`），
不是文件字段；`w24 ∈ {4, 8}`。`1000*8 = 8000`，不溢出。
`sub_2934d4` 另有 `if (size+8) >> 32 → 拒绝` 的上界，所以即便将来容量被放大也不会静默回绕。

**结论（任务 6）：`stts/ctts/stsc/stss/sdtp/sbgp/saiz/saio/subs` 均无 32 位乘法写、
无固定数组；`elst` 未实现。F3（sbgp 组数循环）只是次数不受限，由后续每轮必须成功读盒兜住。置信度：高。**

---

## 8. 为什么这些表没有 `count → 写` 链（结构层面）

| 机制 | 位置 | 效果 |
|---|---|---|
| 盒头 size 夹到父盒剩余 | `0x2c5b28` | 任何 `payload` 都不超过真实文件剩余 |
| `payload % esize == 0 && payload/esize == count` | `0x2c6af4-0x2c6b04`（stco/co64）、`0x2c6800-0x2c6808`（stsz）、同族 stts/ctts/stsc/stss | `count` 由盒大小推导，不可独立膨胀 |
| 逐条读要求“请求字节数 == 实读字节数” | `0x292630` + 各调用点 | 短读一律 `0x101`，不会读到相邻内存 |
| 分块表容量为编译期常量 1000 | `sub_2c2274` | 不存在 `count × elemsize` 的可控放大 |
| 追加写前检查 `cur < cap` | `sub_2c1894` / `sub_2c1290` / `sub_2c1504` | 索引受限于已分配块 |
| NAL 长度先校验再按长度分配 | `sub_2a3dec` `0x2a3dec+0x6c` | 无固定槽位、无未校验拷贝 |
| `stsd` 强制 `entry_count == 1` | `sub_28e2fc` | 无样本描述数组 |

---

## 9. 未决项（明确未验证）

1. **未在 QEMU/真机复现 F2（trak 放大）**：静态推算 24× 放大，实际峰值取决于进程堆上限与
   `sub_2934d4` 的自有池行为（该分配器带 8 字节头 + 32 位上界检查），未实测。
2. **未审计 SPS/PPS 的下游消费者**：`avcC` 结构 `+0x48`、`hvcC` 结构 `+0x58` 里的 NAL 指针链表
   后续会被谁拿去做“拼成解码器配置 / 拷进定长缓冲”，本轮未追（已确认解析阶段安全）。
   这是本方向剩余的最大盲区——如果某处把它们 `memcpy` 进定长缓冲并累加长度，就会出现写原语。
3. **未审计 `sub_3022a0`（NRT/KLV）**：`ParseNrtFileFromMp4` 在库内仍 0 xref，可达性未证。
4. **未做动态验证**：所有结论均为静态；未构造样本、未运行 VM。
5. **`0x2c820c` 的 `v2`（sbgp 组数）来源**：`sub_292884` 读的是哪个字段未逐字节确认，
   只确认“每轮必须成功解析一个真实盒”。
6. **`0x299058` 的真实语义**（上一轮被误标为 stco/co64）：已确认不在 stbl 链上，
   但其对 `[x19+0x130]` 的 `co64` 判断未继续追。

---

## 10. 证据清单

`evidence/`：

| 文件 | 内容 |
|---|---|
| `verify_sites.py` | **一键复核**：重读 FINDINGS 里引用的 29 条指令原始编码（`29/29 match`） |
| `stco_co64_reader_2c69e8.dis` | stco/co64 解析器反汇编（含 §2.2 全部指令） |
| `stco_fill_2c6890.dis` | 逐条填充循环 |
| `stsz_reader_2c66f4.dis` | stsz 解析器（含 `0x2c67f8` 缺口） |
| `stsz_get_297468.dis` | `0x297468` 采样大小求和（含 `umull` 与块内 bounds） |
| `avcC_hvcC_handlers.dis` | 样本描述子盒遍历 + avcC/hvcC 处理后段 |
| `avcC_2a3fa8.c` / `hvcC_2a43f0.c` | 两个 DecoderConfigurationRecord 解析器 |
| `nalarray_2a3dec.c` / `hevc_arrays_2a4210.c` | NAL 长度校验与按长度分配（核心反证） |
| `stsd_28e2fc.c` | `entry_count == 1` 强制 + 类型白名单 |
| `trak_2aa140.dis` | `alloc(0xb8)` + 链表挂接（F2） |
| `stbl_stub_2c820c.c` | stbl 表集顺序解析（含 F3） |
| `list_append_2c1894.c` / `chunk_grow_2c11cc.c` / `rle_append_2c17b8.c` / `rle_expand_2c1290.c` | 分块表与 RLE 追加（容量检查） |
| `tbl_fill_2c1a0c.c` / `tbl_init_2c1504.c` / `track_create_2c2274.c` | 表/轨迹对象构造（容量 = 1000 的证据） |
| `boxhdr_2c5b28.c` / `read_at_292630.c` | 盒头读与带窗口的按偏移读（上界来源） |
| `mux_stco_writer_2de25c.c` / `chunk_off_u64_2c1fb8.c` | 上一轮误判的 `0x2de25c/0x2c1fb8` 是 **写入器**，非读取器 |
| `avcc_2af87c.c` / `parse_2ea088.c` / `tblfill_2c6500.c` | 大函数完整反编译留档 |
| `scan4cc_exact.py` / `fnmap.py` / `fde_ranges.txt` | 4CC 立即数精确扫描、VA→函数映射（来自 `.eh_frame` 11622 个 FDE） |

**复核命令**

```bash
cd final/a7m5-re/report/2026-11-10-root-vuln/mp4-tables/evidence
python3 verify_sites.py ../../../../../a7m5-qemu/runtime/original-usr/lib/libmpr.so
python3 scan4cc_exact.py ../../../../../a7m5-qemu/runtime/original-usr/lib/libmpr.so | grep co64
python3 fnmap.py 0x2c69e8 0x2c66f4 0x297468 0x2af87c
```

---

## 11. 空间与保留

- 本报告目录实占 **≈ 500 KB**（`du -sb` = 499,981 B），远低于 200 MB 上限；
  最大单文件 `fde_ranges.txt` 395 KB（可重建：`readelf --debug-dump=frames` + 正则）。
- 未在 `/tmp` 落任何材料；未复制固件/镜像/内存转储；未生成任何可刷写物。
- 文件系统可用字节：**264,485,130,240 B（≈ 246 GiB）**，与本任务新增量相比无压力，
  故未启用 `storage.json` 账本（未达 1 GiB 触发条件）。
- 原件 `libmpr.so` 全程只读，未产生副本；无进程/租约/socket 残留。
- 本任务无“必须保留的唯一失败现场”（未执行动态验证）。
