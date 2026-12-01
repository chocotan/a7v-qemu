# libSysDef.so 定向漏洞扫描（A7M5 / ILCE-7M5）

日期：2026-11-10　范围：`final/a7m5-qemu/runtime/original-usr/lib/libSysDef.so`（**只读静态审计**，未运行 VM/真机，未改固件）

## 0. 结论（先回答"有没有文件 → 可控写 → 控制流"）

**没有。** 原因不是"检查得很严"，而是**这个库根本没有解析代码**：

- `.text` 只有 **404 字节**，全库可执行字节共 520 字节；**导出函数 11 个**（其余为 crtstuff/PLT），全是
  "返回常量"或"按 index 查表返回 2 字节"的取值器。没有一次 `open/read/mmap`，
  没有 `memcpy/memmove/strcpy/strncpy`，没有 `malloc/alloca`，**没有任何循环**。
  导入符号只有 `puts`、`__cxa_finalize`、`__gmon_start__`。
- 6 MB 体积的 **99.9%** 是静态数据表：`DefInh::sm_refTbl`（5,916,416 B）+ `DefRsrc::scm_refTbl`
  （108,676 B）+ 名字表。`.rodata` 里 136 个可打印串只有版本号和 `PIN_*` / `CATEID_*` / `Obj*` 名字，
  **不存在** `/setting`、`.BIN`、`.DAT`、`.XML`、`Fsys`、`%s` 之类的路径/格式串。

因此本库对"卡上文件内容"的唯一理论输入面是**别人传进来的 index**：如果外部把
featureId / acsrId / factorId 做成文件可控，库内两个取值器（S1/S2）和 libMWF 的三个消费点
（S3–S5）会变成 OOB 读；libMWF 里另有一个 **因子表堆 OOB 读改写**（S6），但入口是调试
monitor CLI，不是媒体文件。

| 问题 | 回答 |
|---|---|
| libSysDef 自身有解析/文件输入吗 | **无**（零文件 I/O、零复制函数、零动态分配） |
| 有可控写吗 | 库内**无**（唯一两条 `str` 写的目标是调用方的 `u16*` 出参） |
| 有 OOB 读吗 | **有 5 处**：库内 2 处（S1/S2）+ 消费方 libMWF 3 处（S3–S5），全部无上界检查，全部是读 |
| 最强 finding | **S6**：`libMWF!InhMgr::ChangeInhFactorStatus` 用未校验的 factorId 对 764 B 堆缓冲做 `读-改-写`（32 bit 位操作），可打到 ±4 GiB 范围内的堆 |
| S6 可达性 | 只能由 `Inh ChangeInhFactor <id> <true/false>` monitor 子命令（`StrDecToUInt32`）驱动；该 monitor 的 I/O 后端是 `/dev/mem` 映射的物理共享内存（`MonDrv::Init`），**与 SD 卡无关**；且全镜像没有任何模块调用 `MonSetUserFunc` 绑定输入 |
| 能 root 吗 | **否**（当前证据）。S6 即使被触发也只是 MWF 进程内的堆破坏，而其入口不在媒体面 |

---

## 1. 库画像

| 项 | 值 |
|---|---|
| 文件 | `libSysDef.so`，6,041,256 B |
| SHA-256 | `aecd13723a76704f21a42b6e9b0e99684a677997ad9eb0e16c93c9a69a6b97b5` |
| 类型 | ELF64 AArch64 `DYN`，stripped，BuildID `a20e65a11d952b53e4eaabc7fafabc50691c1e6f` |
| SONAME / NEEDED | `libSysDef.so` / **仅 `libc.so.6`** |
| 导入符号 | 3 个：`puts`、`__cxa_finalize`、`__gmon_start__`（`.rela.plt` 共 72 B） |
| 重定位 | `.rela.dyn` 152 条 = 147 `RELATIVE`（指向自身 `.rodata` 名字串与 `.data.rel.ro` 表指针）+ 5 `GLOB_DAT`；`.rela.plt` 3 条（`puts`/`__cxa_finalize`/`__gmon_start__`），合计 155 |

段布局（注意 `.text` 与 `.data` 的比例）：

| 段 | VMA | 大小 | 内容 |
|---|---|---|---|
| `.text` | 0x1700 | **0x194 (404 B)** | 11 个取值器 + crtstuff |
| `.rodata` | 0x18a4 | 0x1b15a (110,938 B) | 版本串 + 名字串 + `scm_refTbl` |
| `.data.rel.ro` | 0x2d698 | 0x750 | `m_objTbl` / `m_pinTbl` / `m_cateTbl`（指针表） |
| `.data` | 0x2e018 | 0x5a4708 (5,916,424 B) | `sm_refTbl`（抑制因子掩码表） |

### 1.1 导出符号（`.dynsym`，18 项）

```
DefInh::GetFeatureIdMax()      -> 7744
DefInh::GetFactorTblMax()      -> 191
DefInh::GetFactorIdMax()       -> 6110
DefInh::PrintVersion()         -> ret（空实现）
DefInh::scm_versionE           -> " 0.21 "
DefInh::sm_refTbl              -> 0x2e020, 0x5a4700 B (.data, RW)
DefRsrc::GetRsrcMgrCount(AcsrId_t)            -> 表内 1 字节
DefRsrc::GetRsrcMgrId(AcsrId_t,u32,u16*,u16*) -> 表内 1 个 u16 拆成两个字段
DefRsrc::GetRsrcMgrCount / PrintVersion / scm_refTbl(0x1a884 B) / scm_versionE
MWF::MwfTbl::GetObjectTableCount()   -> 43      m_objTbl   1056 B
MWF::MwfTbl::GetCategoryTableCount() -> 33      m_cateTbl   528 B
MWF::MwfTbl::GetPinTableCount()      -> 12      m_pinTbl    288 B
```

### 1.2 表结构（`evidence/tables.py` 实测，非推测）

| 表 | 步长 | 条数 | 布局 |
|---|---|---|---|
| `sm_refTbl` | **0x2fc = 764 B** | **7744**（× 764 = 5,916,416，与符号大小精确吻合） | `u32[191]` 抑制因子位掩码；4958/7744 条非零，共 204,101 个置位 |
| `scm_refTbl` | **202 B** | **538**（× 202 = 108,676，精确吻合） | `u16[101]` 资源管理器条目 + `[200]`=count(u8) + `[201]`=pad；count 分布 {0:35, 1:427, 2:45, 3:13, 4:11, 5:3, 6:3, 7:1}，**无一超过 101** |
| `m_objTbl` | 24 B | 43 + 1 终结符 | `{u32 id, pad, char* name1, char* name2}`；第 44 条是 `{0,"CATEID_UNKNOWN",NULL}` 终结符，`GetObjectTableCount()` 返回 43 与之一致（见 S7） |
| `m_cateTbl` | 16 B | 33 | `{u32 id, pad, char* name}`，`0x0/0x1/0x2/0xffff/0x1000…0x6112` |
| `m_pinTbl` | 24 B | 12 | `{u32 0x2001..0x200c, pad, name, name}` |

`sm_refTbl` 的 `7744 × 764` 与 `GetFeatureIdMax()=7744`、`GetFactorTblMax()=191`（191×4=764）三者自洽；
`GetFactorIdMax()=6110 < 191×32=6112` 也与"191 个字 = 6112 个因子位"自洽。**表几何本身没有 off-by-one。**

---

## 2. 谁在用它（输入面的真实来源）

对整机 runtime 全部 ELF 做 `reloc + dynsym` 扫描（`evidence/consumers.txt`）：

| 模块 | 引用 |
|---|---|
| **libMWF.so** | `sm_refTbl`(GLOB_DAT 0x63f60)、`m_objTbl`(0x63fa8)、`m_pinTbl`(0x63d28)、`m_cateTbl`(0x63e48)，以及 6 个 `Get*Count/Get*Max` 的 JUMP_SLOT |
| bin/crypter.elf | `R_AARCH64_ABS64` 指向 `m_pinTbl`（0x12010），启动期静态表 |
| libSysDef.so | 自身的 `scm_refTbl` GLOB_DAT（0x2dfd8，供两个取值器用） |
| libObj/appFw/libUsbControl 等 15 个模块 | 只引用 **`DefRsrc::AcsrId_t` 这类类型级符号**（`RsrcAcsr(MgrId_t,...)` 构造函数），不碰数据表 |

其他 30+ 处"名字里带 SysDef/DefInh/MwfTbl"的命中都是 `libSysDef.so` 作为**按名加载模块**出现在字符串表里
（如 `lib/libIMDB.so` 的 `.rodata` 0xadca，紧邻 `libMWF.so` / `MWF_Init` / `libi2cuipc.so`）。

**关键点：全镜像中 `GetRsrcMgrId` / `GetRsrcMgrCount` 只有 libMWF 在用，`sm_refTbl` 只有 libMWF 在读（3 条指令），
没有任何模块写这两张表。** `scm_refTbl`/`sm_refTbl` 虽然分别落在 `.rodata`（RO）和 `.data`（RW），
实际是"只读数据"；libMWF 的 GOT 槽（0x63f60 等）位于 `GNU_RELRO` 0x62b98..0x64000 内，也不是可写劫持点。

### 2.1 卡数据会不会变成 index？

把 id 送进这些取值器的三条路径都核了：

1. **编译期常量**：`RsrcMgr(MgrId_t,u32)` / `RsrcAcsr(AcsrId_t,...)` 的调用点全是立即数
   （`MgrId_t`：`libUsbControl` 0xf9/0xfa、`libObj` 0x49/0x7c；`AcsrId_t`：`libUsbControl` 0x3c/0x2a/0xd4），
   全落在表范围内（`AcsrId ≤ 537`，`MgrId ≤ 2047`，实测表内最大 mgrId = 250）。
2. **枚举常量**：`ChangeInhFactorStatus(FactorId_t,bool)` 的外部调用点全为立即数
   （libObj 955/64/863、libgps_rsrc 998、`libWlanResource` 988、`libInfraIPsec` 4954、`libInfraAirplaneMode` 995）。
   唯一例外：`libObj` 0xe8de8/0xe8df0/0xe8e20 处该 id 是**函数入参**（`mov w20,w1`），属未闭合项（见 §5）。
3. **调试 CLI**：`InhMcmd::ChangeInhFactor` 用 `StrDecToUInt32(argv[1])` → 见 S6。

**没有一条路径把卡上文件内容当作 id。** libSysDef 里也不存在"导入设置"的解析代码。

---

## 3. 扫描方法与覆盖面

1. **全量指令枚举**：因 `.text` 只有 404 B，直接 `objdump -d` 全库手工读完
   （`evidence/libsysdef-text-full.disasm.txt`，295 条指令含 `.plt`），
   逐条确认没有任何解析/复制/分配行为。这是"扫描命中为 0"的直接证据，而不是扫描器漏报。
   另机器核验：`.text` 内**无任何循环**（3 条反向 `b` 全是尾调用：`0x170c b __gmon_start__@plt`、
   `0x17d0 b register_tm_clones`、`0x1878 b puts@plt`），`.text` 本体共 130 条指令。
2. **模式扫描**：`evidence/scan.py`（capstone 5.0.7）实现任务要求的四类模式
   （P1 `mul`/`madd` 后 12 条内出现复制或写；P2 复制函数调用；P3 变长 `alloca`；
   P4 `ldrh/ldrb` 计数后 8 条内 `strh/strb [xN,xM,lsl]`）。
   - 对 libSysDef：295 条指令，**命中 2 条**，且两条就是 S1/S2 两个取值器本身
     （`madd x0,x0,x2,x1` @0x1804、`mul x0,x0,x5` @0x181c）；人工复核：它们紧跟的 `strh`
     写的是调用方出参 `[x2]/[x3]`，不是表内。
   - **扫描器自检**（防止"工具坏了所以 0 命中"）：同一脚本对 `libMWF.so` 0x26000–0x29000
     报出 9 条命中（`evidence/scan-libmwf-selfcheck.txt`），证明规则有效。
3. **消费方定位**：按 `.rela.plt` 顺序反推 PLT stub 地址 → `evidence/plt_map.json`
   （`GetRsrcMgrCount`@0x222e0、`GetRsrcMgrId`@0x23010、`GetFactorTblMax`@0x217d0 等），
   再穷举 `bl` 找出 7 处 `GetRsrcMgrCount`、6 处 `GetRsrcMgrId`、18 处 `GetFactorTblMax` 调用点。
4. **人工按原指令复核**：S1–S6 每条都给出反汇编（§4），没有只靠反编译器输出的结论。

---

## 4. 命中表 + 逐条原指令复核

| # | 位置 | 分类 | 边界检查 | 可达性 |
|---|---|---|---|---|
| S1 | `libSysDef!DefRsrc::GetRsrcMgrCount` 0x17f4 | OOB **读** | **无**（`sxtw` + `madd`，id 可为负） | libMWF 传常量，不可达 |
| S2 | `libSysDef!DefRsrc::GetRsrcMgrId` 0x1810 | OOB **读** | **无**（id×101+idx，两参数都无上界） | 同上 |
| S3 | `libMWF!InhInfo::IsFeatureInhibited` 0x26e64 | OOB **读** | 有检查但**有符号**，负 id 绕过 | 调用方传枚举常量 |
| S4 | `libMWF!InhInfo::SubMakeInhFactorMsg` 0x26bf4 | OOB **读** | **无** | 同上（S3 的下游） |
| S5 | `libMWF!InhInfo::GetInhTblValue` 0x270f8 | OOB **读** | 循环有界，**末次取值无界** | 同上 |
| S6 | `libMWF!InhMgr::ChangeInhFactorStatus` 0x27fc0/0x27fe4/0x2800c | 堆 OOB **读改写** | **无** | 仅 debug monitor CLI；libObj 参数路径未闭合 |
| S7 | `libMWF!MwfTbl::CateId2CateName`/`ObjId2ObjName` 0x287fc/0x288f4 | — | **有界** | 非漏洞 |
| S8 | `crypter.elf` ABS64 → `m_pinTbl` | 静态数据引用 | — | 非漏洞 |

### S1 `DefRsrc::GetRsrcMgrCount` — 0x17f4（OOB 读，库内）

```
17f4: adrp x1, 0x2d000
17f8: sxtw x0, w0            // id 符号扩展：负 id 变成负偏移
17fc: mov  x2, #0xca         // 202 B/条
1800: ldr  x1, [x1,#4056]    // scm_refTbl (GLOB_DAT 0x2dfd8)
1804: madd x0, x0, x2, x1
1808: ldrb w0, [x0,#200]     // 返回 [base + id*202 + 200]
180c: ret
```
边界检查：**无**。有效 id 应为 0..537（538 条），实际接受任意 32 位有符号值。
效果：读越界 1 字节并把它当"条目数"返回（0..255），值会被上层当作循环上界。

### S2 `DefRsrc::GetRsrcMgrId` — 0x1810（OOB 读，库内）

```
1810: sxtw x0, w0            // AcsrId_t id
1814: mov  x5, #0x65         // 101 个 u16/条
1818: adrp x4, 0x2d000
181c: mul  x0, x0, x5        // id*101（64 位，负 id 为负）
1820: ldr  x4, [x4,#4056]    // scm_refTbl
1824: add  x0, x0, w1, uxtw  // + idx（无符号）
1828: add  x1, x4, x0, lsl #1
182c: ldrh w0, [x4, x0, lsl #1]  // 读
1830: ubfx x0, x0, #0, #11       // 低 11 位 = rsrcMgrId
1834: strh w0, [x2]              // 写出参 1（调用方栈变量）
1838: ldrb w0, [x1,#1]
183c: ubfx x0, x0, #3, #5        // bit3..7 = rsrcNum
1844: strh w0, [x3]              // 写出参 2
```
边界检查：**无**（`id` 和 `idx` 都无上界）。两条 `strh` 的目标是调用方传入的 `u16*`，**不是表**，
所以本函数没有库内可控写。
调用方 `libMWF!RsrcAcsr::SubGetValidRsrcMgrNum`（0x3a330）的循环上界正是 S1 的返回值
（`GetRsrcMgrCount(...) & 0xff`），所以 S1 的脏值会把 S2 的 `idx` 推到 255：**当 `id` 本身合法、只有
count 被读脏时**，读取仍在 108 KB 表内（只是泄了相邻记录的内容）；**当 `id` 也越界（尤其为负）时**，
`ldrh` 的地址可落到该段之外 → 信息泄露或 SIGSEGV。

### S3 `InhInfo::IsFeatureInhibited` — 有符号比较（OOB 读）

```
26e60: mov w0, #0x1e3f       // 7743 = GetFeatureIdMax()-1
26e64: cmp w21, w0           // w21 = featureId
26e68: b.gt 26eb4            // 有符号 >，负数直接放行
```
`b.gt` 是**有符号**判断：`featureId = -1` 满足 `-1 <= 7743`，继续进入 `GetInhInfo(-1)`。
若 id 来自外部就会变成"负索引读"。现状：所有调用方传 `DefInh::FeatureId_t` 枚举常量。

### S4 `InhInfo::SubMakeInhFactorMsg` — featureId × 764 无上界（OOB 读）

```
26be8: mov x1, #0x2fc        // 764
26bec: ldr x2, [x2,#3312]
26bf4: mul x0, x0, x1        // featureId * 764，无上界
26bfc: ldr x1, [x1,#3936]    // sm_refTbl
26c04: add x5, x0, x1
26c08: ldr w0, [x0, x1]      // 读 base[featureId*764]
26c2c: ldr w1, [x5, x4, lsl #2]   // 读 191 个字
```
id 在入口被 `mov w25,w0` 零扩展，故最大偏移 0xffffffff×764 ≈ 3.2 TB → **必然 SIGSEGV**（DoS），
不会是"可控的小偏移读"。呼叫链：`IsFeatureInhibited`(S3) / `GetInhInfo` → 本函数。

### S5 `InhInfo::GetInhTblValue` — 末次索引无界（OOB 读）

```
27054: mov  w23, w1          // a1 = 因子序号，调用方给
...
270c8: cmp  w22, w1          // 循环按 GetFactorTblMax()=191 有界
270cc: b.ls   270e8
...
270f8: ldr  w19, [x0, w23, uxtw #2]   // 但最后一次取值用未校验的 a1
```
`a1` 只被当作 `uxtw` 索引，**全函数没有任何 `cmp w23,…`**：`a1 ≥ 191` 即读 `sm_refTbl` 之外
（`a1` 最大 0xffffffff×4 ≈ 16 GB 偏移）。同样只有外部给怪值时才有意义。

### S6 `InhMgr::ChangeInhFactorStatus` — 未校验 factorId 的堆读改写（最强）

```
27fb0: negs w4, w19            // w19 = factorId
27fb4: and  w23, w19, #0x1f
27fbc: sdiv w22, w19, #32      // 字索引 = id/32（有符号）
27fc4: mov  w4, w23
27fe0: ldr  x0, [x20,#16]      // m_factorTbl 指针（InhMgr 内 764 B 堆缓冲）
27fe4: ubfiz x19, x22, #2, #32 // 字节偏移 = (id/32)*4（32 位截断，可绕回）
27fec: bl   pthread_mutex_lock
28000: ldr  w3, [x0, x19]      // 读
2800c: ldr  x1, [x20,#8]       // 第二块 764 B 缓冲
```
完整版（反编译 + 原指令对照）见 §A。语义：`tbl[id/32] |= 1<<(id%32)`（另一块只置位，不比较）。
缓冲由 `InhMgr::InhMgr`（0x27e54）按 `GetFactorTblMax()<<2 = 764 B` 分配，**函数内没有任何上界比较**。
`id` 是 `u32`，`sdiv` 后索引可为负 → 可写到缓冲**之前**；`ubfiz … #32` 使偏移在 4 GiB 内回绕。
即：**在 MWF 堆上任意 ±4 GiB 位置做 1 bit 置位/清零（32 位读改写）**。

可达性（三重核验）：
1. 唯一的非常量入口是 `InhMcmd::ChangeInhFactor`（0x27aa4）：
   `argv[1]` → `StrUtil::StrDecToUInt32` → 直接送进本函数，**无范围检查** → 命令文本形如 `Inh ChangeInhFactor <id> <true|false>`。
2. monitor 的命令表来自 `MonLib::MonCmdAdd("Inh", …)`（`InhMcmd::Init` 0x27d14），
   而 monitor 的 I/O 后端是 `MonDrv::Init`（0x40ea4）：`open("/dev/mem")` + `mmap` 物理
   `FixedAreaTop+0x53400`，8192 B 环形队列（`MonQueue`）。输入来自该共享内存，**不是文件、不是网络 socket**。
3. 全镜像**没有任何模块**调用 `MonLib::MonSetUserFunc`（把它绑定到 tty/socket 的钩子），
   `MonLib::ConPutStr/MsgNewLine` 等只是转到 `MonDrv`。所以这条链在当前镜像里的实际可达性取决于
   那块物理 monitor 缓冲由谁写（不是卡数据；进一步闭合需要设备侧证据，本 worker 未执行）。

> 结论口径：S6 是"真漏洞原语（缺少边界检查的堆 OOB 写）"，但**入口是调试通道**，与 SD 卡文件无关，
> 因此不构成本次审计要找的"卡文件 → 写 → 控制流"链。

### S7 `MwfTbl` 名字查找 — 有界（非漏洞）

```
ObjId2ObjName(id):  if (0 <= id && id < GetObjectTableCount()) 读 tbl[id].name
                    else 读 tbl[GetObjectTableCount()].name   // = 第 44 条终结符
CateId2CateName(id): 依次线性搜 objTbl(43) → pinTbl(12) → cateTbl(33)，每轮先比 count 再取
```
`m_objTbl` 的 44 条里最后一条是 `{id=0, "CATEID_UNKNOWN", NULL}`：`ObjId2ObjName` 越界时返回该条的
`name2`（即 NULL，glibc `%s` 打成 `(null)`），`CateId2CateName` 按 id=0 命中它返回 `name1="CATEID_UNKNOWN"`。
`GetObjectTableCount()=43` 与这 1 条终结符配套 —— **设计如此，不是 off-by-one**。

### S8 `crypter.elf` 的 ABS64 — 非漏洞

`bin/crypter.elf` 0x12010 处 `R_AARCH64_ABS64 → MwfTbl::m_pinTblE`，是启动期解密组件里的静态表引用，
无运行时输入。

---

## 5. 明确回答与未闭合项

**libSysDef 是否存在"文件内容 → 可控写 → 控制流"的链：不存在。**
- 库内无文件输入、无复制、无分配、无循环（§1/§2 已给出 295 条指令的全量证据）；
- 库内唯一的写是 `strh` 到调用方出参；
- 唯一的写原语（S6）在 libMWF，入口是物理共享内存的调试 monitor。

**只有 OOB 读的地方**：S1–S5。它们的语义影响是"读到错的 id/掩码"，会让
`SubGetValidRsrcMgrNum` 取到乱值、`GetInhTblValue`/`SubMakeInhFactorMsg` 读到相邻记录；
大 id 时是跨段读 → SIGSEGV（DoS，且需要外部先给出怪 index）。

**未闭合（本 worker 未执行，留给后续）**：
1. `libObj` 0xe8de8/0xe8df0/0xe8e20：`ChangeInhFactorStatus` 的 factorId 是**函数入参**（`mov w20,w1`），
   属 `ObjAvAdjCtrl` 系列静态函数（`ObjAvAdjCtrl_UnregisterCommand+0x79dc` 附近）。需要单独审 libObj，
   确认该入参是否能被 ObjMsg 参数（`osal_valloc_msg_wait` 那条 IPC）或设置导入路径污染 → 若能，则 S6 从
   "调试通道"升级为"IPC 可达"。
2. monitor 物理缓冲（`FixedAreaTop+0x53400`）的写入方：需要设备侧/内核侧证据才能断言"完全不可从外部触发"。
   本次只能证明"不是文件、不是 socket、镜像内无人绑定 MonSetUserFunc"。
3. 未审 `libMWF` 内 18 处 `GetFactorTblMax()` 消费点中与 ObjMsg 解析相邻的分支（本方向已裁到与
   SysDef 表索引直接相关者：0x26b80 / 0x27038 / 0x274d4 三处真正读写表内容；其余 15 处未逐一展开
   （抽样看是作 `ParamArray_Template` 尺寸与循环上界，如 0x26298 / 0x26be0）。

---

## 6. 证据清单

`sysdef/evidence/`（合计 ≈ 460 KB，无大文件）：

| 文件 | 内容 |
|---|---|
| `libsysdef-text-full.disasm.txt` | 全库反汇编（295 条指令，含 `.plt/.init/.fini`），S1/S2 的原文 |
| `libsysdef-strings.txt` | `.rodata` 全部 136 个可打印串（证明无路径/格式串） |
| `libsysdef-rodata.hexdump.txt` | `.rodata` 十六进制（423 KB） |
| `libsysdef-dyn-reloc.txt` | dynamic + 152 条重定位 |
| `tables.py` / `tables.out.txt` | 5 张表的解析脚本与输出（步长/条数/终结符/count 分布） |
| `scan.py` / `scan-libsysdef.txt` / `scan-libmwf-selfcheck.txt` | capstone 模式扫描 + 非空自检 |
| `plt_map.json` | GOT 槽 → PLT stub 映射（消费方定位用） |
| `consumers.txt` | 整机 ELF 的 SysDef 符号引用扫描 + 四个关键文件的 SHA-256 |

审计性质：只读。未运行 VM/真机，未修改 `original-usr/**`，未使用 `/tmp`。

### 附 A：S6 完整语义（反编译，已与上表原指令逐句对照）

```c
void InhMgr::ChangeInhFactorStatus(this, u32 id, bool on) {
  /* 先给内部订阅者投递 {id, on}（osal_snd_msg 0x1480453） */
  w22 = id / 32;                 // 27fbc: sdiv w22, w19, #32
  byte = (w22 << 2) & 0xffffffff;// 27fe4: ubfiz x19, x22, #2, #32   ← 32 位截断
  lock(this[2] + 8);
  this[1][byte/4] |= bit(id);              // 只置位
  v = on ? (this[0][byte/4] | bit(id)) : (this[0][byte/4] & ~bit(id));
  this[0][byte/4] = v;                     // 读改写
  unlock();
}
```
两块缓冲各 764 B（191 u32），`id` 无校验 → 堆越界读改写。
