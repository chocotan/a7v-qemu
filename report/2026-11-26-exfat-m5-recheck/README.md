# A7M5 exFAT 文件名溢出：调用链复核与新利用面

> 对外版本：[VULN-exfat-name-overflow.md](VULN-exfat-name-overflow.md)（只讲漏洞本身，不含纠错过程与内部路径）。本 README 是工作记录。

日期: 2026-11-26
对象: ILCE-7M5 固件 `35020_04.2026041302`，`libInfraFsys.so`（sha256 前缀 `7419d0e3970bbfdd`）
性质: 对 `a7c2-re/report/2026-11-06-security-audit/M5-HEAP-OVERFLOW.md` 结论的独立指令级复核。该报告判定"M5 上 exFAT 溢出无法升级为代码执行，三条路线全部否决"。
方法: 纯静态，capstone + pyelftools。未接真机，未写卡。原始固件树只读。
状态: **审完**。已推翻该报告两个核心依据。污染的文件大小无校验到达应用层（§5）。相机内复制路径 `SrcOpenReadDstOpenWrite` 上确认 **L2（循环不处理 EOF → 卡死并持续向 SD 卡写缓冲残留）**，指令级闭合（§5.5）。L1（写线程不感知短读）机制成立但读缓冲来源未能静态解析，判定挂起（§5.5）。`stillplay::_read_data` 路径干净（§5.6）。**无代码执行路径。**

## 1. 结论（截至目前）

| 项 | 旧报告 | 本次复核 |
|---|---|---|
| 溢出目标 | "512 字节堆缓冲" | **PFENT 结构的名称区**，PFENT 由 `DoFindEntry` 的调用者提供；11 个 `GetEntryOfPath` 调用点里 **8 个在栈上**，其余透传或来自结构字段。堆/栈取决于上层路径。 |
| 溢出区内容 | "28 字节全部为关键字段（指针），任何非零值→解引用→崩溃" | **错**。溢出区 `PFENT+0x200..+0x21C` 只覆盖三个字段：`+0x208` flags（位域，40 个读者全部按位测）、`+0x210` DataLength（u64 文件大小）、`+0x21C` 时间戳（被 NUL 覆盖）。**无一个被解引用。** |
| 溢出后能否返回 | 未讨论 | **能**。`DoFindEntry` 成功路径 `0x99568..0x995cc` 对污染字段只做数值读，无崩溃点；校验和与名称匹配攻击者都能满足。 |
| 新利用面 | — | 污染的 `DataLength` 经 `PFFILE_GetStat` → `st_size` → `Fsys_Stat` 导出，**无校验地到达应用层**。§5。 |
| **L1 写线程不感知短读** | — | 相机内复制：`Fsys_Read` 短读时 `Fsys_Write` 仍写满块，缓冲陈旧物理内存进目标文件（SD 卡，可读）。非内存溢出。§5.5。 |
| **L2 循环不处理 EOF** | — | 同路径：`st_size` > 实际 → `Fsys_Read` 返回 0 → 已复制计数不增长 → **无限循环，相机卡死**。§5.5。 |
| `libmpr` 全部 41 处 `Fsys_Read` | — | 已逐一标注长度来源，仅 4 处在调过 `Fsys_Stat` 的函数内，其中 3 处长度不来自 `st_size`。§5.4。 |

旧报告"真机任何非零值都崩"的观察本身可能是对的，但原因不是"覆盖了指针"。见 §6。

## 2. 写入语义（`PFENT_EXFAT_LoadFileNameFromBuf 0x977fc`）

```
97810: ldrh w0, [x20, w19, sxtw #1]    ; a0[v1]
97814: cbnz w0, 9783c                  ; 非 NUL → v1++
9783c: add  w19, w19, #1 ; and w19, w19, #0xff   ; ★ v1 8 位回绕
97818: add  x0, x20, w19, uxtb #1      ; dst = a0 + (u8)v1     ★ 无符号
97824: mov  x2, #0x1e ; bl pf_memcpy   ; 固定写 30 字节 (15 short)
9782c: strh wzr, [x20, w19, sxtw #1]   ; a0[v1+15] = 0         ★ 带符号, 可到 270
```

要点：

- **写入起点 = 缓冲内第一个 NUL 的位置**，不是线性尾部。名称里埋 NUL 可把后续条目重定向到 0–255 任意起点。单条固定跨 30 字节。
- 第 18 条从 `short[255]` 起写 `short[255..269]` = `PFENT+0x1FE..+0x21B`，NUL 落 `+0x21C`。
- 缓冲 256 short 全非零时 `0x97810..0x97844` 死循环（理论边界，正常条目集每条都写 NUL，不触发）。

模型 `exfat_name_overflow_model.py`（带断言，输出 `exfat_name_overflow_model.out.txt`）与反汇编一致。

## 3. PFENT 字段与溢出区

`DoFindEntry` `0x997fc..0x99844` 的初始化给出字段语义：

| 偏移 | 类型 | 含义 | 溢出区？ | 来源 |
|---|---|---|---|---|
| `+0x000` | short[256] | 名称 | 源 | — |
| `+0x200` | u16 区 | 校验和（`+0x26a` 处比对） | 是 | 条目 18 字符 1..3 |
| `+0x208` | u32 | flags（`0x995ac` 只测 bit4） | **是** | 条目 18 字符 5..8 |
| `+0x210` | u64 | **DataLength（文件大小）** | **是** | 条目 18 字符 9..12 |
| `+0x21C` | u16 | 时间戳 | 是 | NUL（固定 0） |
| `+0x23c` | int | sticky 标志 | 否 | — |
| `+0x248` | u64 | FirstCluster | 否 | — |

读者统计（`pfent_field_access.py`，输出 `exfat_pfent_overflow_fields.txt`）：

- `+0x208`：40 个函数读，**全部** `ldr w` 后 `tbz/tst`，无解引用。
- `+0x210`：`CombineFiles`/`DivideFile`/`InsertCluster`/`DeleteCluster`/`ftruncate`/`GetStat`/`GetDTAbyEntry`/`createEmptyFile` 等，**全部当数值**。
- `+0x21C`：`getTimeStamp`/`GetStat`/`Move_UpdateEntry`，数值。

**旧报告"全部为指针"不成立。**

## 4. 溢出后 `DoFindEntry` 能正常返回

`0x99568..0x995cc`（`exfat_findentry_after_name.txt`）：

```
99570: cmp [x19+0x26a], [x23]              ; 校验和 — 攻击者可算对
995a0: bl PFENT_EXFAT_compareEntryName     ; 名称匹配搜索目标 — 攻击者控制
995a8: ldr w1, [x19, #0x208] ; tbz #4      ; 污染的 flags, 只测 bit4
995c8: str w1, [x19, #0x254]
995cc: b   0x99360                         ; 正常返回
```

无崩溃点。被污染的 PFENT 原样交还调用者。

## 5. 新利用面：假文件大小到达应用层

链路（均 `libInfraFsys.so`）：

```
DoFindEntry 返回 (PFENT+0x210 = 攻击者控制的 64 位值)
  → PFFILE_GetStat 0x805b8:
       ldr x2, [x0, #0x210] ; str x2, [x1]      ; → st 结构 +0 = st_size, 无校验
  ← PFFILE_fstat 0x82a18 ← pf2_fpstat 0x59930 ← PrFILE_fstat
  ← Fsys_Stat 0x3813c (导出 API)                 ; 路径解析 + 拷结果 + 日志, 无大小校验
  → 应用层
```

`exfat_Fsys_Stat.txt`。这是一个干净的"文件系统报告大小与实际簇链长度不一致"原语，18 条 0xC1 目录项触发，无需其他交互。

应用层消费者：`libmpr.so` 44 处 `Fsys_Stat` 调用（`exfat_libmpr_Fsys_Stat_callers.txt`），`libObj.so` 也导入但未看。

### 5.1 `mpr::file::ExtractNrtFile`（`0x131804`）— 干净

`Fsys_Stat` 结果未被用作 `memcpy` 长度。`memcpy` 长度 `w20` 来自 `sub_30a24c` 的返回值（NRT 头解析），且该函数带 `w25 = 0x200000` 上限参数。`exfat_ExtractNrtFile_key.txt`。

### 5.2 `mpr::GetFileSize`（`0xc4c40`）— 干净

`Fsys_Stat` → `st_size`（完整 64 位）→ 原样写出，无钳制。但只有 2 个调用者，都在 `ClipStatusMovie`（`0xd1734`、`0xd17d4`），用于录像完整性比较，不分配。`exfat_GetFileSize_callers.txt`。

### 5.3 `mpr::stillplay::_read_data`：`st_size` 作为护栏的观察（结论见 §5.6）

`st_size` 在这里是**上界护栏**，不是长度：

```
ee934: bl _calc_image_area(&area, &offset, &size)   ; 从图像结构算 offset/size
ee940: bl Fsys_Stat(x19, &st)
ee950: add x0, offset + size                         ; 请求区间末尾
ee954: ldr x1, [sp+0x118]                            ; st_size
ee958: cmp x0, x1 ; b.hi → 拒绝                       ; ★ 末尾 > st_size 才拒绝
ee988: bl 0x35015c(offset, 1)                        ; 读 (隐藏符号)
```

`exfat_stillplay_read_data_stat.txt`。含义：**把 `DataLength` 改大 = 放松护栏**。若 `_calc_image_area` 能从图像头算出一个超出文件实际内容的区间，伪造的大 `st_size` 会让检查放行。之后是否越界读，取决于 `0x35015c` 按请求长度读还是按簇链实际长度读——**未验证**，`0x35015c` 无符号且 `_calc_image_area` 走 PLT 间接调用，需再追两层。

### 5.4 `libmpr` 全部 41 处 `Fsys_Read` 的长度来源

`find_read_len_sources.py`，输出 `exfat_libmpr_read_len_sources.txt`。只有 4 处位于调过 `Fsys_Stat` 的函数里：`FilecueReadWav`（固定 0x2c）、`ParseNrtFile`、`stilledit::_edit`（栈变量）、**`SrcOpenReadDstOpenWrite`**。前三处长度不来自 `st_size`。第四处见 §5.5。

### 5.5 `mpr::SrcOpenReadDstOpenWrite`（`0xc29ec`，584 B）：相机内复制的读写不一致

这是"复制文件到另一张卡/目录"的实现。核心循环 `0xc2aa8..0xc2c0c`（`exfat_SrcOpenReadDstOpenWrite.txt`）：

```
c2ab0: bl  Fsys_Stat(path, &st)
c2ab8: ldr x21, [sp+0x7f8]              ; ★ x21 = st_size (伪造值, 64 位)
c2ac8: cmp x21, x25 ; b.lt → 结束        ; ★ 循环条件: 已复制 < st_size
c2b4c: sub w2, w21, w25                 ; 本次请求 = st_size − 已复制
c2b50: cmp x0, #0x7fffff ; csel         ; 钳到 8 MB
c2b64: bl  Fsys_Read(fd, x26, w2)       ; 读 → 返回 w4 = 实际读到
c2b90: mov w2, w24                      ; ★ 入队长度 = w24 = 调用者给的固定块大小
c2bc4: bl  CopyDstWriteEnqueue(..., w2=w24, x3=x26, x6=x25, ...)   ; ★ w4 未传
c2bd0: cmp w4, #0x7fffff ; b.gt → 结束   ; 只在 w4 > 8MB 时退出
c2c08: add x25, x25, w4, sxtw           ; 已复制 += 实际读到
```

写线程 `mpr::CopyDstWrite 0xca068`（`exfat_CopyDstWrite.txt`）：

```
ca0e8: ldp w21, w28, [x19+0x28]         ; w21 = 消息里的长度 = w24
ca244: bl  Fsys_Write(fd, x1, w2=w21)   ; ★ 写长度恒为块大小
```

读缓冲 `x26` 和块大小 `w24` 都是调用者传入（`0xc2a34 mov x26,x5`、`0xc2a0c mov w24,w3`），不在 `libmpr` 分配。**读写长度一致，无内存溢出。**

两个逻辑缺陷，均由伪造的 `st_size` 触发：

| # | 条件 | 后果 | 状态 |
|---|---|---|---|
| L1 | `st_size` ≥ 2 个块大小，文件实际内容 < 1 个块 | 第 1 轮 `Fsys_Read` 短读，写线程仍写满 1 块 → **缓冲里上一次的物理内存残留被写进目标文件**。目标在 SD 卡上，攻击者可读。 | 机制成立；**读缓冲 `x26` 来源未解析**，见下。判定挂起。 |
| L2 | `st_size` > 文件实际大小 | `Fsys_Read` 在 EOF 返回 0 → `x25 += 0` → 循环条件永真 → **无限循环**。且每轮仍入队 `w24` 字节写 → **持续把缓冲残留写到 SD 卡直到写满**。 | **闭合**。 |

**L2 的指令级依据**（`exfat_Fsys_Read.txt`）：`Fsys_Read` 正常路径返回 `PrFILE_fread` 原值——`0x32060 bl PrFILE_fread; 0x32064 tbnz w0,#0x1f → 错误`（负数被拦成错误码），`0x320b4` 原样返回。EOF 时 `w4 = 0`，`0xc2c08 add x25,x25,w4,sxtw` 不增长，`0xc2bd0 cmp w4,#0x7fffff; b.gt` 不触发。循环体内无其他退出（`0xc2b1c`/`0xc2c00` 是 `Fsys_Open`/`Fsys_Seek` 失败分支，循环中不再执行）。

**L1 的未解之处**：循环内 `0xc2b38 ldr x26, [sp, #0x8b0]` 是读缓冲，但全函数（`0xc29ec..0xc2c30`，584 B）**没有任何指令写 `[sp+0x8b0]`**，`sp` 未中途调整，该偏移也不在栈参数区（第 9 个参数起在 `+0x8d0`）。按字面它是未初始化栈槽，`Fsys_Read` 会往随机地址写——这与"相机复制功能正常工作"矛盾，说明分析有遗漏（可能是 `x29` 相对或变长 store 的扫描漏判）。`x26` 的真实来源、分配大小、是否清零**未能静态确定**，L1 是否构成有效泄露**挂起**。

触发前提：用户在相机上对被篡改的 exFAT 条目执行"复制"。不是插卡即触发。

### 5.6 `mpr::stillplay::_read_data`（`0xeddac`，37 KB）— 干净

该函数内唯一的 `Fsys_Read`（`0xf1a3c`）读**固定 0x400 字节**，对应的 `malloc`（`0xf1938`）也是 **0x400**，分配 = 读取（`exfat_read_data_malloc.txt`、`exfat_read_data_fsysread.txt`）。`st_size` 护栏放行的只是这个 1 KB 文件头读取，不越界。后续图像数据走 `_pre_converter` → `_set_raw_main_decode_param` 的 DMM 路径，`MAIN-VERIFY.md` §6.1 已判为死代码（`app_arw` 未实例化）。

上一轮说"41 处 `Fsys_Read` 无一在 `_read_data` 内"是错的——`find_read_len_sources.py` 的函数归属按最大导出符号切分，`_read_data` 被盖住了。本轮直接扫函数体确认有 1 处。

## 6. 真机崩溃的真实原因（待定）

旧报告：18 条溢出后"任何非零值→崩溃，全零不崩"。本次复核证明溢出区无指针，所以崩溃另有来源。候选：

1. **校验和错误被静默忽略** → 条目集根本没被处理，"崩溃"来自别处（旧报告自己也说校验和错了解析器静默忽略）。
2. **名称不匹配搜索目标** → `DoFindEntry` 在 `0x995a4` 返回"未找到"，上层用未初始化的 PFENT。
3. **`DataLength` 污染后被 `PFFILE_GetStat` 之外的消费者用**：`PFDIR_EXFAT_get_ent_by_dta` 读 `+0x210` 写回（`0x96140` 后），`PFDIR_GetDTAbyEntry 0x69ebc` 也读——这些在目录遍历路径上，可能先于 `GetStat` 触发。
4. **NUL 落在 `+0x21C`** 把时间戳清零，`PFENT_getTimeStamp` 之后的某个消费者对零时间戳处理异常。

旧报告的测试卡用的是"序列值/全相同值"，没有一张是"flags 合法 + DataLength 受控 + 校验和正确 + 名称匹配"。**那组实验没有分离变量，不能作为"不可利用"的证据。**

## 7. 待办

1. **L1 读缓冲 `x26` 的真实来源**：`[sp+0x8b0]` 为何无写入点。候选：`x29` 相对寻址的变体 store、`stur`/`stnp` 等未被扫描的形式、或函数边界判断仍有误。可用 Binary Ninja/Ghidra 的完整数据流确认。这是 L1 从"挂起"到"闭合"的唯一障碍。
2. **L2 真机验证**：伪造 `st_size` 为实际 2 倍，执行相机内复制，观察是否卡死、SD 卡是否被写满、写入内容是否含非零残留。这一步同时能给 L1 提供实证（残留内容是什么）。
3. 真机崩溃的真实原因（§6）：旧报告测试卡未分离变量，需重做。
4. `libObj.so` 对 `Fsys_Stat` 的使用完全未看。
5. `PFENT+0x208` flags 其他位的语义：`DoFindEntry` 只测 bit4，其他 39 个读者测什么位。

## 8. 文件

| 文件 | 内容 |
|---|---|
| `exfat_LoadFileNameFromBuf.txt` | 溢出函数全文 |
| `exfat_xref_loaders.txt`、`exfat_xref_findentry.txt` | 调用者交叉引用 |
| `exfat_sub_99400_loader.txt` | `DoFindEntry` 内的条目加载与校验和 |
| `exfat_findentry_after_name.txt` | 成功返回路径 |
| `exfat_pfent_sources.txt` | 每个调用点的 PFENT 来源（栈/堆/透传） |
| `exfat_pfent_overflow_fields.txt` | 溢出区三字段的全部读者 |
| `exfat_Fsys_Stat.txt` | 导出 API，无大小校验 |
| `exfat_name_overflow_model.py` / `.out.txt` | 写入语义模型，带断言 |
| `exfat_libmpr_Fsys_Stat_callers.txt` | `libmpr` 的 44 处 `Fsys_Stat` 调用点 |
| `exfat_ExtractNrtFile_key.txt` | 5.1 的证据 |
| `exfat_GetFileSize_callers.txt` | 5.2 的证据 |
| `exfat_stillplay_read_data_stat.txt` | 5.3 的证据 |
| `find_read_len_sources.py` / `exfat_libmpr_read_len_sources.txt` | 5.4：41 处 `Fsys_Read` 的长度来源 |
| `exfat_SrcOpenReadDstOpenWrite.txt` | 5.5：复制循环全文 |
| `exfat_CopyDstWrite.txt` | 5.5：写线程 `Fsys_Write` 长度来源 |
| `exfat_libmpr_write_sites.txt` | 54 处 `Fsys_Write` 调用点 |
| `exfat_calc_image_area.txt`、`exfat_stillplay_reader_35015c.txt` | 5.3 的两次失败追踪（前者是 PLT 桩，后者是 DMM 查表分配器），保留作记录 |
| `exfat_Fsys_Read.txt` | 5.5：`Fsys_Read` 返回 `fread` 原值，EOF = 0 |
| `exfat_copy_callers.txt`、`exfat_SrcReadStill_callsite.txt` | 5.5：`SrcOpenReadDstOpenWrite` 的 5 个调用者及参数准备 |
| `exfat_read_data_malloc.txt`、`exfat_read_data_fsysread.txt` | 5.6：`_read_data` 的 malloc 与 `Fsys_Read` 均为 0x400 |
| `trace_pfent_src.py`、`pfent_field_access.py` | 分析脚本 |
| `dis_elf.py`、`xref_elf.py` | 通用反汇编/交叉引用（复制自 USB 审计专题） |
| `VULN-exfat-name-overflow.md` | **对外文档**：只讲漏洞本身，面向外部开发者 |

复现（项目根目录）：`python3 final/a7m5-re/report/2026-11-26-exfat-m5-recheck/exfat_name_overflow_model.py`。

本轮只读分析，未执行回收。
