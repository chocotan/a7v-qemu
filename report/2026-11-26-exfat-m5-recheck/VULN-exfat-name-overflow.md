# Sony ILCE-7M5 固件 exFAT 文件名溢出：伪造文件大小

**类型**: 堆/栈越界写（CWE-787 / CWE-121，取决于调用路径），导致文件系统向应用层报告伪造的文件大小
**组件**: `libInfraFsys.so` — `PFENT_EXFAT_LoadFileNameFromBuf`
**受影响固件**: ILCE-7M5 `35020_04.2026041302`
**触发**: SD 卡上放置特制 exFAT 目录项；相机扫描该卡时触发，无需用户交互
**已确认影响**: 相机内"复制"操作可被诱导为无限循环并持续向目标介质写入缓冲区残留（§5.3）。**无代码执行路径。**
**与 A7C II 的关系**: 同一根因在 ILCE-7CM2 上可达 root 代码执行（名称缓冲位于栈、无 canary、非 PIE）；A7M5 的名称缓冲位置、栈保护与 PIE 均不同，该利用链不可迁移。

---

## 1. 摘要

exFAT 用若干 32 字节目录项描述一个文件，文件名由多条 `0xC1`（File Name Entry）拼接，每条贡献 15 个 UTF-16 字符。条目数由 `0x85` 主项的单字节 `SecondaryEntriesCount` 决定，规范建议名称不超过 255 字符，但该字段攻击者可自由设置。

`PFENT_EXFAT_LoadFileNameFromBuf` 把每条 `0xC1` 的 15 个字符追加到 PFENT 结构的名称区，**不检查总长度**。18 条 `0xC1` 写入 270 字符（542 字节），越过 256 字符（512 字节）的名称区，覆盖 PFENT 后续 30 字节。

被覆盖的三个字段是 flags、**文件大小 `DataLength`**、时间戳——没有指针。`DoFindEntry` 带着被篡改的 PFENT 正常返回，伪造的 `DataLength` 经 `PFFILE_GetStat` → `Fsys_Stat` 导出 API **无校验地到达应用层**。应用层据此认为文件比实际大。

## 2. 根因

### 2.1 写入函数

`libInfraFsys.so` `0x977fc`：

```
9780c: mov  w19, #0
97810: ldrh w0, [x20, w19, sxtw #1]     ; a0[v1]
97814: cbnz w0, 9783c                   ; 非 NUL → 继续
9783c: add  w19, w19, #1
97840: and  w19, w19, #0xff             ; ★ v1 = (v1+1) mod 256
97818: add  x0, x20, w19, uxtb #1       ; dst = a0 + (u8)v1
9781c: add  w19, w19, #0xf              ; v1 += 15
97824: mov  x2, #0x1e ; bl pf_memcpy    ; 固定写 30 字节
9782c: strh wzr, [x20, w19, sxtw #1]    ; a0[v1+15] = 0
```

写入语义的三个要点：

- **起点 = 缓冲内第一个 NUL 的位置**，不是线性尾部。攻击者在名称里埋 NUL 可把后续条目重定向到 0–255 任意起点。
- 单条固定跨 30 字节。
- 终止符索引用带符号扩展，可到达位置 270；扫描索引用 8 位回绕。

### 2.2 PFENT 布局与溢出区

`DoFindEntry`（`0x99730`）的初始化给出字段语义：

| 偏移 | 类型 | 含义 |
|---|---|---|
| `+0x000` | `uint16_t[256]` | 名称 |
| `+0x200` | `uint16_t[]` | 校验和 |
| `+0x208` | `uint32_t` | flags（`0x995ac` 只测 bit 4） |
| `+0x210` | `uint64_t` | **`DataLength` — 文件大小** |
| `+0x21C` | `uint16_t` | 时间戳 |
| `+0x248` | `uint64_t` | FirstCluster |
| `+0x520` | — | 结构结束 |

18 条 `0xC1` 时第 18 条从名称区 `short[255]` 起写 `short[255..269]` = `PFENT+0x1FE..+0x21B`，终止符落 `+0x21C`：

```
PFENT+0x208  flags       ← 第 18 条字符 5..8     可控
PFENT+0x210  DataLength  ← 第 18 条字符 9..12    可控（64 位）
PFENT+0x21C  时间戳      ← NUL                   固定为 0
```

溢出区三个字段的全部读者（40 余个函数）均按数值使用，**无一解引用**。

### 2.3 溢出后正常返回

`DoFindEntry` 成功路径 `0x99568..0x995cc`：

```
99570: cmp  [x19+0x26a], [x23]              ; 校验和 — 攻击者可算对
995a0: bl   PFENT_EXFAT_compareEntryName    ; 名称匹配 — 攻击者控制
995a8: ldr  w1, [x19, #0x208] ; tbz #4      ; 污染的 flags，只测一位
995cc: b    0x99360                         ; 正常返回
```

## 3. 触发条件

1. 构造 exFAT 卡，根目录下放一个条目集：`0x85` 主项（`SecondaryEntriesCount = 19`）+ `0xC0` 流扩展项 + 18 条 `0xC1`。
2. 第 18 条 `0xC1` 的字符 5..8 填合法 flags（bit 4 按需），字符 9..12 填目标 `DataLength`。
3. `SetChecksum`（`0x85` 项 bytes 2–3）与 `NameHash`（`0xC0` 项 bytes 4–5）按规范计算——校验和错误则条目集被静默忽略。
4. 使用标准 upcase 表（PrFILE 挂载时校验，`0xE619D30D`）；自定义恒等表会导致挂载失败。
5. 插卡开机。相机扫描目录时触发。

`DataLength` 经 upcase 表变换后写入，需选取在标准表中映射到自身的码位（ASCII 大写字母、部分标点满足）。

## 4. 伪造大小的传播

```
DoFindEntry 返回 (PFENT+0x210 = 攻击者控制的 64 位值)
  → PFFILE_GetStat 0x805b8:
       ldr x2, [x0, #0x210] ; str x2, [x1]      ; → st_size，无校验
  ← PFFILE_fstat 0x82a18 ← pf2_fpstat ← PrFILE_fstat
  ← Fsys_Stat 0x3813c（导出 API）                ; 路径解析 + 拷结果，无大小校验
  → 应用层
```

`libmpr.so` 有 44 处 `Fsys_Stat` 调用。本轮审查了其中 41 处 `Fsys_Read` 的长度来源，4 处位于调过 `Fsys_Stat` 的函数内：

| 消费者 | `st_size` 用法 | 结论 |
|---|---|---|
| `mpr::file::ExtractNrtFile` | 未用作长度；`memcpy` 长度来自 NRT 头，另有 2 MB 钳制 | 干净 |
| `mpr::GetFileSize` → `ClipStatusMovie` | 64 位原样返回，用于状态比较 | 干净 |
| `mpr::stillplay::_read_data` | 作为上界护栏；唯一 `Fsys_Read` 固定 0x400，与 `malloc` 一致 | 干净 |
| **`mpr::SrcOpenReadDstOpenWrite`** | 作为复制循环的终止条件 | **缺陷，见 §5** |

## 5. 已确认影响：相机内复制

`mpr::SrcOpenReadDstOpenWrite`（`libmpr.so 0xc29ec`）是"复制文件"的实现。核心循环 `0xc2aa8..0xc2c0c`：

```
c2ab0: bl  Fsys_Stat(path, &st)
c2ab8: ldr x21, [sp+0x7f8]              ; x21 = st_size（伪造值）
c2ac8: cmp x21, x25 ; b.lt → 结束        ; 循环条件：已复制 < st_size
c2b4c: sub w2, w21, w25                 ; 请求 = st_size − 已复制
c2b50: cmp x0, #0x7fffff ; csel         ; 钳到 8 MB
c2b64: bl  Fsys_Read(fd, x26, w2)       ; → w4 = 实际读到
c2b90: mov w2, w24                      ; 入队长度 = 固定块大小
c2bc4: bl  CopyDstWriteEnqueue(..., w2=w24, x3=x26, ...)   ; w4 未传
c2bd0: cmp w4, #0x7fffff ; b.gt → 结束   ; 唯一退出：w4 > 8 MB
c2c08: add x25, x25, w4, sxtw           ; 已复制 += 实际读到
```

写线程 `mpr::CopyDstWrite`（`0xca068`）：`ca0e8: ldp w21, w28, [x19+0x28]` 从消息取长度，`ca244: Fsys_Write(fd, x1, w2=w21)`——**写长度恒为块大小，与实际读到无关**。

`Fsys_Read`（`libInfraFsys.so 0x35c1c`）正常路径返回 `PrFILE_fread` 原值（`0x32060`，负数在 `0x32064` 被拦为错误码）。EOF 时返回 0。

### 5.1 L2：循环不处理 EOF（已确认）

`st_size` > 文件实际大小时，`Fsys_Read` 到 EOF 返回 0 → `x25 += 0` → 循环条件永真。循环体内无其他退出路径。且每轮仍入队 `w24` 字节写，写线程持续把 `x26` 缓冲的内容写入目标文件**直到介质写满**。

触发：用户对被篡改的条目执行"复制"。

### 5.2 L1：写线程不感知短读（机制成立，影响待定）

`st_size` ≥ 2 个块、文件实际 < 1 个块时，第 1 轮 `Fsys_Read` 短读，写线程仍写满 1 块——缓冲里实际读取之后的部分是**上一次操作的残留**，被写入目标文件。目标在 SD 卡上，可读。

残留是否含敏感数据（指针、密钥、其他文件内容）取决于读缓冲 `x26` 的分配与清零方式。本轮静态分析未能确定 `x26` 的来源（循环内 `0xc2b38 ldr x26, [sp, #0x8b0]`，该栈槽在函数内无写入点），**此项挂起**。

## 6. 可利用性

```
代码缺陷          确认（指令级）
可达              确认（插卡扫描触发）
伪造文件大小      确认，无校验到达应用层
L2 卡死 + 写残留  确认
L1 信息泄露       机制成立，内容待定
代码执行          无路径
```

与 A7C II 的差异：那台机器上名称缓冲在栈、溢出 30 字节直接覆盖保存的 `x30/LR`，`x19` 仍指向名称（攻击者的命令串），`im.elf` 非 PIE——`LR` 指向 `mov x0, x19; bl stm_system` 即可。A7M5 上名称缓冲的 PFENT 由调用者提供，`GetEntryOfPath` 的 11 个调用点中 8 个在栈上，但 30 字节溢出远在 PFENT 内部（`+0x21C` 距帧尾的 canary 还有 `0x300+`），碰不到控制数据。Sony 把缓冲从栈移到 PFENT 内部偏移 0 的位置，正好让这 30 字节落在语义字段而非控制数据上。

## 7. 修复建议

1. **`PFENT_EXFAT_LoadFileNameFromBuf`**：在写之前检查 `v1 + 15 <= 255`，超出则返回错误。这是根因修复。
2. **`PFENT_ITER_EXFAT_DoFindEntry`**：拒绝 `SecondaryEntriesCount` 导致名称超过 255 字符的条目集（规范上限）。
3. **`SrcOpenReadDstOpenWrite`**：`Fsys_Read` 返回 0 时退出循环；`CopyDstWriteEnqueue` 传入实际读取长度而非块大小。
4. **`Fsys_Stat` / `PFFILE_GetStat`**：返回前将 `DataLength` 与簇链实际长度（`ValidSize` 或 FAT 链总长）比对，不一致则返回错误或取较小值。

## 附录 A: 关键地址

| 地址 | 库 | 函数 / 作用 |
|---|---|---|
| `0x977fc` | libInfraFsys | `PFENT_EXFAT_LoadFileNameFromBuf` |
| `0x99730` | libInfraFsys | `PFENT_ITER_EXFAT_DoFindEntry`；`0x99568..0x995cc` 成功返回路径 |
| `0x805b8` | libInfraFsys | `PFFILE_GetStat`，`DataLength` → `st_size` |
| `0x3813c` | libInfraFsys | `Fsys_Stat` 导出 |
| `0x35c1c` | libInfraFsys | `Fsys_Read`；`0x32060` `fread`，`0x32064` 负数拦截 |
| `0xc29ec` | libmpr | `SrcOpenReadDstOpenWrite`；循环 `0xc2aa8..0xc2c0c` |
| `0xca068` | libmpr | `CopyDstWrite`；`0xca244` `Fsys_Write` |
| `0xc28c0` | libmpr | `CopyDstWriteEnqueue` |

## 附录 B: 证据文件

同目录下，反汇编由 capstone 直接生成，`bl` 目标已解析为符号名：

| 文件 | 内容 |
|---|---|
| `exfat_LoadFileNameFromBuf.txt` | 写入函数全文 |
| `exfat_sub_99400_loader.txt` | `DoFindEntry` 内的条目加载与校验和 |
| `exfat_findentry_after_name.txt` | 成功返回路径 |
| `exfat_pfent_overflow_fields.txt` | 溢出区三字段的全部读者 |
| `exfat_pfent_sources.txt` | 每个调用点的 PFENT 来源（栈/堆/透传） |
| `exfat_Fsys_Stat.txt` | 导出 API，无大小校验 |
| `exfat_Fsys_Read.txt` | `Fsys_Read` 返回值语义 |
| `exfat_SrcOpenReadDstOpenWrite.txt` | 复制循环全文 |
| `exfat_CopyDstWrite.txt` | 写线程 `Fsys_Write` 长度来源 |
| `exfat_libmpr_Fsys_Stat_callers.txt` | `libmpr` 44 处 `Fsys_Stat` 调用点 |
| `exfat_libmpr_read_len_sources.txt` | 41 处 `Fsys_Read` 的长度来源 |
| `exfat_name_overflow_model.py` / `.out.txt` | 写入语义模型，带断言 |

`libInfraFsys.so` sha256 前缀 `7419d0e3970bbfdd`，`libmpr.so` 前缀 `23a1cdbc1b93f49c`。
