# A7M5 libmpr.so HEIF 栈越界写 — 动态几何验证（unicorn 指令级 harness）

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
  SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（AArch64 DYN，stripped）
- 工具：unicorn 2.1.4 + capstone 5.0.7 + pyelftools 0.33（`work/.venv`，Python 3.12）；
  反汇编用 `aarch64-linux-gnu-objdump`，stub 用 `aarch64-linux-gnu-as`。
- 日期：2026-11-10
- 本目录：`evidence/`（源码、stub、日志、JSON、内存 dump）、`work/.venv`（可重跑环境）

---

## 0. 结论（先行）

| # | 结论 | 证据层 |
|---|---|---|
| 1 | `0x33448c` 写循环的写入跨度 = **12 × count 字节**（相对 `a2`）：第 i 条 extent 的 `offset` 写在 `a2+4+12i`、`length` 在 `a2+8+12i`，`a2+12+12i .. a2+15+12i` 4 字节不写。**无任何容量检查**。 | 原指令 + 实测一致 |
| 2 | 调用方 `0x336f94` 的缓冲 `a2 = sp+0x58`、长度 `0x1cc`、canary `sp+0x228` ⇒ **canary 在 `a2+0x1d0`**。count=38 时跨度 456（`0x1c8`）不命中；**count=39 时跨度 468（`0x1d4`），第 39 条的 `length` 正好写在 `a2+0x1d0`，踩掉 canary 前 4 字节**。实测 count=39 的 canary 变成 `26 00 00 xx`。 | 原指令 + 实测 |
| 3 | count 来源用**真实 parser** 跑通：`0x331234`（含 `checkIref 0x32c6c8`、`0x32c5e4`）把文件 `iref/dimg` 的 **`reference_count`(BE u16) 原样返回**，`0x33448c` 只做 `& 0xffff`，**没有上限**。实测 refcount=`0x0027` → count=39、`0xffff` → 65535（写 786,420 字节）。 | 真实 parser + 实测 |
| 4 | extent 也走真实 parser 后，写到 canary 的 4 字节 = 文件 iloc 里第 38 项的 **extent length**（实测 `0xBB000026`）⇒ **踩 canary 的值是文件可控的**。 | 真实 parser + 实测 |
| 5 | 写方向是栈向上，而 buffer 所属帧的 `saved x29/x30` 在 `a2` **之下**（`0x336f94`：saved 在 `sp+0`，`a2=sp+0x58`）⇒ **本写原语碰不到它自己的返回地址**，第一个障碍就是 canary；`0x336f94` 的 epilogue 在 `0x33702c` 比对、`0x337040` 调 `__stack_chk_fail`。**"必须先过 canary" 是结构性结论**。 | 原指令 |
| 6 | 二级缓冲（`0x33a02c`：`a2=sp+0xb8`、`memset 0x27c`、canary `sp+0x338` ⇒ **偏移 `a2+0x280`**）在 `0x32a158` 输出循环下：每条记录写 `0x10+12×count` 字节，外层 **4 条记录步长 `0x98`**；实测命中阈值 **rec0=53、rec1=40、rec2=27、rec3=15**（最后一条记录 count≥15 踩 canary）。 | 原指令 + 实测 |
| 7 | 真机 / VM 未实测（见 §7）。 | — |

---

## 1. 证据分层（必读，避免把 harness 当整机结果）

- **层 A「原指令几何」**：对 `libmpr.so` 的静态反汇编，地址可查，与 harness 无关。
- **层 B「harness 实测」**：unicorn 把 ELF 的 `PT_LOAD` 按链接地址映射，**函数体指令原样执行**；
  外部依赖按下表替换。这是"真实指令 + stub 外部依赖"，**不是真机、不是完整解析链**。
- **层 C「真机/VM 实测」**：未执行（§7）。

### 1.1 每次 run 的替换点（JSON 的 `patches` 字段逐条记录）

| 地址 | 处理 | 哪些 run |
|---|---|---|
| `0x331234` getGridComponentNum | ① 替换为 `strh wzr,[x1]; movz w0,#count; ret`（A1）② **不替换**，用伪造 iref blob 跑真实 parser（A1b/A1c） | 见各表 |
| `0x3333a4` getExtent | ① 替换为写死 `offset=0x10000000+idx*0x10`、`len=0x20000000+idx` 的 stub（A1/A1b）② **不替换**，用伪造 iloc blob 跑真实 parser（A1c） | 见各表 |
| `0x333b0c` iloc item 数 | `mov w0,#1; ret`（返回值只影响 `a2+0x1c0` 尾部单 extent 写） | 全部 |
| `0x334358` slot 探针 | `cmp w1,#1; cset w0,hs; ret`（slot0 返回 0 = 有数据） | 全部 |
| `0x32b624` / `0x32b6b4` / `0x33502c` | `ret`（日志；被直接覆盖函数入口） | 全部 |
| PLT `0x8ee30` memset | 换成自写 AArch64 memset（真实清零） | 全部 |
| PLT `0x8ddb0` `__stack_chk_fail` | 换成 `brk #0x1234`，命中即停并记录 | 全部 |
| PLT `0x8f860` / `0x92ee0` lock/unlock | `ret` | 全部 |
| GOT `0x4275e8` `__stack_chk_guard` | 指向 harness 页，写入固定值 `0x1122334455667788` | 全部 |

**未替换**：`0x33448c` 整个函数体（含 `memset(a2,0,0x1cc)`、count 写入、extent 循环、尾部写、canary 自检）、
`0x32a158` 的循环片段、A1b/A1c 里的 `0x331234` / `0x32c6c8` / `0x32c5e4` / `0x3333a4` / `0x330058`。

### 1.2 harness 边界（明确不做的事）

- 没有运行 `0x336f94` / `0x33a02c` 的完整函数体（依赖太多：`0x33399c`、`0x32a158` 的完整对象、
  `g_finThreadFinished` 全局等）。因此 **`__stack_chk_fail` 在实际调用链里会不会被触发，由静态指令
  `0x33702c (ldr x0,[sp,#552]) / 0x337040 (bl 8ddb0)` 证明，不是 harness 证明的**。
- `a2` 指向的"调用方栈帧"是 harness 里的一块映射内存，canary 用哨兵 `de ad be ef ca fe ba be` 代替真值。

---

## 2. 层 A：原指令几何

### 2.1 `0x33448c`（getImageInfo）写循环

```asm
33448c  stp  x29,x30,[sp,#-192]!       ; 帧 0xc0，自身 canary 在其 sp+0xb8（在 a2 之下）
334544  add  x1, sp, #0x9e             ; *a1 输出（含 extent 索引起点）
33454c  bl   0x331234                  ; w0 = count  <- 文件 reference_count
334554  and  w25, w0, #0xffff          ; ★ 只截 16 位，无上限
334558  mov  x2, #0x1cc
334568  bl   memset                    ; memset(a2, 0, 0x1cc)
334684  str  w25, [x3], #4             ; a2+0 = count, x3 = a2+4
334688  ...                            ; 循环体：w1 = w4 + [sp,#158]; bl 0x3333a4(obj,w1,sp+0xa0)
334710  ldr  w0, [sp, #0xa0]           ; extent.offset
334718  str  w0, [x3]                  ; 写到 a2+4+12i
33471c  cmp  w25, w4
334720  ldr  w0, [sp, #0xa4]           ; extent.length
334724  add  x3, x3, #0xc
334728  stur w0, [x3, #-8]             ; 写到 a2+8+12i
33472c  b.hi 0x334688                  ; ★ 只比 count，不看容量
...
3347a8  ldr  x0,[sp,#168] ; str x0,[x20,#448]   ; 尾部单 extent 写 a2+0x1c0（8 字节）
```

- 第 i 条（i=0..count-1）：`offset` @ `a2+4+12i`，`length` @ `a2+8+12i`，中间 4 字节不写。
- **写入跨度 = `12×count`**（i=count-1 的 length 末字节在 `12×count-1`）。
- 顺带：count ≥ 38 时尾部 `a2+0x1c0` 那次 8 字节写会覆盖第 37 条（A1c 实测可见）。

### 2.2 调用方 `0x336f94` 的帧布局

```asm
336f94  sub  sp, sp, #0x230
336f98  stp  x29, x30, [sp]            ; saved LR 在 sp+0 —— 在 a2 之下，越界写碰不到
33704c  mov  x2,#0x1cc ; memset(x21=a2) ; 调用方传入的输出缓冲
337058  add  x23, sp, #0x58            ; a2 = sp+0x58
33706c  memset(x23,0,0x1cc)
337088  bl   0x33448c                  ; 只此一个调用者
33702c  ldr  x0, [sp, #552]            ; canary = sp+0x228
337040  bl   __stack_chk_fail@plt      ; 不等则 abort
```

⇒ **canary 相对 `a2` 的偏移 = 0x228 − 0x58 = 0x1d0**；`a2` 缓冲 0x1cc，`0x1cc..0x1cf` 是 4 字节空洞，
`0x1d0` 起就是 canary。**count ≥ 39 时 `12×count > 0x1d0`，第一个被踩的是 canary。**

### 2.3 调用链（capstone 扫全 `.text`，见 `evidence/logs/callers.stdout`）

```
0x33a02c (HEIF analyze)
  └─ 0x33a158 bl 0x32a158 (getFixInfo)        ; a2 = sp+0xb8（0x33a02c 帧内，0x27c）
       └─ 0x32a1fc / 0x32a94c bl 0x336f94     ; getAreaMultiList
            └─ 0x337088 bl 0x33448c           ; 唯一的调用者
0x331234 调用者：0x332484 / 0x33454c / 0x33656c
0x3333a4 调用者：0x333640 / 0x3341b0 / 0x33461c / 0x3346a0 / 0x33473c / 0x334a50 / 0x336b28
```

---

## 3. 层 B — A1：count / extent 都替换，只验证写循环几何

命令：`evidence/harness_a1.py --count <N> --slots 1`（`slots 4` 表示 4 个 slot 都进写循环）
原始日志：`evidence/logs/a1_sweep.stdout`、`logs/a1_summary.md`、`logs/a1_c<N>_slots<S>.json`

`a2 = 0x7000100000`，哨兵 canary `de ad be ef ca fe ba be` 写在 `a2+0x1d0`。

| count | slots | 写循环 store 数 | 写循环覆盖字节 | 写循环最高偏移(相对 a2) | 全部写入最高偏移 | 命中 canary(a2+0x1d0) | canary 事后 | `0x33448c` 返回 w0 |
|---|---|---|---|---|---|---|---|---|
| 1 (0x1) | 1 | 3 | 12 | 12 | 460 | 否 | `deadbeefcafebabe` | 0 |
| 9 (0x9) | 1 | 19 | 76 | 108 | 460 | 否 | `deadbeefcafebabe` | 0 |
| 10 (0xa) | 1 | 21 | 84 | 120 | 460 | 否 | `deadbeefcafebabe` | 0 |
| 12 (0xc) | 1 | 25 | 100 | 144 | 460 | 否 | `deadbeefcafebabe` | 0 |
| 38 (0x26) | 1 | 77 | 308 | 456 (0x1c8) | 460 | 否 | `deadbeefcafebabe` | 0 |
| **39 (0x27)** | 1 | 79 | 316 | **468 (0x1d4)** | 468 | **是** | `26000020 cafebabe` | 0 |
| 40 (0x28) | 1 | 81 | 324 | 480 | 480 | 是 | `26000020 cafebabe` | 0 |
| 256 (0x100) | 1 | 513 | 2052 | 3072 | 3072 | 是 | `26000020 cafebabe` | 0 |
| 65535 (0xffff) | 1 | 131071 | 524284 | 786420 | 786420 | 是 | `26000020 cafebabe` | 0 |
| 10 (0xa) | 4 | 21 | 84 | 120 | 460 | 否 | `deadbeefcafebabe` | 0 |
| 39 (0x27) | 4 | 79 | 316 | 468 | 468 | 是 | `26000020 cafebabe` | 0 |

说明：
- "全部写入最高偏移" 460 = `memset(a2,0,0x1cc)` 的末端；写循环本身进不了那么远（count 小的时候）。
- store 分布（`count=39`）：`0x334684`×1（写 count）、`0x334718`×39（offset）、`0x334728`×39（length）、
  `0x3347ac`×1（尾部单 extent）、memset trampoline×460 —— 与静态几何逐条对应。
- count=39 的 canary 首 4 字节 = `26 00 00 20` = `0x20000026` = 第 38 条的 `length`；后 4 字节仍是哨兵
  （第 39 条只写 8 字节：`a2+0x1cc` 的 offset 与 `a2+0x1d0` 的 length，`a2+0x1d4..` 属于下一条的 range，
  这次没有再写）。见 `evidence/dumps/a1_c39_stub.txt`：

```
70001001c0  10 00 00 10 01 00 00 20 00 00 00 00 60 02 00 10
70001001d0  26 00 00 20 ca fe ba be 11 11 11 11 11 11 11 11
             ^^^^^^^^^^^ canary 前 4 字节被 length 覆盖，后 4 字节未动
```

（`0x1c0` 那一行是尾部单 extent 写，`0x1cc` 的 `60 02 00 10` 是 i=38 的 offset=`0x10000260`。）

- `slots=4` 与 `slots=1` 结果相同：`0x33448c` 对每个 slot 都用同一个 `x20 = a2` 作写基址，
  第 2 条以后只是把同样的区域再写一遍。

---

## 4. 层 B — A1b：**真实 count parser**（只有 extent 仍是 stub）

`0x331234` 不替换，喂一个伪造的 iref blob（`iref` box + 一个 `dimg` 子 box），
`checkIref 0x32c6c8`、`0x32c5e4` 都是原指令。伪造对象只提供三个字段：
`obj+0x160 → iref`、`obj+0x198 = 0x7fffffff`（尺寸上限）。

iref blob（`evidence/` 里由 harness 生成，`obj=0x60200000`、`iref=0x60201000`）：

```
+0x00 BE u32 0x1c = iref box 总长          +0x10 "dimg"
+0x04 "iref"                                +0x14 BE u16 from_item_ID
+0x08 BE u32 0x00000000 (version/flags=0)   +0x16 BE u16 reference_count  ← 决定 count
+0x0c BE u32 0x10 = dimg 子 box 长          +0x18 BE u16 0（作为 extent 索引起点）
```

命令：`evidence/harness_a1.py --real-count --refcount 0x<hex>`
原始日志：`evidence/logs/a1b_sweep.stdout`、`logs/a1b_rc0x<hex>.json`

| iref `reference_count` | 循环看到的 count | 写循环最高偏移 | 覆盖字节 | 命中 canary | canary 事后 |
|---|---|---|---|---|---|
| 0x0001 | 1 | 460* | 460 | 否 | `deadbeefcafebabe` |
| 0x0009 | 9 | 460* | 460 | 否 | `deadbeefcafebabe` |
| 0x000a | 10 | 460* | 460 | 否 | `deadbeefcafebabe` |
| 0x0026 | 38 | 460* | 460 | 否 | `deadbeefcafebabe` |
| **0x0027** | **39** | **468** | 468 | **是** | `26000020 cafebabe` |
| 0x0028 | 40 | 480 | 476 | 是 | `26000020 cafebabe` |
| 0x0100 | 256 | 3072 | 2204 | 是 | `26000020 cafebabe` |
| 0xffff | 65535 | 786420 | 524436 | 是 | `26000020 cafebabe` |

\* 小 count 时"最高偏移"由 memset 的 0x1cc 末端决定，写循环本身最高只到 `12×count`。

**要点**：`reference_count` 是 16 位，**没有任何上限检查**；`0x331234` 的返回值经 `0x33448c`
的 `and w25,w0,#0xffff` 直接成为循环上界。0xffff 即 786,420 字节，远大于 0x1cc 缓冲。

---

## 5. 层 B — A1c：count **和** extent 都走真实 parser（写值 = 文件内容）

`0x3333a4` 也不替换：伪造 iloc blob（`checkIlocHeader 0x330058` 是原指令）：
header 16 字节（`version=1`、`offset_size=4`、`length_size=4`、`base_offset_size=0`、`index_size=0`、
`item_count` BE u16），后面每条 16 字节：`+0 BE u16 item_ID`、`+8 BE u32 extent offset`、`+12 BE u32 length`。

命令：`evidence/harness_a1.py --real-count --real-extent --refcount 0x27`
（count > ~200 时不适用：0x3333a4 是 O(count²) 线性查找）

| refcount | count | 最高偏移 | 命中 canary | canary 事后（=文件里的 extent length） | w0 |
|---|---|---|---|---|---|
| 0x26 | 38 | 460 | 否 | `deadbeefcafebabe` | 0 |
| **0x27** | **39** | **468** | **是** | **`26 00 00 bb` = `0xBB000026`**（第 38 项 length） | 0 |
| 0x28 | 40 | 480 | 是 | `26 00 00 bb` | 0 |
| 0x0100 | 256 | 3072 | 是 | `26 00 00 bb` | 0 |

`evidence/dumps/a1c_rc27_fullreal.txt` 的 canary 行（`0xAA..`/`0xBB..` 就是 iloc 里的值）：

```
70001001c0  01 00 00 aa 01 00 00 bb 00 00 00 00 26 00 00 aa
70001001d0  26 00 00 bb ca fe ba be ...
```

⇒ 踩 canary 的 4 字节完全来自文件（iloc extent length），不是 harness 常量。
（`0x1c0` 处 `01 00 00 aa / 01 00 00 bb` 是尾部单 extent 写，覆盖了第 37 条；
`0x1cc` 的 `26 00 00 aa` 是第 38 条的 offset。）

---

## 6. 层 B — A2：二级缓冲（`0x33a02c` 的 `a2 = sp+0xb8`）

布局（原指令）：`0x33a02c`：`sub sp,sp,#0x340`、`mov x2,#0x27c`、`mov x0,x23=sp+0xb8`、
`str x1,[sp,#824]`、epilogue `ldr x0,[sp,#824]` 比对 ⇒ **canary = `a2+0x280`**，缓冲 `0x27c`。

`0x32a158` 写这块缓冲：
```asm
32a30c  ldr  w0,[x26,#520]      ; count
32a314  str  w0,[x21,#4]        ; a2+4  = count
32a32c  str  w0,[x21,#8]        ; a2+8
32a334  str  w0,[x21,#12]       ; a2+0xc
32a344  cmp  w0,w11 ; b.ls      ; 循环：w11 < count
32a41c  str  x0,[x9,#16]        ; 8 字节，x9 = a2+0xc*i  ⇒ a2+0x10+12i
32a428  str  w0,[x9,#24]        ; 4 字节 ⇒ a2+0x18+12i
32a570  add  x25,x25,#1
32a574  add  x26,x26,#0x70
32a578  add  x27,x27,#0x88
32a57c  add  x21,x21,#0x98      ; ★ 外层 4 条记录，输出步长 0x98
32a580  cmp  x25,#4 ; b.ne 0x32a2c4
```

入口取 `0x32a30c`（循环前的字段装载），出口 `0x32a434`；日志 `0x32b624` 换 `ret`，
`count` 由伪造对象的 `+0x208` 提供（**count 来源是伪造字段，循环指令是原指令**）。

命令：`evidence/harness_a2.py --count <N> --record <0..3>`
原始日志：`evidence/logs/a2_sweep.stdout`、`logs/a2_rec<R>_c<N>.json`

| 记录 | 记录基址 | 安全上限 count | 首次命中 canary 的 count | 命中时最高偏移 |
|---|---|---|---|---|
| rec0 | a2+0x00 | 52 | **53** | 652 (0x28c) |
| rec1 | a2+0x98 | 39 | **40** | 652 |
| rec2 | a2+0x130 | 26 | **27** | 652 |
| rec3 | a2+0x1c8 | 14 | **15** | 652 |

单条记录写入跨度 = `0x98×record + 0x10 + 12×count`；`0x280` 是 canary ⇒
`12×count > 0x270 − 0x98×record` 时命中。实测边界与公式一致（rec0：52 → 640 = 恰好写到 `0x27f`）。

`evidence/dumps/a2_rec3_c15.txt`：canary 被写成 `b4 02 a5 a5 b8 02 a5 a5`（伪造对象里连续 12 字节的拷贝），
count=14 时最高偏移 640，canary 完好。

注意：A2 的 count 来自 `[x26+0x520]`（0x33a02c 内经 `0x329a88` 填充的 fixInfo 对象），
**这条数据流本轮没有动态验证**；本节只证明"该循环对 0x27c 缓冲没有容量检查，阈值如上"。

---

## 7. 未决项 / 失败与未执行记录

| 项 | 状态 | 说明 |
|---|---|---|
| 真机 / VM 实测（任务 B） | **未执行** | `final/a7m5-qemu` 的 harness 能 boot guest，但现有脚本没有"把构造的 `.HIF` 送进 guest 并驱动 `mpr::ReadStillImage`/`getRecordInfo` 或 PTP `getObjProperty`"的入口；要新写 guest 侧注入 + UI/PTP 触发，超出本轮预算。另：机器上已有 3 个 `qemu-system-aarch64` 进程（非本任务 owner），按约定不启动会争用实例租约的新 VM。**最远只到函数级 harness（层 B）**。 |
| `__stack_chk_fail` 实际触发 | 未实测 | harness 不跑 `0x336f94` 的 epilogue；结论来自 `0x33702c`/`0x337040` 的静态指令 |
| `0x32a158` 的 count 数据流（`0x329a88` → `[obj+0x208]`） | 未验证 | A2 用伪造字段；需要完整 metabox 解析 |
| `0x3333a4` 大 count 场景 | 未跑 | 该函数 O(count²)，只在 A1c 里跑到 256；A1/A1b 用 stub 覆盖到 0xffff |
| A1c 第一次尝试失败 | 已修 | 症状：`w0=1`、写循环一条没进。原因 1：伪造对象整体 `mem_write` 覆盖了 `+0x180` 的 iloc 指针（改为读改写）；原因 2：iref 的 `to_item_ID` 设成 2，`0x33448c` 用它当 extent 索引起点，导致 i=37 越界查找失败（改为 0）。两次失败输出仍留在 `logs/`（`a1c_rc27_real.json` 已覆盖为修好后的结果，中途失败记录见本节） |
| 786KB 越界写的下游后果 | 未实测 | 理论上会连写穿 `0x32a158`、`0x33a02c` 的帧，但 `0x336f94` 的 canary 检查先返回 |

---

## 8. 复现

```bash
cd final/a7m5-re/report/2026-11-10-root-vuln/dynamic/evidence
export TMPDIR=$PWD/../work/tmp           # 工程内临时目录，不用 /tmp
../work/.venv/bin/python sweep_a1.py     # §3 表
../work/.venv/bin/python sweep_a1b.py    # §4 表（真实 count parser）
../work/.venv/bin/python sweep_a2.py     # §6 表
../work/.venv/bin/python harness_a1.py --count 0 --real-count --real-extent --refcount 0x27 --json /dev/null
../work/.venv/bin/python harness_a1.py --count 39 --json /dev/null
../work/.venv/bin/python harness_a2.py  --count 15 --record 3
../work/.venv/bin/python dump_evidence.py
../work/.venv/bin/python callers.py
```

环境重建（如 `work/.venv` 被回收）：

```bash
cd final/a7m5-re/report/2026-11-10-root-vuln/dynamic/work
uv venv --python 3.12 .venv
uv pip install --python .venv/bin/python unicorn==2.1.4 pyelftools==0.33 capstone==5.0.9
```

关键文件：`evidence/harness_a1.py`（A1/A1b/A1c）、`evidence/harness_a2.py`、`evidence/uc_common.py`、
`evidence/stubs/*.s`（AArch64 stub 源码 + 汇编产物）、`evidence/dis_33448c_body.txt`、
`evidence/dis_32a158_body.txt`、`evidence/dis_331234_dimg.txt`、`evidence/logs/`、`evidence/dumps/`。

---

## 9. 存储与清理

- 本目录实测占用见 `storage.json`（约 68 MiB，主要是 `work/.venv`），远低于 200 MiB 上限；未产生 VM 磁盘。
- 已回收：`work/uvcache`（uv 下载缓存）、`work/tmp`（空）。
- 保留：`work/.venv`（可重跑环境，按 §8 一条命令可重建，回收条件见 `storage.json`）。
- 未触碰：`final/a7m5-qemu/runtime/`（只读引用 `original-usr/lib/libmpr.so`）、其他 owner 的 QEMU 实例。
