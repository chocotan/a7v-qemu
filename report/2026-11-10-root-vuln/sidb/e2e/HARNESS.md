# SIDB 写原语 unicorn 指令级端到端验证（A7M5 / libmpr.so）

日期：2026-11-10  
目标库：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（本次运行前复核一致）  
方式：**主机上的指令级 harness**（unicorn 2.1.4 ARM64），libmpr 按链接地址映射、函数体原指令执行；
未启动 VM、未接真机、未改固件原件，未用 `/tmp`（全程 `TMPDIR=./work`）。  
产物：`gen_db.py`（DB 生成器）、`harness.py`（两层执行）、`logs/*.json`（逐次结果）、`work/stubs/*.s|.bin`（桩源码与字节码）。  
总占用 = 676 KiB（无 10 MiB 镜像落盘；DB 每次在内存里生成）。

---

## 0. 结论

| 项 | 结果 |
|---|---|
| **B1（核心）** | **成立**。`sidb::CreateStringRecord 0x1f2248` 原指令执行完毕，返回 0；写地址 = `gp_db + 0x10000 + (u32)(idx×recsize)`，**实测逐字节等于预期**（8 组配置含 32 位回绕），写入足迹 35 次写事件 / 40 个字节，内容 = 路径字符串，NUL 与 `+0/+4/+8` 结构头位置全部正确 |
| **B1 命中 `.got.plt`** | **成立**。`gp_db[1] + 0x61de8000`（LAYOUT M1 实测 delta）处伪造 libmpr GOT 区，3 组配置分别把足迹精确落到 `+0x428fe8`（`.got.plt` 起点）、`+0x429000`（首个 JUMP_SLOT）、`+0x42be70`（`__strncpy_chk` 的 .rela.plt 槽），**首字节 = 哨兵 0x5A 被 RMW 成 0x51**，证明"只改低 4 位类型字段"的原地改写也在真实发生 |
| **B1.5（链路最后一跳）** | **成立**。从 `sub_1f2a78 0x1f2a78`（`sidb::Update` 的 4 个调用点用的那个封装）起跑：真实 `strnlen`/`strncpy`/`sidb::SearchStringRecord` → 真实 `CreateStringRecord` → 同一写、同一地址 |
| **B2（链路头）** | **`sidb::Load 0x20e65c` 全程通过**：`Fsys_*` 桩成"卡上有这份 10 MiB DATABASE.BIN"后，magic → 4 个头部校验和 → 15 个位图分块校验和 → 位图统计 → 记录遍历（含 `0x20ea64 mul w0,w22,w0`）→ 返回 0，`g_dbStatus=3`（与 LAYOUT 记录的 `dbStatus==3` 一致）。**最远到达 `0x20f064`（Load 返回点）**，Load 本身不调用 `CreateStringRecord`，该跳由 B1.5 单独闭合 |
| **负对照** | 3 个：改 magic / 改头校验和覆盖区 / 改位图分块 —— 全部返回 `0x406`，且命中点精确停在对应关卡（2/9、3/9、4/9），说明"接受"确由文件自证的校验和把关，不是桩放水 |
| **未做** | 未跑 `mpr::RepairM4Inconsistencies 0xd8694` 完整 repair 链（第 4 跳要求卡上有真实可解析 MP4，见 LAYOUT M3）；未做武器化（写什么值到哪个槽）；未做真机/VM 对照 |

---

## 1. 内存布局（本次 harness 自定）

| 区域 | 地址 | 说明 |
|---|---|---|
| libmpr `.text/.rodata` | 0x0（链接地址） | 两个 PT_LOAD 原样映射；`.rela.dyn`/`.rela.plt` 共 **7781** 条按 ld.so 规则落地 |
| `gp_db` 数组 | 0x506040 | `.bss`；GOT `0x4275e0` 由 `R_AARCH64_GLOB_DAT` 指向它（原指令 `1f2294: adrp x0,0x427000; ldr x0,[x0,#0x5e0]`） |
| **`gp_db[1]` 媒体池** | **0x1_0000_0000**（页对齐） | 10 MiB（`0xa00000`），写入 = 构造的 DATABASE.BIN 全文 |
| `gp_onmem[1]` | 0x6A000000 | 0x40000（真机 `malloc(0x3aa00)`） |
| **伪 libmpr 基址** | `gp_db[1] + 0x61DE8000` | LAYOUT M1 实测 delta（12 样本中 10 例） |
| 伪 `.got.plt` | `伪基址 + 0x428FE8` | = `gp_db[1] + 0x62210FE8`，预填哨兵 0x5A |
| 桩代码页 | 0x60000000 | RWX；`brk` 陷阱在 `__stack_chk_fail` 槽 |
| 栈 | 0x7000000000 | 

`__stack_chk_guard`：GOT `0x4275e8` → 0x60100000，值 `0x1122334455667788`（`CalcChecksum`/`sub_1f2a78` 都读它，读法与真机一致）。

---

## 2. A. DATABASE.BIN 构造参数

`gen_db.py --selftest` 自检通过。magic 与 `.rodata@0x377484`（`_ZN4sidb7g_magicE`）**逐字节相同**：

```
.rodata@0x377484: 9c0cdd8b900254017f91efcaebe3df05
gen_db.MAGIC    : 9c0cdd8b900254017f91efcaebe3df05   match: True
```

| 偏移 | 字段 | 本次取值 | 校验点（原指令） |
|---|---|---|---|
| 0x00 | 16 B magic | `9c0cdd8b…df05` | `0x20ec58 memcmp(v29, g_magic, 0x10)` |
| 0x28 | u16 version | 1 | `0x20ec40 ldrh w25,[x19,#40]; cmp w25,#1` |
| 0x2c | u32 file size | 0xa00000 | `0x20ec00 ldrsw x0,[x19,#44]; cmp x0,x3(=已读字节)` |
| 0x30 | u32 **recsize** | **每次 sweep 变**（见 §3） | 不校验；参与 `0x1f23d0 mul w0,w24,w0` |
| 0x34 | u32 payloadsize | 0x90 | 不校验；记录校验和跨度 / 落点 `T+0x90` |
| 0x38 | u32 string 块大小 | 0x95 | 不校验；决定 `v2 = min(len, 0x94)`（`__strncpy_chk` 声明对象大小 0x94） |
| 0x3c | u32 binary 块大小 | 0x1000 | 不校验 |
| 0x44 | u32 **count** | 2 或 3 | 不校验；`FindNextIndex` 的扫描上界 = `idx` 的界 |
| 0x4000 | 位图 15360 bit | bit0=1（R1/R2/R4..R8）、bit0+bit1=1（R3/R8） | `0x20ea50` 无上界读 |
| 0x7c00+4i | 15 个分块校验和 | 回填 | `0x20ed3c..0x20ed74` |
| 0x7c44 | u32 hint | 0 | `0x1f2300 ldr w1,[x0,#0x3c44]`（= v11+0x7c44） |
| 0x3ffc/0x7ffc/0xbffc/0xfffc | 4 个头部校验和 | 回填 | `0x20ec70 / 0x20ec80 / 0x20ec94 / 0x20ecb0` |
| 0x10000 | 记录 0：type-2 | `+0`=0x02、`+4`=0xffffffff、`+8`=0x003d（`(30<<1)|1`）、`+10`=`/PRIVATE/M4ROOT/CLIP/C0001.MP4` | `0x10000+0*recsize` 恒不随 recsize 变 |

**校验算法（`sidb::CalcChecksum 0x1ead70` 原指令语义）**

- 64 位小端字累加；`len&7` 的尾巴拼成一个字、其余补 0；64 位回绕；
- 落盘值：头部/分块 = `sum % 0xfffffffb`（`0x20ecc8 mov w1,#0xfffffffb` + `udiv/msub`，即 ×4294967291），
  记录体 = `sum % 0xfff1`（`0x1f245c mov x2,#0xfff1`）。
- **交叉验证**：本生成器的 Python 实现所回填的 19 个校验和，被 libmpr **真实 `CalcChecksum`** 在 B2 里全部验证通过（L1 命中 `0x20ed78` 校验全通过分支）；负对照 L2/L3/L4 证明这三个关卡任一被破坏即 `0x406`。

---

## 3. B1 结果表（直接调用 `sidb::CreateStringRecord 0x1f2248`）

写入公式（原指令）：`T = gp_db[1] + 0x10000 + (u32)(idx × recsize)`，`idx = FindNextIndex(count, hint, bitmap)`。
`mul w0, w24, w0` @ `0x1f23d0` 是 **32 位乘法**，`add x27, x0, x1` 把它零扩展后加到池基址。

| 配置 | recsize | count/位图 | idx | raw `idx×recsize` | `(u32)` | 预期 T（相对池） | 实测 T | 返回 | 逐字节比对 | 命中伪 libmpr 偏移 |
|---|---|---|---|---|---|---|---|---|---|---|
| R1_inpool | 0x20000 | 2 / bit0 | 1 | 0x20000 | 0x20000 | `+0x30000` | `0x1_0003_0000` | 0 | **一致** | —（池内） |
| R2_64k_probe | 0x7fff0000 | 2 / bit0 | 1 | 0x7fff0000 | 0x7fff0000 | `+0x80000000` | `0x1_8000_0000` | 0 | **一致** | — |
| R3_idx2_probe | 0x30000000 | 3 / bit0,1 | **2** | 0x60000000 | 0x60000000 | `+0x60010000` | `0x1_6001_0000` | 0 | **一致** | — |
| **R4_gotplt_start** | 0x62200fe8 | 2 / bit0 | 1 | 0x62200fe8 | 0x62200fe8 | `+0x62210fe8` | `0x1_6221_0fe8` | 0 | **一致** | **`.got.plt +0x0` = +0x428fe8** |
| R5_gotplt_jumpslot | 0x62201000 | 2 / bit0 | 1 | 0x62201000 | 0x62201000 | `+0x62211000` | `0x1_6221_1000` | 0 | **一致** | +0x429000（`.got.plt` 首个 JUMP_SLOT：`.rela.plt` 2406 条里 `r_offset` 最小值就是它，符号 `_ZStmiIN4sidb9FlushInfoE…`） |
| **R6_got_strncpy_chk_slot** | 0x62203e70 | 2 / bit0 | 1 | 0x62203e70 | 0x62203e70 | `+0x62213e70` | `0x1_6221_3e70` | 0 | **一致** | **+0x42be70 = `__strncpy_chk` 的 .rela.plt 槽** |
| R7_via_1f2a78 | 0x20000 | 2 / bit0 | 1 | 0x20000 | 0x20000 | `+0x30000` | `0x1_0003_0000` | 0 | **一致** | —（入口改为 `sub_1f2a78`） |
| **R8_u32_wrap** | 0x80000001 | 3 / bit0,1 | 2 | **0x100000002** | **0x2** | `+0x10002` | `0x1_0001_0002` | 0 | **一致** | —（32 位回绕证明） |

- 期望值不是"照着实测反推"：`gen_db.find_next_index()` 是 `0x1e9cd0` 的等价模型，`T` 由公式算出，**再**与 unicorn 的写钩子地址比对。
- 8/8 返回 `w0=0`（成功）、`pc == SENTINEL`（正常 `ret`）、**40 字节足迹逐字节等于预期**（`expected_bytes_match = true`，diff 列表为空）。
- R8 是最直接的漏洞本质证据：源文件里 `recsize=0x80000001`、`count=3`，64 位乘积 0x100000002 被 `mul w` 截成 **0x2**，于是写落回 `+0x10002`——与"记录体在同一池内"完全解耦。

### 3.1 写入足迹（R1，池内 `+0x30000`）

```
100030000  01 00 00 00 ff ff ff ff 3d 00 2f 50 52 49 56 41   ........=./PRIVA
100030010  54 45 2f 4d 34 52 4f 4f 54 2f 43 4c 49 50 2f 43   TE/M4ROOT/CLIP/C
100030020  30 30 30 31 2e 4d 50 34 00 00 00 00 00 00 00 00   0001.MP4........
```
| 偏移 | 内容 | 产生指令 |
|---|---|---|
| `+0` | `01` = `(*T & 0xf0) | 1`（type=string） | `0x1f23e0 strb` |
| `+4..+7` | `ffffffff`（next = 链表尾） | `0x1f243c str w0,[x27,#4]` |
| `+8..+9` | `3d 00` = `1 | (30<<1)`（存在位+长度） | `0x1f2414 strh w0,[x27,#8]` |
| `+10..+39` | 路径 30 字节 | `0x1f23fc bl __strncpy_chk` |
| `+40` | `00` NUL 终止 | `0x1f2408 strb wzr` |
| `+0x90` | `c1 df` = `CalcChecksum(rec,0x90) % 0xfff1` = **0xdfc1** | `0x1f2474 strh w1,[x4]` |

写事件统计：**35 次写 / 35 个不同偏移 / 探针页 40 个字节被改**（1+4+2+31+2 = 40，完全自洽）。
7 个关键指令命中全为 True：`0x1f23d0`(mul)、`0x1f23d8`(类型 RMW)、`0x1f23fc`(`__strncpy_chk`)、
`0x1f2408`(NUL)、`0x1f2414`(长度)、`0x1f243c`(next)、`0x1f2474`(记录校验和)。

### 3.2 与伪 libmpr `.got.plt` 的关系（R4）

哨兵页 0x5A → 写后：
```
162210fe8  51 5a 5a 5a ff ff ff ff 3d 00 2f 50 52 49 56 41   QZZZ....=./PRIVA
162210ff8  54 45 2f 4d 34 52 4f 4f 54 2f 43 4c 49 50 2f 43   TE/M4ROOT/CLIP/C
162211008  30 30 30 31 2e 4d 50 34 00 5a 5a 5a 5a 5a 5a 5a   0001.MP4.ZZZZZZZ
```
- `+0`：`0x5A → 0x51`（**只改低 4 位**，高 4 位保留 ⇒ 原地 RMW，攻击者不必知道原值高位）；
- `+4..+7`：被无条件写成 `ffffffff`；
- `+8..+9`、`+10..+39`：长度字节 + 路径字符串，**NUL 终止后不再写**；
- `+0x90`：记录校验和。

⇒ **"内容 = 卡上 DB 里的路径字符串，落点 = 池基址 + 32 位回绕偏移"** 这一原语在指令级成立；
落点到 libmpr `.got.plt` 的偏移（`0x62210fe8`）**小于 2^32**，因此在回绕窗口内可达。

---

## 4. B2 结果表（`sidb::Load 0x20e65c`）

`Fsys_*` 全部桩成"卡上有 `E:/PRIVATE/DATABASE/DATABASE.BIN` 且内容 = 我们构造的 10 MiB"。
`mpr::msidconv` 表按真机形态预置（slot0 = 伪媒体 `0x7f4d0001`，slot1..3 空闲 `0xffffffff`），
使 `msidconv::Set` 能分到 slot1、`GetSlotID(1) = 1`（LAYOUT M2 的"卡恒为 index 1"）。

| 用例 | 变更 | 返回 w0 | 命中关卡 | 执行块数 | `g_dbStatus` | 结论 |
|---|---|---|---|---|---|---|
| **L1_load_ok** | 无（合法 DB） | **0** | **9/9** | 90112 | **3** | 文件被完整接受；1 次 `Fsys_Read` 读满 0xa00000 |
| L2_neg_magic | magic 第 4 字节取反 | **0x406** | 2/9 | 956 | 0 | 停在 `0x20ec58 memcmp` 后 |
| L3_neg_hdrck | 改 `0x200`（在 `chk0` 覆盖区） | 0x406 | 3/9 | 13623 | 0 | 停在 `0x20ec70` 校验和比较 |
| L4_neg_chunk0 | 改 `0x4001`（位图） | 0x406 | 4/9 | 13890 | 0 | 停在 `0x20ed2c` 分块校验和循环 |

（失败路径 `0x20e960` 会把 `g_dbStatus` 清 0，故负对照的状态位是 0，不是 1。）

L1 命中顺序（原指令）：
```
0x20ec58 memcmp(magic,16)
0x20ec70 CalcChecksum(hdr,0x3ffc)
0x20ed2c 位图 15 分块校验和循环
0x20ed78 全部校验通过 -> gp_onmem memset(0x3aa00)
0x20edd0 位图统计 -> g_usedRecordNum
0x20ea3c 记录遍历循环头        (count=2, bit0=1)
0x20ea5c recsize = hdr[0x30]
0x20ea64 mul w0, w22, w0      ← 与 CreateStringRecord 同一个 32 位乘法
0x20f064 Load 返回
```
`db_image_rec0_slot` 读回 = `02 00 00 00 ff ff ff ff 3d 00 /PRIVATE/…C0001.MP4`，与生成器写入完全一致。

**最远到达点 = `0x20f064`（Load 正常返回，`w0=0`）。** Load 的函数体里没有 `CreateStringRecord`
调用（调用方是 repair 链的 `sidb::Update 0x210f00` → 4 处 `sub_1f2a78`），
因此"十跳的最后一跳"不在 Load 内；本目录用 **B1.5（R7）** 从 `sub_1f2a78` 起跑单独闭合：
真实 `SearchStringRecord` 判未命中 → 真实 `CreateStringRecord` → 同一写、同一地址（`+0x30000`，逐字节一致）。

---

## 5. Stub 清单（分层记录：哪些是原指令，哪些是替换边界）

替换通过 **改 GOT 槽**（等同 ld.so 的活）+ **改内部函数入口首条指令** 两种方式实现；
未定义符号的 GOT 槽保持 0 的话，第一次 `bl` 就会跳到 0 并立刻暴露，所以下表是完整清单。

### 5.1 全库级别（两个层都用）

| 目标 | 位置 | 替换行为 | 理由 |
|---|---|---|---|
| `.rela.dyn`/`.rela.plt` 7781 条 | — | **不替换**：`R_AARCH64_RELATIVE → base+addend`，`GLOB_DAT/JUMP_SLOT → 符号 st_value`（未定义则 0） | 让**所有内部 `bl @plt` 解析到真实函数**（`CalcChecksum`/`FindNextIndex`/`SetBitmap`/`sidbhash::*`/`msidconv::*` 全部原指令） |

### 5.2 外部依赖（libc / libstdc++，B1 用到的全部）

| GOT 槽 | 符号 | 桩行为 |
|---|---|---|
| 0x42be70 | `__strncpy_chk` | 带 `n > destlen → brk` 检查的 strncpy（0x94 语义），拷贝+NUL 补齐 |
| 0x42d4b0 | `strnlen` | 逐字节，带上限 |
| 0x42b530 | `strncpy` | 逐字节 + 补 0（`sub_1f2a78` 用） |
| 0x42a068 | `memcmp` | **真实逐字节比较**（不恒 0，所以 magic 检验是真的） |
| 0x42a2e8 | `memset` | 8 字节块 + 尾字节 |
| 0x429aa8 | `__stack_chk_fail` | `brk #0x1234`（陷阱，一旦命中就在日志里留下 PC） |
| 0x42c8e8 / 0x42b418 / 0x429028 | `malloc` / `_Znwm` / `_Znam` | 0x63000000 上的 bump 分配（整块预清零） |
| 0x42a560 / 0x42a2a0 | `realloc` / `free` | `ret 0`（本次只用 1 个 hash 槽，不会走到扩容） |
| — | `__stack_chk_guard` GOT 0x4275e8 | 指向 0x60100000，值 `0x1122334455667788` |

### 5.3 内部但与本链无关的重函数（B1 与 B2 都改入口）

| 地址 | 符号 | 替换行为 | 理由 |
|---|---|---|---|
| 0x1f0250 | `sidb::SetFlushAreaHeader` | `ret` | 只往 `g_flushArea_set` 的 `std::set` 插节点，依赖 libstdc++ 红黑树（`_Rb_tree_insert_and_rebalance`），与写几何无关 |
| 0x1f18c4 | `sidb::SetFlushArea` | `ret` | 同上 |

### 5.4 仅 B2 追加

| 目标 | 替换行为 | 理由 |
|---|---|---|
| `Fsys_FindFirst` | `return 0` | "卡上有 DATABASE.BIN" |
| `Fsys_Open` | `handle = 0x7f01; return 0` | 同上 |
| `Fsys_Close` | `return 0` | 同上 |
| `Fsys_Seek` | `pos = off; return 0` | 同上 |
| `Fsys_Read` | **Python 侧实现**：从 `CARD`（0x2_0000_0000，= 构造的 DB 全文）按 `pos` 拷贝，返回实际字节数 | 10 MiB 逐字节在 uc 里太慢；语义与真机一致（L1 记录 `fsys_read_calls=1, pos=0xa00000`） |
| 403 个未定义符号（共 379 个不同名字，含重复槽；`BIO_*`、`ASN1_*`、`strlen`、`std::string::*`、`pthread_*`…） | 统一 `ret 0` | Load 只把它们当"路径拼装/日志/锁"用，路径内容不影响被验证的记录遍历；逐条已列在 `logs/b2_L1_load_ok.json → stubs_bound` |
| 0x1e8a70 | `ret` | 日志/事件发射（`vsnprintf` 系），与状态无关 |
| 0x1f3a68 | `ret` | `flushArea` 收尾（销毁 `std::set`） |

### 5.5 原指令（未被替换）清单

`sidb::CreateStringRecord 0x1f2248` 全函数、`sidb::Load 0x20e65c` 全函数、
`headerStructure::FindNextIndex 0x1e9cd0`、`headerStructure::SetBitmap 0x1e9cb0`、
`sidb::CalcChecksum 0x1ead70`、`sidbhash::string_hash 0x1e9b04`、`sidbhash::regist 0x1e9a34`、
`sub_1f2a78`、`sidb::SearchStringRecord`、`sidb::RestorateBinaryRecord`、
`mpr::msidconv::Set 0xaf8bc`、`mpr::msidconv::GetSlotID 0xafe84`。

---

## 6. 诚实边界（未做 / 未证）

1. **不是真机**：本 harness 是主机上的指令级执行，`gp_db` 池地址、伪 libmpr 基址（`+0x61de8000`）都是本次选定的，
   `+0x61de8000` 取自 LAYOUT 对 12 个 RAM 保全样本的实测中位数（10/12），不是本次从运行时读到的。
   真机上仍存在 ~40 MiB 离散方差，需 infoleak 或"崩一次重试"。
2. **B2 未到 `CreateStringRecord`**：Load 不调用它；要跑 `mpr::RepairM4Inconsistencies 0xd8694` 的完整十跳，
   LAYOUT M3 第 4 跳要求卡上有一份真实、可解析（含 NRT meta）的 MP4，本次未提供。
   B1.5 只闭合了 `sub_1f2a78 → SearchStringRecord → CreateStringRecord` 这最后两跳。
3. **写内容约束未解除**：写入内容是路径字节（≤148 B，无 NUL），因此"把完整 AArch64 指针写进 GOT 槽"仍不成立；
   本目录只证明了**落点可控（含 32 位回绕）+ 内容可控（文件名）+ 低 4 位 RMW**，
   没有证明"写什么值能拿到控制流"。
4. **未做多分块写**：本次 `len=30 < 0x94`，`CreateStringRecord` 只跑 1 轮（1 次 `FindNextIndex`、1 次写）。
   长度 > 0x94 时会按 0x94 分块、每块各自 `FindNextIndex`（各自独立的 `mul w` 回绕），本次未覆盖。
5. **负对照只覆盖 3 个关卡**：magic / `chk0` / 位图分块 0；其余 16 个校验和只做了"通过"方向。
6. **`__strncpy_chk` 是桩**：真 libc 的 `__chk` 语义（`n > destlen → abort`）已照实现，但"声明对象大小 0x94
   与 `dst` 可能落在池外无关"这一结论仍来自静态阅读 + 本 harness 的地址观察，不是真 libc 的行为。

---

## 7. 复现

```bash
cd final/a7m5-re/report/2026-11-10-root-vuln/sidb/e2e
export TMPDIR=$PWD/work
PY=../dynamic/work/.venv/bin/python          # unicorn 2.1.4 / pyelftools 0.33 / capstone 5.0.9

$PY gen_db.py --selftest                     # 生成器自检（含 FindNextIndex 等价模型）
$PY harness.py --all                         # B1 八组 + B2 四组，结果写 logs/*.json
$PY harness.py --only R4_gotplt_start        # 单组
```

`harness.py` 运行时会用 `aarch64-linux-gnu-as` 把 `work/stubs/*.s` 汇编成桩字节码（`.bin` 已落盘，可离线查看）。

| 文件 | 说明 |
|---|---|
| `gen_db.py` | DATABASE.BIN 生成器 + `CalcChecksum`/`FindNextIndex` 等价实现 + 自检 |
| `harness.py` | ELF 映射 / 重定位落地 / 桩 / B1 / B2 |
| `logs/b1_*.json` | 每组：预期 vs 实测写地址、写事件全表、目标前后 dump、命中 PC、桩绑定表 |
| `logs/b2_*.json` | 每组的关卡命中、返回码、`g_dbStatus`、`Fsys_Read` 统计、桩绑定表 |
| `logs/run_all.stdout` | `--all` 的控制台输出原文 |
| `work/stubs/*.s/.o/.bin` | 桩源码 / 汇编产物 / 原始字节码 |
