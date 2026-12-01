# SIDB（卡上 DATABASE.BIN）解析面只读审计 — libmpr.so / A7M5

日期：2026-11-10  
目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`  
SHA-256：`23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（本次复核一致）  
方式：**只读静态反编译 + 原指令核对**；未运行 VM/真机，未改固件，未用 `/tmp`（全程 `TMPDIR=./work`）。  
证据：`./evidence/`（`dec_*.c` 为 kuna 反编译，`dis_key_windows.txt` 为原指令窗口，`find_adrp2.py`/`find_ref.py` 为地址引用扫描）。

> 说明：`sidb::` 命名空间**静态链接进 libmpr.so**（376 个导出 `_ZN4sidb*` 符号，`libIMDB.so`/`libObj.so`/`libInfraMediaCommon.so` 里 0 个 sidb 符号，`nm -D` 无未定义 `_ZN4sidb*`）。因此本面全部在本二进制内闭合。

---

## 0. 结论（先答任务第 5 问）

**SIDB 路径上存在“卡上文件内容 → 32 位回绕偏移 → 堆写”的链，但当前证据不支持“→ 控制流”。**
写原语是真实的（无上界检查、可达、自动触发），但落点被 10 MiB `posix_memalign` 大块池约束，
可控偏移一旦越出该池就落到未映射页；池内落点只能改写数据库自身镜像。**判为可控堆写 + 崩溃（DoS），未打通 root。**

| 问题 | 结论 | 置信度 |
|---|---|---|
| 卡上 DB 文件是否在媒体加载时**自动**解析 | **是**。`mpr::Load` → `mpr::_Load` → `sidb::Load`，路径 `<盘符>:<root>/PRIVATE/DATABASE/DATABASE.BIN` | 高（原指令） |
| DB 是否可由攻击者完全构造 | **是**。16 B magic 为 `.rodata` 常量；其余完整性校验全是 `sum mod 5` / `sum mod 0xfff1`，可离线计算 | 高 |
| 记录解析是否有边界检查 | **部分有界，关键索引无界**：`idx*recsize` 是 `mul w`（32 位），结果零扩展后加到 10 MiB 池基址，无 `< 池容量` 检查 | 高（原指令 `20ea64`/`210fxx`/`1f2cf4` 等） |
| 是否存在文件内容 → 可控写 | **是**：`CreateStringRecord` 把 DB 里的路径字符串（≤262 B，内容完全可控）`strncpy` 到 `gp_db+0x10000+(u32)(idx*recsize)+10`，**无上界检查** | 高 |
| 是否可升级到控制流 | **当前未证**。落点在 mmap 大块池外即崩溃；池内只覆盖 DB 镜像本身，未见改写函数指针/canary 的消费点 | 中高 |
| 能否绕过 canary | **不适用**：可控写目标全部是堆（`gp_db`），栈缓冲写（路径组装）均有容量检查；未见栈溢出 | 高 |

---

## 1. 可达性：媒体加载时自动读卡上 DATABASE.BIN

### 1.1 调用链（原指令）

```
mpr::Load(mpr::loadInParam const&)        0xd6cc4
  └─ GOT[0x428080] = mpr::_Load           0xd6fb8: adrp x0,428000 ; ldr x0,[x0,#128]
       └─ sidb::Load(...)                 0xdfc48: bl 95440 <_ZN4sidb4LoadEjc...@plt>
```

`mpr::_Load`（`0xdf8a8`）构造两条 `std::string` 后调用 `sidb::Load`：

```
dfc08: add  x2, sp, #0x120          ; str1 = <root 前缀>
dfc20: ldr  x0, [sp, #112]
dfc24: add  x1, x0, #0xe60
dfc28: mov  x0, x23
dfc2c: bl   d67ac                   ; std::string(str2 = "/PRIVATE/DATABASE/DATABASE.BIN")
dfc30: ldrb w5, [sp, #96]
dfc34: mov  w1, w25                 ; 盘符
dfc3c: mov  x3, x23
dfc40: mov  w4, #0x0                ; a4=0 → 全长 0xa00000 模式
dfc44: mov  w0, w24                 ; mediaId
dfc48: bl   95440 <_ZN4sidb4LoadEjc...@plt>
```

同函数更早处（`0xdfcd0` 附近反编译文本）确认拼接为
`"<drive>:" + root + "/PRIVATE/DATABASE/DATABASE.BIN"`，且打开前还调用 `Fsys_Chmod(path, 0)`
（`0xdfbf4`，把只读属性去掉后加载），说明“卡上 DB 文件存在则直接吃”是设计意图，不是重建专用。

**由此确定：把构造好的 `PRIVATE/DATABASE/DATABASE.BIN` 放进卡里，插卡/媒体装载即解析，无需用户打开任何媒体。**

### 1.2 repair 链同样自动触发

```
mpr::ProvisionalRepairM4 0xded48 → mpr::RepairM4Inconsistencies 0xd8694
  sidb::GetRootSet(1, &slot, 5, 0,1,0, &set)     ; 枚举 DB 位图里所有记录
  loop: sidb::Select(0xffffffff, id, &recordInfo, 0)   ; 解析记录
        mpr::GetRecordInfo(...) / mpr::stillplay::getRecordInfo(...)  ; 按 DB 路径打开媒体文件
        失败 → sidb::Delete(...) ；成功 → sidb::Update(0xffffffff, &recordInfo, 0, 1)
```

`RepairM4Inconsistencies` 里用于路径的栈缓冲是 `char v7[262]`，与 `RestorateFilePath` 的 262 上限一致
（见 §3），**无用户交互、记录数由卡上 DB 位图决定**。

### 1.3 重建路径解析的是媒体文件，不是 DB 残留

`mpr::ReCreate`/`RepairM4Inconsistencies` 的输入是“DB 记录 → 拼出文件路径 → `Fsys_Open` + 按扩展名选解析器”
（`mpr::stillplay::getRecordInfo` `0xeb158`：`Fsys_Open(a1)` → `stillutil::creater(ext)` → `0x40000` 缓冲读入解析器）。
即重建消费的是**媒体文件本身**（同一批已审计的 JPEG/ARW/HEIF/MP4 解析器），DB 只提供路径与索引。

---

## 2. DATABASE.BIN 格式（本次从代码复原）

`gp_db` 池 = `posix_memalign(0x1000, 0xa00000)`（`sidb::Init` `0x1f3d50` 附近的 `posix_memalign(&v4,0x1000,0xa00000)`），
即 **文件必须正好 10 MiB（0xa00000）**；`u32@0x2c` 必须等于实际读入字节数（`20e8xx`：`((int*)v29)[0xb] == v28`）。

| 偏移 | 字段 | 校验 |
|---|---|---|
| 0x0000 | 16 B magic | `memcmp(v29, sidb::g_magic, 0x10)`，值 = `9c0cdd8b900254017f91efcaebe3df05`（`.rodata@0x377484`，常量） |
| 0x0028 | u16 version | 必须 == 1 |
| 0x002c | u32 file size | 必须 == 实际读取字节数（0xa00000） |
| 0x0030 | u32 **record size** (`recsize`) | **不校验**，参与所有 `idx*recsize` 索引 |
| 0x0034 | u32 **record payload size** | **不校验**，作为记录校验和跨度 |
| 0x0038 | u32 string 记录块大小 | 不校验 |
| 0x003c | u32 binary 记录块大小 | 不校验 |
| 0x0044 | u32 **record count** | **不校验**（`0x20ea3c: ldr w0,[x19,#68]; cmp w0,w22; b.ls`） |
| 0x4000 | **位图**（15360 bit，0x3c00 B） | 15 个分块校验和存于 0x7c00..0x7c3b |
| 0x7c00/0x7ffc/0xbffc/0xfffc | 各段校验和 | `sum mod 5` / `mod 0xfff1`（见 §3.1） |
| 0x10000+idx*recsize | 记录体 | 每记录：`+0` 低 4 bit = 类型 0..3；`+4` next 索引；`+8` u16 长度；`+10` 字符串/二进制数据 |

**所有校验和可伪造**：`CalcChecksum` 只是 64 位字累加，存储值为 `x mod 5` 或 `x mod 0xfff1`；
攻击者按同一算法回填 4 个头部校验和 + 15 个位图分块校验和即可让文件“完全合法”。

---

## 3. 逐函数边界核对

### 3.1 `sidb::CalcChecksum` 0x1ead70 — 无界读（信息性）

按 8 字节累加，尾部分支用 `v1[v5]` 拼装；长度 `a1` 完全来自调用方。多处传入文件字段
（如 `RestorateFilePath` 的 `((u32*)a0)[0xd]`），因此**读跨度由文件控制**（OOB 读，见 3.3）。

### 3.2 `sidb::Load` 0x20e65c — 记录遍历的索引无界（核心缺陷 A）

```
20ea3c: ldr  w0, [x19, #68]        ; count = *(u32*)(hdr+0x44)   ← 文件
20ea40: cmp  w0, w22               ; i
20ea44: b.ls 20ee3c                ; i >= count 退出
20ea48: lsr  w0, w22, #6
20ea4c: add  x0, x0, #0x800
20ea50: ldr  x0, [x19, x0, lsl #3] ; 位图字 (hdr+0x4000+(i>>6)*8)  ← 无上界
20ea54: lsr  x0, x0, x22
20ea58: tbz  w0, #0                ; 位未置则跳过
20ea5c: ldr  w0, [x19, #48]        ; recsize = *(u32*)(hdr+0x30)   ← 文件
20ea64: mul  w0, w22, w0           ; ★ 32 位乘法，结果回绕
20ea68: add  x6, x0, x1            ; x1 = gp_db+0x10000
20ea6c: ldrb w0, [x0, x1]          ; 读记录类型（可落在 4 GiB 内任意偏移）
```

- `count`（0x44）与 `recsize`（0x30）都**不受校验和覆盖之外的限制**（0x44 位于 0x0..0x3ffb 段内，
  可被合法重算校验和），`mul w` 32 位回绕后零扩展，**没有任何 `offset < 0xa00000` 检查**。
- 后果：位图字/记录体读取落在 `[gp_db+0x10000, gp_db+0x10000+0xffffffff]` 任意位置 → OOB 读；
  位图字越界后若某位被置，会继续进入 `RestorateFilePath`/`RestorateBinaryRecord` 分支。

### 3.3 `sidb::RestorateFilePath` 0x1edae0 — 写有界、链无界（核心缺陷 B）

```
1edbfc: bl strncpy            ; a3[v5] ← &v4[10], len = u16@record+8 >> 1
```
容量检查在拷贝之前（`0x1edbd0` 区：`if (a4 <= (len>>1) + v5) break;`），`a4` 由调用方常量 0x106 给出
（`sub_1edf20`：`1edf70: mov w4, #0x106`），`v5` 精确累加，故 **目标缓冲不会被写越界**。

但链式后继 `a2 = *(u32*)&v4[4]`（文件字段）**不受 `count` 约束**，只检查位图位与类型==1：

- 后继可取任意 u32；`v3 = a2 * recsize` 仍是 32 位 `mul` → 偏移回绕；
- 长度 0 的自环（`next` 指向自身且 `len=0`）会让循环永不推进 → **在持有 `g_rwlock` 写锁下死循环**，
  媒体管理线程被卡死（DoS，且有锁扩散风险）。

### 3.4 `sidb::ConvRecordStructure2RecordInfo` 0x1ee6b4 — 全部写有界

记录字段读入 `recordInfo` 后，路径由 `sub_1ee16c`/`sub_1edd28`/`sub_1edf20` 组装：

```
1ee16c: RestorateFilePath(..., v1[4096], 0x106?) → strncpy(a3, v1, 0x106)
1edd28: *(u32*)&v1[a4 + strnlen(v1,0x1000)] = <"%04d">    ; a4 = -8
1edf20: *(u16*)&v6[v1+0xe] = *a6 ; strncpy(v4, v6, 0x106) ; a7 = -23
```

- `recordInfo` 四个路径字段间距恰为 0x107（0xd1/0x1d8/0x2df/0x3e6），`strncpy` 上限 0x106 → **不溢出**；
- 负偏移 `-8/-23` 在“路径短于偏移”时会把 4~16 B 写到同一栈帧内的相邻局部变量
  （`1edd28` 落到 `v3` 日期串，`1edf20` 落到 `v5` 另一个路径缓冲），**不触及 canary / 返回地址**；
- `RestorateArrayBinaryRecord` 的 `if (v3 == a5) memcpy(a4, ..., v3)` 是“长度必须等于容量”的精确匹配，
  两个调用点容量 0x20、目标槽位 0x508/0x568 间距 0x20 → **安全**。

### 3.5 `sidb::Update` 0x210f00 — 写目标偏移同样 32 位回绕（核心缺陷 C）

```
210fxx: v2 = (u32)(recsize * idx) + gp_db + 0x10000        ; 同 20ea64 的 mul w
        ConvRecordInfo2RecordStructure(slot, &recordInfo, time, v2)   ; 就地写 ~0x90 B
        *(u16*)(gp_db + 0x10000 + idx*recsize + payloadsize) = chk
```
`RepairM4Inconsistencies` 对**每条**记录调用一次 `sidb::Update`，**无用户交互**。

### 3.6 `sidb::CreateStringRecord` 0x1f2248 — 内容可控、偏移无界的堆写（最强原语）

```
1f23fc: bl __strncpy_chk(dst = gp_db + 0x10000 + (u32)(v6*recsize) + 10, src = &a1[v15], len = v2, 0x94)
1f2xxx: *(char*)(v13 + v2 + 10) = 0
1f2xxx: *(u16*)(v13 + 8) = v5 | (v2 << 1)
```
- `v2 = min(剩余长度, hdr[0x38]-1)`，`a1` 是待写字符串；
- `v6` 来自 `headerStructure::FindNextIndex(hdr, hdr[0x7c44])`，其返回值上界是 **文件里的 count**；
- `v13 = gp_db + 0x10000 + (u32)(v6*recsize)` — 32 位回绕、**无 `< 0xa00000` 检查**；
- `__strncpy_chk` 的第 4 参数 0x94 是 `dst` 的**声明对象大小**（= record payload 区），
  但 `dst` 本身已经可能落在池外，`__strncpy_chk` 只防“段内溢出”，不防“基址越界”。

`sidb::CreateBinaryRecord` 0x1f2b68 同构（`memcpy(dst, a1+v15, v2)`，`v2 ≤ 0x1000`）。

**内容可控性**：`CreateStringRecord` 的 `a1` 在 `ConvRecordInfo2RecordStructure` 中来自 `recordInfo` 的路径/时间模板串，
而 `recordInfo` 由 DB 记录填充 → **写入字节完全由卡上 DB 决定（≤262 B ASCII）**。

### 3.7 `sidb::Select` 0x1ef6f0 — 读侧，索引被钳位但仍回绕

```
1efxxx: v8 &= 0x1ffff                     ; 索引钳到 17 bit
        位图字 = gp_db[((a1>>6 & 0x7ff) + 0x800)]   ; 位图访问有界 ✔
        v1 = (u32)(v8 * recsize) + gp_db + 0x10000  ; ★ 仍 32 位回绕
        CalcChecksum(v1, payloadsize) ; 比较 *(u16*)(v1 + payloadsize)
        ConvRecordStructure2RecordInfo(gp_db, drive, v8, v1, recordInfo)
```
- 索引有 `&0x1ffff` 钳位，但 `recsize` 未钳位 → 乘积任意 → **记录体读取偏移任意（OOB 读）**；
- 额外：`((u32*)gp_onmem)[v8]`（`1ef8xx`）——`gp_onmem` 只有 `malloc(0x3aa00)`（`sidb::Init`），
  而 `v8` 可达 0x1ffff → `0x1ffff*4 = 0x7fffc` **超出 0x3aa00 约 272 KiB** → **堆 OOB 读 4 字节**，
  结果写入 `recordInfo+0x724`（仅数据字段，未见指针消费）。

---

## 4. 证据表

| # | 位置 | 原指令 / 证据 | 输入字段 | 边界检查 | 后果 | 可达前提 | 置信度 |
|---|---|---|---|---|---|---|---|
| E1 | `0xdfc48` | `bl _ZN4sidb4LoadEjc...@plt` | 卡上 `PRIVATE/DATABASE/DATABASE.BIN` | — | 媒体装载自动解析卡上 DB | 卡内存在该文件 | 高 |
| E2 | `0x20ea64` | `mul w0, w22, w0` + `add x6,x0,x1` + `ldrb` | `recsize@0x30`, `count@0x44` | **无** | 4 GiB 内任意偏移 OOB 读 | DB 校验和伪造成功 | 高 |
| E3 | `0x20ea50` | `ldr x0,[x19,x0,lsl #3]`，(i>>6)+0x800 | `count@0x44` | 仅 `i<count` | 位图字 OOB 读 | 同上 | 高 |
| E4 | `0x1edbfc` | `bl strncpy`（`a3[v5]`，len=u16@rec+8>>1） | 记录字符串长度 | `a4 <= len+v5` 先判 | 目标缓冲不溢出 | — | 高 |
| E5 | `0x1edcXX` | 后继 `a2 = *(u32*)&v4[4]` 无 count 约束 | `next@rec+4` | 仅位图位+类型 | 自环死循环（持写锁）/ 任意链 | 记录可解析 | 高 |
| E6 | `0x1f23fc` | `bl __strncpy_chk`，dst=`gp_db+0x10000+(u32)(idx*recsize)+10` | `idx`(由 count 派生)、`recsize`、字符串内容 | **无基址检查** | **≤262 B 可控内容写到回绕偏移** | `Update`/`CreateStringRecord` 被调用 | 高 |
| E7 | `0x1f2cf4` | `bl memcpy`，同上 dst | `v2 = min(len, hdr[0x38/0x3c])` | 同上 | ≤0x1000 B 结构体写到回绕偏移 | 同上 | 高 |
| E8 | `0x210fxx` | `ConvRecordInfo2RecordStructure(..., v2)` 就地写 ~0x90 B | `idx`,`recsize` | **无** | 回绕偏移堆写 | **repair 链自动** | 高 |
| E9 | `0x1ef8xx`（Select） | `gp_onmem + v8*4`，`v8 ≤ 0x1ffff` | uniqueId 低 17 bit | 无（onmem 仅 0x3aa00） | 堆 OOB 读 4 B | `dbStatus==3` | 中高 |
| E10 | `0x1edd28`/`0x1edf20` | `*(u32*)&v1[-8+len]`、`*(u16*)&v6[-23+len+0xe]` | 路径长度 < 8 / < 23 | 负数偏移未判 | 写同一栈帧内相邻局部（非 canary） | 记录路径极短 | 中高 |
| E11 | `0x1ead70` | `CalcChecksum(ptr, len)`，len 来自文件 | `payloadsize@0x34` | 无 | OOB 读 | — | 高 |

---

## 5. 为什么“未证 root”

1. **写目标池是 10 MiB 的 `posix_memalign`（>MMAP_THRESHOLD，走 mmap）**：`0xa00000` 页对齐，
   其后再无保证映射；把回绕偏移推到接近/超过 `0x9f0000` 立刻踩未映射页 → SIGSEGV。
2. **要“池内合法记录 + 池外写”需要同一 `(idx, recsize)` 同时满足两者**，而记录体与写目标用同一公式，
   二者只能同进同出；若要写越界，读取的源记录必然部分在池外 → 校验和无法自证 → `sidb::Select`
   返回 `0x406`，`RepairM4Inconsistencies` 在 `Select` 失败处直接放弃整条 repair（`0xd8890` 分支），
   `sidb::Update` 不会被调到。
3. **池内落点只覆盖 DB 镜像自身**：未找到任何“从 `gp_db` 记录体里取出指针再调用/写”的消费者
   （`ConvRecordStructure2RecordInfo` 把一切读成标量/位域，指针都来自 `.data`/全局）。
4. **栈面不成立**：路径组装三函数的目标缓冲容量检查齐备（E4），负偏移落点在同一帧内非敏感局部（E10）。

因此 SIDB 面当前给出的最强结论是：
**“卡上构造的 DATABASE.BIN → 32 位回绕偏移的堆写/堆读 + 可持锁死循环” = 可控拒绝服务（媒体管理进程崩溃/挂死）**，
而不是 root。

---

## 6. 未决项

| 项 | 说明 | 下一步 |
|---|---|---|
| U1 | `CreateStringRecord`/`CreateBinaryRecord` 在**重建**时是否会被“加长”到 > 0x1000 从而多次分块（每次独立 `mul w` 回绕），存在跨块拼接出池外写的可能 | 需跑 `mpr::ReCreate` 完整路径建模 `FindNextIndex` 的 count 演化 |
| U2 | `gp_onmem` 只有 `0x3aa00` 但索引钳到 `0x1ffff`，是否存在把该 u32 当**长度/偏移**再用的消费者 | 追踪 `recordInfo[0x1c9]` 的全部读取点 |
| U3 | `RepairM4Inconsistencies` 中 `mpr::stillplay::getRecordInfo(a0, v7[262], ...)` 的实参绑定（路径是输入还是输出）反编译未闭合 | 需按 `0xd88xx` 原指令逐个寄存器核对 |
| U4 | `sidb::Flush` 把 `gp_db` 回写卡上的路径是否也被 DB 内容间接影响（会把损坏扩散到卡） | 已定位 `sidb::Flush` 0x1f18c4 未展开 |
| U5 | `mpr::GetRecordInfo` 0x110b3c 对 `recordInfo` 的二次组装未逐字段核对 | 留给后续 |

---

## 7. 修复建议（供交付方参考）

1. `0x20ea64` / `0x210fxx` / `0x1f2cf4` / `0x1ee4f4` 处的 `mul w` 改 64 位 `mul x`，并在使用前加
   `off <= 0x9f0000 - recsize` 断言（一次修复覆盖全部记录索引）。
2. `Load` 里对 `count@0x44` 加 `count <= 0x3c00*8`（位图容量）上界；`recsize@0x30` 加 `<= 0x1000`。
3. `RestorateFilePath` 的链后继加 `next < count` 校验，并加迭代上限（防自环死锁）。
4. `gp_onmem` 索引按 `0x3aa00/4` 收紧，或把 `&0x1ffff` 改为按位图容量。
