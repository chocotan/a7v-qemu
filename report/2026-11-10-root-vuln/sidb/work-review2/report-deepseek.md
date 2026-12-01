# SIDB→GOT→system 链对抗性重审 — D1..D5 深挖报告

日期: 2026-11-18
审查员: deepseek worker (独立工具验证, 未采信证据包结论)
目标库: `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so` (4758576 B)
工具: readelf (-l/-d/-S/-r/-Ws), python3+capstone 5.0.7 (`PYTHONPATH=analysis/sd-security-audit-20261106/m5-gstreamer/test-deps`), 自写 `mdis.py`/`pltsym`/`lib.py`/`xr3.py` 位于 `work-review2/tmp/`
**turn limit 截断**: D4(几何/ASLR) 与 `mpr::_LoadMXF` 调用点未做完; 相关段落明确标注 "未验证", 未做动态验证。

---

## 0. 结论速览 (TL;DR)

| 原支柱 | 本次独立验证结果 |
|---|---|
| 1 零扩展 (offset∈[0,4GB), 不能负) | **成立** (0x1f23d0 `mul w0,w24,w0` 为 32 位乘, 结果零扩展) |
| 2 read-before-write 保护 | **mechanism 成立, 保护力被高估**: 只保护"目标页未映射"。载入扫描(0x20ea3c)同样只按**已分配位**下钻, 稀疏位图可使扫描直接跳到目标 index, 不需要走过中间 1.5GiB → 只要目标页映射即可 |
| 3 池自包含/自扩张 | **推翻**: 无 realloc/mremap/mmap 扩张路径 (唯一 posix_memalign 在 sidb::Init 0x1f3d98, 尺寸常量 0xa00000)。另外新发现第二条池尺寸 `malloc(0x17d00)` (Init 0x1f3d38), 池可能只有 **97.5KiB** |
| 4 几何 (+0x61de8000 恒定) | **未验证** (未做动态; 仅给出静态论证与检验方法) |
| (隐含) "GOT 只读 → 覆写不可达" | **推翻**: 无 DT_BIND_NOW, PT_GNU_RELRO 只到 0x429000, `.got.plt`=[0x428fe8,0x42db30) 末尾并不在 RELRO 内, `system@got=0x42C368` / `strnlen@got=0x42D4B0` **可写** |

**裁定: 原 "95% 不可达/关闭" 应当降级 (downgrade), 不能维持。** 建议新置信度: **链完全不可利用 ≈ 55%**(即"存在可利用路径"约 45%), 相对原 95% 下降 40 个百分点。剩余 4 个未闭合缺口见 §7。

---

## D1. `sidb::Load` (0x20e65c, 2608B) 逐块审计

### D1.1 函数骨架 (全部由 capstone 反汇编核对)

```
0x20e65c  prologue; args: w0=slot, w1=driveLetter, x2=devPath(str*), x3=mountPath(str*), w4=flag5(→w24), w5=flag6
0x20e6c8  and w24,w4,#0xff          ; ★ 路径选择位 A
0x20e67c  and w0,w5,#0xff → [sp+0x68] ; 次要标志位
0x20e6e8  bl 0x1e8a70               ; 事件通知
0x20e714  bl mpr::msidconv::Set     0x20e720 msidconv::GetSlotID → w21 = slot(归一化)
0x20e758  if [global 0x427d40] == slot → 0x20f054 (提前返回/拒绝分支)
0x20e8b0  x26 = global[0x428920] 状态数组; w0 = state[slot]
0x20e8b8  cmp w0,#2 ; b.ne 0x20ea90        ; ◀── 分叉点 S
0x20e8c0  cbnz w24 → 0x20eb14              ; ◀── 分叉点 A (仅 state==2 时可达)
   ── 路径 B: 0x20e8c4..0x20e930 (见 D1.3)
0x20e9cc  state[slot] = 3
0x20e9d4  ... 初始化循环变量 ...
0x20ea3c  ◀── 记录扫描循环头 (idx = w22, 0 .. [pool+0x44])
0x20eee8/0x20ef38/0x20ef88/0x20efc8  ◀── 4 个按记录类型(0..3)分派的分支(跳表 0x3771bc)
0x20ef14  idx++ ; b 0x20ea3c
0x20ee3c  ◀── 扫描结束: 头一致性收尾
0x20eea8  sidb::Init 辅助 (bl 0x1f3a68, umaddl w21*0x30)
0x20eee4 → 0x20e988: 返回码收尾
0x20f054  [0x427d40]==slot 且 GetSlotID==-1 → 0x403; 否则 0x403/0x405
```

跳表实测 (`adr 0x20ea90` + sxth×4):

| 类型 | 目标 |
|---|---|
| 0 | 0x20eee8 (读出 slot/id 字段, 计 w26/w25/w24/计数器) |
| 1 | 0x20ef38 (取字符串, strnlen≤0x106, string_hash, sidbhash::regist) |
| 2 | 0x20ef88 (取二进制, 0x94620, binary_hash, regist) |
| 3 | 0x20efc8 (16 个数组子项, 0x8f260, regist) |

### D1.2 两条读路径的区别与汇合点

**路径 A — "整文件读" (正常路径)**
```
0x20ea90  cmp w24,#0
0x20ea98  mov x26,#0xa00000        ; 10 MiB
0x20ea9c  csel x26, x1(=0x10000), x26, ne   ; w24!=0 → 只读头 64KiB
0x20eaa4  if state!=0: close(handle); state[slot]=0
0x20eabc  bl 0x90f90 / 0x20eb00 bl 0x8e8d0   ; 打开文件、绑定句柄
0x20eb24  state[slot] = 1
0x20eb38  loop: Fsys_Read(handle, pool, x26)      <-- 目标缓冲 = pool 基址, 上限 = x26 (≤0xa00000)
0x20eb4c..0x20eb64  累加 x3; x3<x26 → 继续
0x20eb68..0x20eb74  cmp x3,#0x10000; ands w25,w24,ne ; w24==0 或 x3==0x10000 → 0x20ebfc
0x20ebc0  EOF 且 x3>0xffff → 0x20eb68; x3<=0xffff → 0x407
0x20ebfc  cbnz w24 → 0x20ec34      ; w24!=0 → 跳过"总长一致"检查
0x20ec00  ldrsw x0,[x19,#0x2c] ; cmp x0,x3 ; b.eq 0x20ec34 ; 否则 0x404+错误 0x409
0x20ec34  ◀── 汇合点 V (头校验)
```
→ 路径 A 的读长度被 x26 硬限, **不可能溢出池**; 且 w24==0 时强制 `[pool+0x2c] == 实际读到字节数`。

**路径 B — "只读记录区" (state==2 且 w24==0)**
```
0x20e8c4  x24 = 句柄表
0x20e8cc  ldr w25,[x19,#0x2c]       ; ★ w25 = [pool+0x2c] (上一个头里的"文件总长", 文件控制)
0x20e8d4  x1 = 0x10000
0x20e8dc  bl Fsys_Seek(handle,0x10000,SEEK_SET,0)     ; 0x91680 = Fsys_Seek
0x20e8e0  cbz w0 → 0x20e914 ; 否则错误 0x401
0x20e914  x1 = pool + 0x10000
0x20e918  sub w25,w25,#0x10000      ; ★ 长度 = [0x2c]-0x10000, 32 位
0x20e920  w2 = w25
0x20e924  bl Fsys_Read(handle, pool+0x10000, w25)     ; ★★ 无池大小校验, 无上限
0x20e928  sxtw x1,w0 ; 0x20e92c cmp x1,w25,uxtw ; b.eq 0x20e9cc ; 否则 0x404
0x20e9cc  state[slot] = 3 ; 直接进入扫描循环
```
→ 路径 B 的读: **无池上限、无 `[0x2c]` 与文件实际大小的一致性校验、且完全跳过汇合点 V 的全部头校验**。长度只因 `w25` 是 32 位而截到 <4GiB, 实际可写 offset 范围 = `pool+0x10000 .. pool+0x10000+([0x2c]-0x10000)`。

**两条路径真正的汇合点**: 0x20e9d4 (扫描循环初始化) 与 0x20ec34 (仅路径 A 经过的头校验)。即路径 B 与路径 A 在**校验之后**才汇合。

### D1.3 头字段 (0x10000 字节) 的使用点与约束

`[pool+0x2c]` 文件总长:
- 路径 B 读长度 (0x20e8cc/0x20e918) — **无上限** (仅 32 位自然截断)。
- 路径 A 一致性 (0x20ec00) — `sxtw` 后有符号比较; `[0x2c]` 必须等于实际读入字节数 (≤0xa00000)。
- 结论: 在"一次 Load 成功"的语义下 `[0x2c]≤0xa00000` 被间接约束; 但在路径 B **完全不受约束**。

`[pool+0x30]` recsize:
- **Load 内 0 次读取** (全函数仅出现在 Create*/Select/Conv* 等)。→ **载入时零校验**。
- 唯一 recsize 合理性检查在全库的 `sidb::CreateDBFile` (0x20f198-0x20f1ec): `cmp w0,#0x9f; b.ls 拒绝` → **recsize ≥ 0xa0 (160)**, 且 `recsize ≥ 各类型尺寸`, 且 `总长 ≥ recsize*count+0x10000`, 且 `count & 0x3f == 0`。这是**建库时**的检查, 与插卡载入无关。
- ⇒ 证据包中 "R≤43 使 DB 无效" 的常数**错误**(真实常数 0xa0), 且该检查**不作用于 Load**。

`[pool+0x38]` chunk cap:
- 仅 `CreateStringRecord 0x1f22e8` 使用, 功能 = `w20 = min([0x38]-1, remaining)`, 该值最终成为 `__strncpy_chk` 的第 3 参 (len)。
- Load 内 **0 次校验**。fortify 第 4 参 = 0x94 (148, 目的对象大小) ⇒ 攻击者必须令 `[0x38] ≤ 149` 才不触发 `__chk_fail` 中止 — 这是**唯一的隐含约束**, 而 `[0x38]` 由攻击者任意设定, 不构成障碍。

`[pool+0x44]` 位图上界 / 记录数:
- Load 扫描循环上界 (0x20ea3c `ldr w0,[x19,#0x44]`), 位计数循环上界 (0x20edb0), FindNextIndex 的取模基数。
- Load 内 **0 次范围校验** (不比对 0x9f0000/recsize 之类)。
- 与 `GetSpecInfo` 比对: 对外报告容量是**硬编码常量** 40000 / 9999 (`mov x0,#0x9c40; movk x0,#0x270f,lsl#32`), 与 `[0x44]` 无关 ⇒ 运行时不存在"按头字段算容量再校验"的路径。

`[pool+0x34]` 记录校验长度: 仅 Create*/Delete/Select 用; Load 内 **0 次校验**。
`[pool+0x3c44]` 游标 (证据包写作 `0x7c44`): 全库**没有任何 `#0x7c44` 访问**; 真正的 hint/cursor 是 `[pool+0x3c44]` (IssueUniqueId 0x1f1588/0x1f15c4 写, 三个 Create* 读后传给 FindNextIndex)。Load 内 **0 次校验**。
`[pool+0x28]` (u16): 唯一强校验 `cmp w25,#1; b.ne → 0x405` (0x20ec4c)。**但只在路径 A 生效**。

### D1.4 校验实际内容 (汇合点 V, 0x20ec34-0x20ed78)

```
0x20ec4c  [pool+0x28] == 1                         (u16 magic/version)
0x20ec70  CalcChecksum(pool+0x0000, 0x3ffc) == [pool+0x3ffc]
0x20ec80  CalcChecksum(pool+0x7c40, 0x3bc)  == [pool+0x7ffc]     ← "hint 块"
0x20ec94  CalcChecksum(pool+0x8000, 0x3ffc) == [pool+0xbffc]
0x20ecb0  CalcChecksum(pool+0xc000, 0x3ffc) == [pool+0xfffc]
0x20ed2c  for i in 0..15: CalcChecksum(pool+0x4000+i*0x400, 0x400) == [pool+0x7c00+4i]
0x20ee3c  局部变量与 [pool+0x3c80..0x3c8c] 四个计数比较 (不是范围校验, 仅决定是否重算)
```
- `CalcChecksum` (0x1ead70) 是**无密钥**的 CRC 类函数 (调用点全部是 `CalcChecksum(ptr,len)` 两参形式, 输出 mod 0xfffff... 常量 0x3ffc/0x3bc)。
⇒ **全部校验字段都在被校验区间之外或同区间内, 攻击者可自洽重算** ⇒ 头校验对"精心构造的文件"**不构成任何完整性障碍**。

**与 `[pool+0x2c]` 之外的 stat 关系**: 除 0x20ec00 的 `cmp x0,x3` 之外, Load 内**没有其它** `Fsys_Stat` / 文件大小交叉校验 (全函数无 Fsys_Stat 调用; 只有 Fsys_Seek 0x20e8dc 与两处 Fsys_Read 0x20e924/0x20eb48)。文件真实大小只通过"读到多少字节"(x3) 间接参与, 且仅路径 A 校验。

---

## D2. 全链可达性推演

```
插卡 → 挂载 → mpr::_Load → sidb::Load → 头/记录读入池 → 扫描 → (播放/更新) → sidb::Update
      → ConvRecordInfo2RecordStructure → CreateStringRecord/CreateBinaryRecord → 写原语
```

逐步通过条件:

| # | 步骤 | 证据 | 攻击者构造 | 阻断? |
|---|---|---|---|---|
| 1 | 卡被识别, `_Load` 触发 | `sidb::Load` 全库仅 2 个调用点: `mpr::_Load+0x3a0` (0xdfc48), `mpr::_LoadMXF+0x2c8` (0xe154c) | 正常 FAT/exFAT 挂载点 + MEDAPRO 目录 | 无 (机制性) |
| 2 | `Load` 路径选择 | 0x20e8b8 `state==2` | state 初值 0 → 走路径 A | — |
| 3 | 读入池 | 路径 A, x26=0xa00000 (`_Load` 传 w4=0, 见 0xdfc40 `mov w4,#0`) | 文件 ≤10MiB | 长度受限; `[0x2c]` 必须 == 实读字节数 |
| 4 | 头校验 | 0x20ec34-0x20ed78 | 自洽重算 4 个 + 16 个校验和 | **无** |
| 5 | 扫描 | 0x20ea3c: 仅对 `bitmap[0x4000+8*(i>>6)]` 的置位项读 `pool+0x10000+i*R` | 只置目标 index 一位 | 见下 D2.1 |
| 6 | 位图字越界 | 位图地址 = `pool+0x4000+8*(i>>6)`; i>393216 时已跑出 0x10000 头, 落在**记录区(文件字节)** | — | **无校验** |
| 7 | 写触发 | `CreateStringRecord` 仅被 4 个未命名局部函数调用 (0x1f25b0/0x1f2784/0x1f29d0/0x1f2b24, 均在 0x1f24dc-0x1f2b68 的 "string 参数 setter" 包装里) | 需要 DB 内有一条记录被 Update 流程选中 | ⚠ **未闭合**: 未证明插卡/播放会自动进入 Update |
| 8 | 写原语 | 0x1f23c0-0x1f2400 (见 D2.2) | idx/recsize 全控 | 仅 `__strncpy_chk` 148B fortify 上限 |

### D2.1 "记录区在载入后是否已是文件字节" — 是, 且可远大于 0x10000

- 路径 A 把整个文件 (≤10MiB) 从 offset 0 读进 `pool` 基址 (0x20eb38), 因此 `[0x10000, 文件长)` = 攻击者文件字节。
- 位图字地址 `pool+0x4000+8*(i>>6)`; 当 `i ≥ 393216` 时该地址 ≥ `pool+0x10000`, 即**位图已经延伸进记录区**, 其内容就是攻击者文件字节 (证据包 N4 前提成立)。
- 由此"位图自由位"可伪造在**任意 index**, 而扫描只为**置位**的 index 触碰记录区 ⇒ **载入扫描不要求中间地址映射**。这正是对支柱 2 的实质削弱:
  - 原说法: "ldrb 先崩, 排除未映射目标"。
  - 精确说法: 只需**(a) 目标页已映射**, (b) `FindNextIndex` 游标 `[pool+0x3c44]` 到目标之间的位全部置 1 (该区间可仅为 1~2 位, 因为游标本身可任意设定), (c) 位图读取区间 (`pool+0x4000 .. pool+0x4000+[0x44]/8`) 全部映射 (以 `[0x44]=25.7M` 计仅需 3.2MiB ≪ 10MiB 池)。
- 也就是说: **N3 成立, N4 的算术前提在结构上成立**。

对路径 B 的额外说明: 路径 B 在 `state==2` 且 `w24==0` 时执行, 但我实测 `mpr::_Load` 调用点传 **w4=0** (0xdfc40 `mov w4,#0`), 而 `state=2` 的唯一生产者是 `x26==0x10000` 的"只读头"分支 (0x20ec50 `cset`+2), 该分支要求 **w24!=0**。⇒ **N2 的无界读在代码上存在, 但要用它需要存在一个传 w24=1 的调用者**。全库只有 2 个调用点, `_Load` 已排除; `mpr::_LoadMXF` (0xe154c) **本轮未验证**(turn limit), 另需检查是否有其它写 `state[]=2` 的代码。**N2 可达性: 未证实**。

### D2.2 写原语精确形态 (0x1f23c0-0x1f2408)

```
0x1f23c0  ldr  w0,[x25,#0x30]        ; w0 = recsize (R), 文件控制
0x1f23c4  add  x1,x25,#0x10,lsl #12  ; x1 = pool + 0x10000
0x1f23d0  mul  w0,w24,w0             ; ★ 32 位乘 → 偏移 = (idx*R) mod 2^32, 零扩展
0x1f23d4  add  x27,x0,x1             ; x27 = pool+0x10000+idx*R
0x1f23d8  ldrb w2,[x0,x1]            ; ★ 写前读 (read-before-write)
0x1f23dc  bfxil w2,w3,#0,#4          ; w3 = 1 → 类型 nibble := 1
0x1f23e0  strb w2,[x0,x1]
0x1f23e4  ldr  x0,[sp,#0x68]         ; 已写出的字符数
0x1f23ec  mov  x3,#0x94              ; 148 = fortify 目的对象大小
0x1f23fc  bl   __strncpy_chk(x27+0xa, src, w26, 0x94)  ; w26 = min([0x38]-1, 剩余)
0x1f2408  strb wzr,[x26+0xa]         ; 尾 NUL
0x1f2414  strh w0,[x27,#8]           ; 2 字节
0x1f2388/0x1f243c  str w24,[x27,#4] / str w0=-1,[x27,#4]
0x1f236c  str w1,[pool+0x7c00+4*(idx>>13)]   ; 校验和 dword (最大落到 pool+0xFBFC, 仍在头内)
```
- 偏移上界 = 2^32-1 ⇒ 4GiB 可达性成立 (支柱 1 成立)。
- 覆盖窗口 = `[base+0xa, base+0xa+148]`, 外加 base+{0..1}, base+4..7, base+8..9 的小写 ⇒ 足以整体覆盖一个 8 字节 GOT 槽 + 邻槽。
- 内容 = ≤148B 的路径字符串 (无内部 NUL), 尾部有 NUL。
- 若 `[0x38]-1 > 148` 则 `__chk_fail` 直接 abort (进程终止, 非可控写) ⇒ 攻击者取 `[0x38] ≤ 149`。
- 附加别名写: `str w1,[pool+0x7c00+4*(idx>>13)]` 在 idx 很大时 (idx>>13 最大 8191) 仍落在 `pool+0xFBFC` 内, **不构成额外可达目标**, 也不会越过池。

---

## D3. RELRO 与写目标清单

`readelf -lW`:
```
LOAD  0x000000 0x00000 ... 0x40e6e8 R E
LOAD  0x40ebe0 0x41ebe0 ... filesz 0x07a8c4 memsz 0x16b128 RW
DYNAMIC 0x416dc0 0x426dc0
GNU_RELRO 0x40ebe0 0x41ebe0 filesz 0x00a420   → 覆盖 [0x41ebe0, 0x429000)
```
`readelf -SW`:
```
.init_array  0x41ebe0  0x00518
.fini_array  0x41f0f8  0x00008
.data.rel.ro 0x41f100  0x07cc0
.dynamic     0x426dc0  0x00230
.got         0x426ff0  0x01ff8   → 结束 0x428fe8
.got.plt     0x428fe8  0x04b48   → [0x428fe8, 0x42db30)
.data        0x42db30  0x6b974
.bss         0x4994a8  0xf0860   → 结束 0x589d08
```
`readelf -dW`: **无 BIND_NOW / FLAGS / FLAGS_1 条目** (31 项: NEEDED×7, SONAME, INIT/FINI, INIT_ARRAY(SZ), FINI_ARRAY(SZ), GNU_HASH, STRTAB, SYMTAB, STRSZ, SYMENT, PLTGOT=0x428fe8, PLTRELSZ=57744, PLTREL=RELA, JMPREL, RELA, RELASZ, RELAENT, VERNEED(NUM), VERSYM, RELACOUNT) ⇒ **lazy binding**。

结论:
1. PT_GNU_RELRO 只覆盖到 0x429000, 即 `.got.plt` 的**前 0x18 字节** (GOT[0..2]) 被只读; 其余 2406 个槽 (0x429000-0x42db30) **全程可写**。
2. `system@got = 0x42C368`, `strnlen@got = 0x42D4B0` 均在 `[0x429000, 0x42db30)` 内 ⇒ **可写**, 不在 RELRO 内。
3. `.rela.plt` 的 2406 条 `R_AARCH64_JUMP_SLOT` 里**含大量本库自身函数** (例: 第一条 `_ZStmiIN4sidb9FlushInfoE...`, `_ZN3mpr5Codec25SetUserInfoByForceEncStopEjh` 的符号值都是本库已定义地址) ⇒ `.got.plt` 同时是**内部函数指针表**。覆盖任一条 = 一次间接跳转劫持, 不必等 lazy 解析, 也可能在下次调用时直接跳。
4. 因此 **"GOT 覆写不可达" 这条闭合理由本身是错的 (基于错误的 RELRO 范围假设)**。

若假定 GOT 只读, 备选控制流目标 (静态枚举, 未逐一验证可达偏移):
- `.data.rel.ro` [0x41f100, 0x426dc0): 库内 vtable/函数指针表; RELRO 只读 ⇒ **不可写**, 需借助 `mprotect` (本库未导入) ⇒ 实际排除。
- `.init_array/.fini_array` [0x41ebe0, 0x41f100): RELRO ⇒ 排除。
- `.data` [0x42db30, 0x4994a8) 与 `.bss` [0x4994a8, 0x589d08): 可写。其中有 `gp_db`(证据包称 0x506040, 本审查未复核)、每槽对象表 `[0x4275e0+slot*8]` (池指针)、状态数组 `0x428920`、`0x427d40`, 以及 `.bss` 里的 `__stack_chk_guard` 副本(若有)。覆盖 `[0x4275e0+slot*8]` (池指针本身) 的后果: 后续所有 sidb 访问以攻击者值作基址 ⇒ **二次任意读写**, 比 GOT 更强的原语, 且同样在 4GiB 偏移算术范围内可达。
- 结论: 即使 RELRO 覆盖更广, 写目标也不缺; 原闭合不能靠 "无可写控制流目标" 支撑。

---

## D4. 几何验证 — **未验证 (turn limit)**

仅给静态线索, 不作为结论:
- `libmpr.so` 是 PIE 共享库, 由 `ld.so` mmap 进随机基址; 若设备启用了 `kernel.randomize_va_space=2` 且 blobs 未禁用, 每进程基址随机。
- 池由 `posix_memalign(0xa00000)` (Init) 或 `malloc(0x17d00)` 得到, 位于堆/独立映射。二者相对距离 = 取决于**分配顺序与 mmap 阈值**: 10MiB 超过 glibc 默认 `M_MMAP_THRESHOLD`(128KiB), 因此 `posix_memalign(10MiB)` 会走 **mmap** → 位置由内核在 `mmap_base` 向下分配决定, 与 ld.so 的库映射**同一区域**, 相对距离在**同一次启动/同一次分配序列**下是确定性的, 跨启动随机。
- 这正好解释 M1 的 "+0x61DE8000 恒定": 那是**同一 VM 会话内 10/12 次样本**的确定性, 不能外推为真机跨启动恒定。真机上必须重新测量, 且每次开机都变。
⇒ 攻击链对偏移的依赖: `idx*R` 必须精确命中目标槽; 若池与库相对基址随机, 则需要**信息泄露或概率爆破**。这是我没有能力在本轮关闭的缺口 (D4 未验证)。

---

## D5. 综合裁定

**原 "95% 关闭" 不成立, 建议降级。**

逐条对照证据包 N1-N5 与我自己的验证:

| 项 | 判定 | 依据 |
|---|---|---|
| N1 池固定 10MiB, 无扩张代码 | **确认 (部分修正)** | 全库 `posix_memalign` 仅 1 处 (0x1f3d98, Init); `realloc` 仅 `sidbhash::regist` (0x1e9ad0, 小块); `mmap` 7 处, sidb 区 (0x1e8000-0x223000) **0 处**; 无 `mremap` 导入。**修正**: Init 还有第二条分配路径 `malloc(0x17d00)`=97.5KiB (0x1f3d38), 条件 `[msidconv+0x7c] == [[0x427d40]]`; CreateDBFile 同样有 0x17d00/0xa00000 两分支 (0x20f23c/0x20f250)。⇒ 池**可能只有 97.5KiB**, 溢出到达邻近堆对象比到 GOT 近得多, 但目标变成堆布局而非 1.5GiB 外的库。 |
| N2 Load 无界读 | **代码确认, 可达性未证实** | 路径 B (0x20e8c4-0x20e930) 确无池上限、无一致性校验。但需 `state==2 && w24==0`; `mpr::_Load` 传 w4(=w24)=0 (0xdfc40), 而 state=2 只能由"只读头"(x26==0x10000, 需 w24!=0) 产生。**全库仅 2 个 Load 调用点, `_LoadMXF` 未验证** ⇒ 不能宣称可触发。 |
| N3 read-before-write 不保护已映射目标 | **确认** | 0x1f23d8 `ldrb` 只区分映射/未映射; 目标为 libmpr 已映射页时无保护。 |
| N4 idx×R 命中 GOT 算术可行 | **结构确认, 常量需修正** | `mul w0,w24,w0` 32 位、零扩展; `[0x30]`/`[0x44]`/`[0x3c44]` 载入零校验; R≥0xa0 只是建库检查。"R≤43 无效" 常数错误 (真实 160), 且不作用于 Load。fortify 上限 148 与证据包一致。 |
| N5 v15-v21 实验解释矛盾 | **倾向 (a)+部分重述** | 池 10MiB 无扩张代码是硬事实 ⇒ "hint→500MiB 池" 无代码依据。DEAD BEEF 落到文件 143MiB 偏移更可能来自: 池内从 0 起被 10MiB 文件字节填满后, 后续 `sidb::Flush` 把 `pool+0..[0x2c]` 写回文件 (即把最大 10MiB 的池内容回写, 而不是池扩张)。**具体 Flush 的写出长度本轮未逐指令核对** —— 此项标记未验证。 |

**新置信度**:
- 链完全不可利用: **≈55%** (原 95%)。
- "GOT 覆写目标可用" (目标存在性/可写性): 高, ≈95% (RELRO 分析确定)。
- "完整端到端可利用" (含触发与偏移确定): **≈45%**, 主要被 4 个缺口压低。

### 完整攻击链缺口清单 (按阻塞强度排序)

1. **写原语的触发者未证明**: `CreateStringRecord` 的调用者是 4 个未命名局部包装函数 (0x1f25b0/0x1f2784/0x1f29d0/0x1f2b24), 其上游是 `sidb::Update → ConvRecordInfo2RecordStructure` (0x20fd00 区)。**插卡/播放是否必然触达 Update, 本轮未证明**。这是最强的阻塞点: 若只能在"相机自己写库"时触达, 攻击者需先让相机对卡上记录执行一次更新 (例如删除/保护/拍摄), 门控仍存在但不再是"结构保护"。
2. **池尺寸二分** (`0x17d00` vs `0xa00000`) 未确定 A7M5 实机走哪条; 影响"最近写目标"是堆对象还是远处库。
3. **偏移确定性 (D4)** 未验证: 真机 ASLR 下 `idx*R` 无法盲命中 GOT, 需要 info leak 或同会话重放 (与 M1 的 QEMU 恒定不是一回事)。
4. **路径 B 可达性 (N2)** 未证实 (缺 `_LoadMXF` 调用点参数与 `state[]=2` 的其它写入者)。

### 对原结论的最终表述

原结论的四个支撑中, **支柱 3 (池自扩张) 与隐含的 "GOT 不可达" 已被推翻**, **支柱 2 的保护范围被高估**, **支柱 4 未被本轮支持**。仅支柱 1 完好。因此 "95% 不可达" 必须降级。但注意: 推翻"闭合理由"不等于证明"可利用" —— 缺口 1 (Update 触发) 与缺口 3 (偏移确定性) 仍是硬门槛, 所以也不应跳到"已可利用"。

---

## 附: 复现命令

```bash
export LANG=C LC_ALL=C
P=/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps
cd final/a7m5-re2/report/2026-11-10-root-vuln/sidb/work-review2/tmp
PYTHONPATH=$P python3 mdis.py 0x20e65c 0x20f090 "sidb::Load"     # 全函数
PYTHONPATH=$P python3 mdis.py 0x1f2248 0x1f24dc "CreateStringRecord"
PYTHONPATH=$P python3 scanmem.py                                  # 全库 alloc/mmap/realloc 调用点
PYTHONPATH=$P python3 grepimm.py "#0x44]" "#0x2c]" "#0x30]" "#0x34]" "#0x38]"
PYTHONPATH=$P python3 xr3.py sidb4Load                            # Load 的 2 个调用点
readelf -lW/-dW/-SW libmpr.so
```
