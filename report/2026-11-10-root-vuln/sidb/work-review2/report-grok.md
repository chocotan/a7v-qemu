# SIDB→GOT→system 对抗重审（grok）

对象：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`  
SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（与证据包一致）  
方法：`readelf -l/-d/-S/-s` + capstone 5.0.7 扫完整 `.text`（0x95ec0，741500 条，与 `filesz/4` 一致）+ `libInfraFsys.so` 的 `Fsys_Read`。未重跑 QEMU，未改库，未造卡。

裁定先说：**推翻原「95% 关闭」。** 四大支柱里「池自扩张」和「read-before-write 挡住一切已映射目标」不成立。`.got.plt` 的 `system` 槽在 partial RELRO 下可写，32 位偏移在证据包给出的 delta 下能落到该槽。但这不是已打通的 `system()`：写内容被路径格式化改写，且本轮没有动态确认插卡一定会走到 `Update`。关闭置信度从 95% 降到约 25%。

---

## N1. 池固定 10MiB，无扩张代码 — 确认

`sidb::Init`（`_ZN4sidb4InitERKNS_9initParamE` @ 0x1f3a9c）对真实媒体槽只分配一次固定块：

```
0x1f3d8c  mov  x0, x27          ; &out
0x1f3d90  mov  x2, #0xa00000    ; 10MiB，立即数，不读文件
0x1f3d94  mov  x1, #0x1000
0x1f3d98  bl   posix_memalign   ; PLT 0x912d0，全 .text 唯一调用点
0x1f3da0  ldr  x0, [sp, #0x78]
0x1f3da4  b    0x1f3d40         ; str x0, [x21]  存入槽指针
```

同函数的另外两条分配也是常量，且更小：

- 伪槽：`malloc(0x17d00)` @ 0x1f3d3c（`x28 = 0x7d00 | (1<<16)`）
- 伴随块：匹配盘符时 `malloc(0x320)` @ 0x1f3d70，否则 `malloc(0x3aa00)` @ 0x1f3dd0

全 `.text` 调用计数（PLT 解析：`plt = 0x8c840+32+rela_index*16`）：

| 符号 | 调用次数 | sidb 区 0x1e9000–0x223000 |
| --- | --- | --- |
| `posix_memalign` | 1 | 仅 0x1f3d98 |
| `mmap` | 7 | 0 |
| `mremap` / `brk` / `sbrk` / `mprotect` | 无导入 | — |
| `realloc` | 1 | 0x1e9ad0，旁边 `malloc(0x100)`，是 hash 桶不是池 |
| `svc` | 0 | 无直接 syscall |
| `sidb::Reallocate` | 2（0xdb944、0xe2398） | 函数本体 0x1eb784 **不分配** |

证据包漏掉的路径，核对后都不扩池：

- `operator new`（`_Znwm`）在 sidb 区有 18 处，含 0x1f3ecc / 0x1f3ee4。那是 `Init` 结束（0x1f3a9c+0x3f0=0x1f3e8c）之后的 C++ 对象，不把返回值写回 10MiB 槽指针。
- 7 处 `mmap` 都是 `x0=0`（内核选址）、`w2=PROT_READ|WRITE`，调用点在 0x1368f8、0x1814ec、0x25c34c、0x34fbe8、0x34fc8c、0x350090、0x363800。没有一处传入池指针，也没有 `mremap` 能把已有池拉长。
- 导出符号 `_ZN4sidb10ReallocateEj` @ 0x1eb784 只做状态检查和日志/IPC（`cmp w0, #3` 后返回 0 或 0x409），不调用 `malloc`/`mmap`/`posix_memalign`。名字是误导。
- `CreateDBFile` @ 0x20f250 用 `0xa00000` 做 `memset` 长度，不是重新分配。创建路径还有 `cmp w2, #0xa00000; b.hi fail`（0x20f190），新建文件也不能超过 10MiB。

结论：没有任何指令能把 `gp_db` 槽从 10MiB 扩到 144/200/500MiB。v21 的「hint 驱动池扩张」在这版二进制里没有对应代码。

## N2. Load 的 Fsys_Read 无池大小校验 — 机制确认，插卡路径到不了那条分支

`Fsys_Read` 自身（`libInfraFsys.so` 0x35c1c，0x220 字节）只拒绝 bit31：

```
0x35d28  tbnz  w22, #0x1f, error    ; length >= 0x80000000 才拒
0x35d84  bl    0x21d10              ; 长度原样下传
0x35d9c  bl    0x32004 → 0x264e0    ; PLT → PrFILE_fread
```

没有与 `0xa00000` 的比较。证据包写的「内核 `read` EFAULT」**未证实**：内层符号是 `PrFILE_fread`（JUMP_SLOT），实现不在 `original-usr/lib`。用户态 `fread` 风格拷贝碰到未映射页通常是 SIGSEGV，不是短读。两种语义都跨不过池和 libmpr 之间的空洞。

`sidb::Load`（0x20e65c）里和长度有关的是三条互斥路径。`w24 = w4 & 0xff`（0x20e6c8），即第 5 个参数。

**已知调用者都传 w4=0：**

```
mpr::_Load    0xdfc40  mov w4, #0 ; bl Load
mpr::_LoadMXF 0xe1544  mov w4, #0 ; bl Load
```

全库对 Load PLT（0x95440）只有这两处 `bl`，没有直调 0x20e65c。`original-usr/lib/*.so` 里只有 libmpr 带这个 mangled 名。

**w4=0 且 status≠2（插卡首次加载走这里）：** 读长被立即数封顶，缓冲是池基址，不是 `size-0x10000`。

```
0x20ea90  cmp   w24, #0
0x20ea94  mov   x1, #0x10000
0x20ea98  mov   x26, #0xa00000
0x20ea9c  csel  x26, x1, x26, ne     ; w24==0 → 请求 0xa00000
...
0x20eb3c  mov   x1, x19              ; buf = 池基址
0x20eb40  mov   w2, w26
0x20eb48  bl    Fsys_Read
0x20eb5c  add   x3, x3, w0, sxtw
0x20eb60  cmp   x3, x26
0x20eb64  b.lt  0x20eb38             ; 凑满 0xa00000 或读返回 ≤0
0x20ec00  ldrsw x0, [x19, #0x2c]     ; 文件头 size，有符号
0x20ec04  cmp   x0, x3               ; 必须等于实际读入字节数
```

这条路径不会把读请求伸到池外。文件大于 10MiB 时也只吸入 10MiB；`size` 必须等于吸入量，否则 0x406 拒载。

**证据包引用的 0x20e8cc 无界读，只在 status==2 且 w24==0 时执行：**

```
0x20e8b8  cmp   w0, #2
0x20e8bc  b.ne  0x20ea90
0x20e8c0  cbnz  w24, #0x20eb14
0x20e8cc  ldr   w25, [x19, #0x2c]
0x20e918  sub   w25, w25, #0x10000   ; 无与 0xa00000 的比较
0x20e91c  add   x1, x19, #0x10000
0x20e920  mov   w2, w25
0x20e924  bl    Fsys_Read
0x20e92c  cmp   x1, w25, uxtw
0x20e930  b.ne  → 错误 0x404          ; 短读/EFAULT 则拒载，不进入记录遍历
```

status 表（`0x428920`）的全部 11 处写入里，唯一能变成 2 的是：

```
0x20ec38  cmp   x26, #0x10000
0x20ec3c  cset  w1, ne
0x20ec44  add   w1, w1, #2           ; x26==0x10000 → 2，否则 3
0x20ec50  str   w1, [status, slot]
```

`x26==0x10000` 只来自 w24≠0。两个已知调用者从不传这个值，因此也不会把 status 写成 2。无界读在本库调用图里是死分支。即便有人从库外以 w4=1 先把 status 写成 2、再以 w4=0 重入，读也停在池后第一张未映射页，随后 0x404 返回，写不进 1.53GiB 外的 libmpr。

**0x20eb14 不是「另一个会检查文件实际大小的 Open 路径」。** 它是 w24≠0 的入口：`mov x26, #0x10000; b 0x20eaa4`，只把 0x10000 读进池基址，并且 0x20ebfc `cbnz w24` 会跳过 `[pool+0x2c]==读入长度` 的检查。它不读记录区，也不给无界读加池上限。

## N3. read-before-write 不保护已映射可写页 — 确认，但要加权限限定

`CreateStringRecord` 0x1f23d0–0x1f23e0：

```
mul   w0, w24, w0          ; 32 位积，写 w0 即零扩展，偏移 ∈ [0, 4GiB)
add   x27, x0, x1          ; x1 = pool+0x10000
ldrb  w2, [x0, x1]         ; 先读
bfxil w2, w3, #0, #4       ; 低 4 位改成 1
strb  w2, [x0, x1]         ; 再写
```

未映射：`ldrb` 先 SIGSEGV，写不到。已映射但只读（`.text`/`.rodata`/RELRO）：`ldrb` 成功，`strb` SIGSEGV，同样写不进去。已映射且可写：两步都成功。支柱 2 只排除前两类，不排除 libmpr 的可写段。这一点证据包是对的。

## N4. idx×R 能落到 libmpr 可写窗 — 算术确认，证据包那组示例数字是错的

`FindNextIndex` @ 0x1e9cd0：`w4=[pool+0x44]`，返回值是 `pos % w4`，所以 idx < count。位图加载地址是 `pool+(word+0x800)*8 = pool+0x4000+8*(idx>>6)`。Load 成功后的普查（0x20edc0）对 `0..count-1` **不做 word 取模**，位图字一旦出池就在 Load 里先崩。因此 count 必须让最后一字仍在 10MiB 内：

`idx>>6 <= (0xA00000-8-0x4000)/8 = 0x13F7FF` → **idx, count ≤ 0x4FDFFFF（83,755,007）**。

在这个上限内，不需要 32 位回绕就能打到证据包的 delta。设 `libmpr = pool+0x61DE8000`，`system@got = 0x42C368`：

- 槽相对池：`0x62214368`
- `__strncpy_chk` 写在 `record+0xa`，对象大小立即数 `0x94`（0x1f23ec）。要盖住这 8 字节，`(idx*R)` 需落在 `0x622042CA..0x6220435E`
- 存在解：`R=0x14..0x20`，idx 均 `< 0x4FDFFFF`。例：`R=0x20, idx=51446295, idx*R=0x622042E0`

证据包的例子 `idx=25741588, R=64, prod=0x6220AEC0`，目标写成 `0x6220AFE8`。按它自己的 delta 加 `system@got` 应是 `0x62214368`，差 `0x9380`。那组数没有打中 `system` 槽。结论（存在解）对，示例不对。

`R>43` **不是 Load 的有效性检查**。DEVLOG / `indirect-paths-analysis.md` 里的「R≤43 使 DB 无效」说的是另一条「跨槽改邻记录头」假设，前提是记录 ≥0xA0B。Load 对 `[pool+0x30]` 没有任何 `cmp`。`CreateDBFile` 才要求 recsize `> 0x9f`（0x20f19c `cmp w0, #0x9f; b.ls fail`），那是创建新库，不约束攻击者带来的文件。

写进去的不是任意指针。四条 `CreateStringRecord` 调用全在路径包装器里（0x1f24dc / 0x1f25f0 / 0x1f2878 / 0x1f2a78），包装器会剥 `X:`、插入 `0x2A ('*')`，再交给 `__strncpy_chk`。`ConvRecordInfo2RecordStructure` 从 `recordInfo+0x3e6/+0x2df/+0x1d8/+0xd1` 取字符串，唯一调用者是 `sidb::Update` @ 0x2111b8。同函数里的 `CreateArrayBinaryRecord`（0x210010）长度是立即数 `0x10`，不是 0x1000 的上限。所以「148 字节无掩码任意写」过强：自动路径上的内容是被 `*` 改过的路径，外加 record+0 的低 4 位强制为 1，以及 `strh`。这足以弄脏一个 GOT 槽，不足以按字面种下 `system` 的地址。

## N5. v21「池扩张解释 DEAD BEEF」— 否定该解释，不重判实验本身

v21 写 hint=16000→144.8MiB、22111→200MiB、55284→500MiB，并把 0x8F1B4B0 的 DEAD BEEF 解释成「页是文件支持的池页，池扩到了写入点」。

与代码矛盾：

- 池分配大小是立即数 `0xa00000`，没有第二处分配，没有 `mremap`。
- `CreateDBFile` 拒绝 `size > 0xa00000`。
- `CreateStringRecord` 的写是 `strb/strncpy` 到 `pool+0x10000+(u32)(idx*R)`。143MiB 偏移不在 10MiB 映射里，`ldrb` 应先 SIGSEGV，不存在「写完再 flush 落盘」的池内页。
- v21.2 已排除 pwrite 路径（写是内存操作）。那条排除仍然成立，但它排除的是「静默写文件」，不是「池变大」。两者一起看，v21 的扩张解释没有代码落点。

本轮没有重放 v15–v21 的卡。观测（文件偏移上有 MAGIC）可以是造卡时就写在文件里、量到的是文件长度而不是 `posix_memalign` 映射、或另一块缓冲。不能用「实验看见大文件」反证 N1。v22 的 48MB `Fsys_Read` 存活是 MP4 环缓，不是 SIDB 池，不能拿来证明 N2 能写进 libmpr。

---

## Q1–Q6

### Q1. 全库确无池扩张？

确认。`.text` 全扫描：`posix_memalign` 1 处且大小立即数；`mmap` 7 处均不碰池；无 `mremap/brk/sbrk/mprotect/svc`；`sidb::Reallocate` 不分配；`operator new` 不回写池指针。非标准路径查过，没有漏网的扩池。

### Q2. Load 的 Fsys_Read 无池上限？真机上能期待什么落点？

缺的是 **status==2 分支**（0x20e918 后直接用 `size-0x10000`）。插卡两个调用者走的是另一支：请求长度硬编码 `0xa00000`，缓冲是池基址，随后 `size` 必须等于实际读入量。

`Fsys_Read` 只卡 bit31，然后调用 `PrFILE_fread`，不是 libc `read`。因此「内核短读、进程不死、数据停在池末页」是未验证假设。已验证的是：无论短读还是 SIGSEGV，1.53GiB 的空洞都让这次读到不了 libmpr；短读还会因 0x20e92c 失败而拒载。N2 不是 GOT 写原语。

### Q3. idx/R/w4/hint 有没有载入校验？R>43 是否真实？

Load 成功路径上的硬检查：

- `version@0x28 == 1`，否则 0x405（0x20ec4c）
- 四段 checksum 与存储值一致（0x20ec78 起，`CalcChecksum` 0x8ce20，失败走 0x406）
- w4=0 的打开路径：`size@0x2c`（有符号）等于实际读入字节

**没有**对 `recsize@0x30`、`payload@0x34`、`strchunk@0x38`、`count@0x44`、hint@`pool+0x7c44` 的范围检查。count 过大只会被位图 `ldr` 自己摔死，不是显式比较。checksum 覆盖 0x00–0x3ffb 和 0x7c40–0x7ffb，所以这些字段可改，但必须重算校验；写侧用的是同一个 `CalcChecksum` 再对 -5 取余，不是带密钥的 MAC。本轮没有把校验函数再实现一遍。

`R>43` 不真实，见 N4。真正约束复制长度的是 `__strncpy_chk` 的第 4 参立即数 `0x94`：`w20 = min(strchunk-1, 剩余串长)`，`strchunk > 0x95` 会 `__chk_fail`。`strchunk` 由文件控制，Load 不查。

### Q4. 记录区在载入后是文件字节吗？短 size 时位图全 0 吗？

w4=0、status≠2 时，池的前 `min(文件长度, 0xa00000)` 字节就是文件内容，且 `size` 必须等于这个长度。要把位图字放到记录区并让 Load 活下来，文件必须实际覆盖那些字（最多 10MiB），`size` 写成同样的值。这做得到，记录区就是攻击者字节。

短 `size` **不会**把记录区清零。`posix_memalign` 不零化；Load 的打开路径也没有对池做 `memset`（0x20e744 的 `memset` 目标是栈上 0xc28）。未读入的位图字是脏数据，不能当成「全空闲」。FindNextIndex 也不会在小 count 上扫到池外：返回值 `< count`。短头只能给出小 idx，打不到 libmpr。

### Q5. RELRO 与替代目标

```
PT_GNU_RELRO  vaddr 0x41ebe0  memsz 0xa420  → 覆盖 [0x41ebe0, 0x429000)
PT_LOAD RW    [0x41ebe0, 0x589d08)
.got          [0x426ff0, 0x428fe8)   完全在 RELRO 内
.got.plt      [0x428fe8, 0x42db30)   只有前 0x18 字节在 RELRO
.data.rel.ro  [0x41f100, 0x426dc0)   RELRO
dynamic 段无 BIND_NOW / FLAGS_1
```

partial RELRO，不是 full。

| 目标 | 地址 | 可写？ |
| --- | --- | --- |
| `system@got` | 0x42C368 | 可写（页 0x42c000，RELRO 止于 0x429000） |
| `strnlen@got` | 0x42D4B0 | 可写 |
| `__strncpy_chk@got` | 0x42BE70 | 可写 |
| `gp_db` 的 GOT 槽 | 0x4275E0（GLOB_DAT） | RELRO，不可写 |
| `gp_db` 变量本身 | .bss 0x506040 | 可写 |
| `__stack_chk_guard` 槽 | 0x4275E8（GLOB_DAT） | RELRO，不可写；值在 libc，本轮未测 libc 与池的距离 |
| `.data.rel.ro` vtable | 0x41f100 起 | 不可写。`ldrb` 能过，`strb` 崩 |

所以「GOT 目标作废」不成立：作废的是 `.got` 和 RELRO vtable，不是 `.got.plt`。替代目标不必找，`system` 槽就在可写窗 `[0x429000, 0x589d08)` 里。若 delta 漂，同一扇区里的 `.data`/`.bss` 函数指针和 `gp_db` 变量比单个 8 字节槽宽，但内容约束（N4）同样限制能写成什么。

### Q6. 链的可达性，对照原 95% 关闭

| 原支柱 | 本轮 |
| --- | --- |
| 零扩展，不能负偏移 | 仍成立，但正偏移已经够到 +1.53GiB |
| read-before-write 使池外写必崩 | 只对未映射页和只读页成立；libmpr 可写段不崩 |
| 池会扩到盖住写入 | 不成立。固定 10MiB |
| 几何上库在池上方所以打不中 | 方向反了。上方且 <4GiB 正好落在 `mul w` 窗口内；位图上限仍允许 R=0x14–0x20 的解 |

可达性，分开说：

1. **结构上，SIDB 写原语可以指向 libmpr 可写页**，前提是历史 delta `+0x61DE8000` 仍成立，且 Load 接受一份 10MiB、checksum 自洽、count≤0x4FDFFFF 的文件。这一步的静态置信度约 80%。delta 本轮没复测；LAYOUT 记过 40MiB 方差，TARGETS 记过多样本恒定，两者冲突，动态置信度降到约 50%。
2. **插卡 Load 本身不调用写原语。** 写在 `Update` → `ConvRecordInfo` → 路径包装器 → `CreateStringRecord`。`RepairDcf/M4/XD` 和 `Register*RecordInfoOnSidb` 会调 `Update`，但是否在「只换 DATABASE.BIN、不放可注册媒体」时自动跑，本轮没动态确认。
3. **即便写发生，内容也不是 `system` 指针。** 包装器注入 `*`，`__strncpy_chk` 最多 0x94 字节且末尾强制 NUL。这能破坏 GOT 槽，不能据此宣称得到 shell。

---

## 最终裁定

**推翻**「SIDB 写原语受 read-before-write 保护、池自包含、GOT 覆写不可达、95% 关闭」。

替换结论：池不扩张；partial RELRO 保不住 `system@got`；read-before-write 保不住 libmpr 可写页；在给定 delta 下 idx×recsize 有解。链**未关闭**。端到端 `system("/bin/sh")` **未证明**。

| 命题 | 置信度 |
| --- | --- |
| 原 95% 关闭不成立 | 90% |
| 现在仍应视为关闭 | 25%（剩下的关闭理由只是 delta 从不可写、或 Update 根本不跑） |
| 静态写原语能落到 `system@got`（沿用 0x61DE8000） | 80% |
| 插卡自动完成 GOT→system | 30% |

未做：QEMU 复测 delta、重放 v15–v21 卡、重实现 `CalcChecksum`、跟踪 `mpr::_Load` 之后是否调用 `Repair*`、定位 `PrFILE_fread` 实现。风险：若实机 delta 与 0x61DE8000 差出一个可写窗（约 1.38MiB）以上，单次预计算打不中；这只影响利用稳定性，不恢复「池会自己长过去」的关闭论证。
