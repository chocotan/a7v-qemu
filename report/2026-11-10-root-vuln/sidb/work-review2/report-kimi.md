# Sony A7M5 `libmpr.so` SIDB→GOT→system 攻击链对抗性重审

## 最终裁定（先读）

**推翻“95% 置信关闭”的结论；本裁定置信度 97%。** 原结论的两个决定性支柱——“池会自扩张以覆盖写入”和“read-before-write 能排除库目标”——均被目标库指令否定。目标库是 **partial RELRO + lazy binding**，`system@got` 与 `strnlen@got` 都可写；`R/count/hint` 在 `Load` 中没有范围或几何一致性检查，因此高槽位池外写至已映射、可写 GOT 的静态路径不能被关闭。

同时，本轮也不接受证据包中的所有反证：

- **N2 只证明了第二次 `Fsys_Read` 局部无边界检查，没有证明静态恶意卡能到达该溢出。** 首次载入的长度一致性与状态迁移会拦截超大 `[0x2c]`。
- **N4 的机制成立，但给定数值示例错误，且其 `.got.plt` 起始目标会先写 RELRO 中的记录头而失败。** 本文给出落在可写真实 GOT 槽的修正算术。
- **`SIDB→GOT` 条件性写可达的静态置信度为 90%；`SIDB→GOT→system` 全链仍未完成真机验收。** 地址布局命中率、记录创建顺序、载荷字节约束、写后目标调用及其他记录头/checksum 写入不能被一次算术证明代替。

本次为离线静态审查；未启动新 VM、未写设备、未执行真实卡，故不把上述条件性可达记为“完整 RCE 通过”。

## 范围、样本与可复现证据

| 项 | 值 |
|---|---|
| 目标 | `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so` |
| SHA256 | `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` |
| 格式 | ELF64 AArch64 shared object，stripped，BuildID `cf544dc55aeddb292279e506895c7534a94d9caf` |
| 辅助库 | `libInfraFsys.so`，SHA256 `7419d0e3970bbfdd8896d032d30062af8f7d9e3f594c9eddb9199b18842f8d0e` |
| 工具 | Python 3、Capstone 5.0.7、pyelftools 0.33、GNU readelf、`aarch64-linux-gnu-objdump` |
| 新生成证据 | `verify_sidb.py`、`verified-disasm.txt`（同目录） |
| 输入证据 | `EVIDENCE.md`、`sidb_review_funcs.txt`、`../LAYOUT.md`、`../../m5card/DEVLOG.md` |

核心复现命令：

```bash
LIB=final/a7m5-qemu/runtime/original-usr/lib/libmpr.so
sha256sum "$LIB"
readelf -lW "$LIB"
readelf -dW "$LIB"
readelf -SW "$LIB"
readelf -rW "$LIB" | grep -E 'system|strnlen|__stack_chk_guard'
PYTHONPATH=/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps \
  python3 final/a7m5-re2/report/2026-11-10-root-vuln/sidb/work-review2/verify_sidb.py
```

`verify_sidb.py` 直接解析 PT_LOAD、dynsym 与 `.rela.plt`，重新反汇编 `FindNextIndex/SetBitmap/CreateStringRecord/CreateArrayBinaryRecord/Init/Load/CreateDBFile/Unload/Flush`，并扫描全 `.text` 的分配器调用及 `gp_db` 引用；不是转抄证据包。

---

## N1–N5 逐条裁定

### N1：固定 10 MiB 池、无池扩张代码 — **核心确认，调用计数修正**

`sidb::Init` 的真实指令为：

```asm
0x1f3d8c  add x0, sp, ...       ; 输出指针
0x1f3d90  mov x2, #0xa00000     ; size = 10 MiB
0x1f3d94  mov x1, #0x1000       ; alignment
0x1f3d98  bl  posix_memalign@plt
0x1f3da0  ldr x0, [sp, #0x78]
0x1f3da4  b   0x1f3d40          ; 最终存入 gp_db[slot]
```

独立全 `.text` 扫描结果：

- `posix_memalign`：全库仅上述 **1** 处。
- `mremap`：无导入、无调用。
- `mmap`：全库 7 处，**0 处位于 SIDB 区域**。
- `realloc`：仅 `sidb::sidbhash::regist` 的 `0x1e9ad0`，不是 `gp_db`。
- SIDB 区域直接 `malloc` 实际为 **4 处而非证据包所称 3 处**：`sidbhash::regist`、`Init` 两处，以及 `Flush@0x221580`。最后一处是独立 `malloc(0x4000)` I/O 块缓冲，不替换或扩大 `gp_db`。
- `CreateDBFile@0x20f250–0x20f25c` 对真实媒体池也只 `memset(pool,0,0xa00000)`；`Load` 首轮读取同样以 `0xa00000` 为上限。

**结论：没有发现任何扩大 `gp_db` 映射、替换为更大池或对池 `realloc/mremap` 的路径。** “hint 越大则池自动扩到 144/200/500 MiB”没有代码依据。

### N2：第二次 Load 读取可线性溢出 — **局部指令确认；静态卡可达性否定**

证据包列出的局部指令确实存在：

```asm
0x20e8cc  ldr  w25, [x19,#0x2c]
0x20e918  sub  w25, w25, #0x10000
0x20e91c  add  x1, x19, #0x10000
0x20e920  mov  w2, w25
0x20e924  bl   Fsys_Read@plt
0x20e928  sxtw x1, w0
0x20e92c  cmp  x1, w25, uxtw
```

该处没有 `w25 <= 0x9f0000` 检查，短读/错误会进入 `0x404`。但证据包漏掉了**进入此处的前置状态门和首次载入门**：

1. `0x20e8b4–0x20e8bc` 要求 `g_dbStatus[slot] == 2`；`0x20e8c0` 还要求本函数第四个布尔实参为 0。全库两个直接调用点 `0xdfc48`、`0xe154c` 均显式 `mov w4,#0`。
2. 状态不是 2 时走首次读取，`0x20ea94–0x20ea9c` 令读取上限 `x26=0xa00000`；`0x20eb38–0x20eb64` 累计读到该上限或 EOF。
3. 首次完整读取后，`0x20ec00 ldrsw x0,[x19,#0x2c]`、`0x20ec04 cmp x0,x3`、`0x20ec08 b.eq` 要求头中长度等于实际累计读取量，否则 `0x406` 拒载。
4. 只有校验继续通过后，`0x20ec38–0x20ec50` 才在 `x26 != 0x10000` 时写入状态 2。

因此，对同一张静态卡，要建立状态 2，首次读取时 `[0x2c]` 必须是 `0xa00000`；第二次读取长度便只是 `0x9f0000`，仍在 10 MiB 池内。超大值、负值和小于 `0x10000` 后的回绕值都没有被证明能越过首次门。只有另行证明“旧状态 2 + 可控旧池头”、文件 TOCTOU 或另一条池头覆写，N2 才能重开；本轮没有这种证据。

**EFAULT 前提也必须纠正。** 正常 PrFILE/exFAT 路径不是简单的 `Fsys_Read→libc read`：

```text
Fsys_Read 0x35c1c
  → 0x32060 PrFILE_fread
  → 0x48b34 pf2_fread
  → 0x59968 PFFILE_fread
  → PFSEC_ReadData/PFSEC_ReadDataSector
  → 0x8a394/0x8a500/0x8a5f4 pf_memcpy
  → memcpy@plt（0x5aa2c 为直接跳转）
```

所以正常路径会在用户态 `memcpy` 到目标缓冲，跨未映射页更可能是 SIGSEGV，而不是内核 `read` 返回 EFAULT。`Fsys_Read@0x35d28` 还拒绝 bit31 置位的长度。库里确有 `NonPrFILEHandler::read@0x29220–0x29238` 直接调用 `read@plt`，但不能把它当作正常 exFAT 路径的证明。即使按 POSIX read 作条件分析，也只能期待“首个无效页前可能部分复制、首址无效则 EFAULT”，之后返回值不匹配仍走 `0x404`；不能期待可靠完成整个超大线性溢出。

### N3：read-before-write 不能保护已映射库目标 — **确认**

`CreateStringRecord` 的顺序为：

```asm
0x1f23d0  mul  w0,w24,w0          ; 32 位乘积，写 w0 同时清零 x0 高 32 位
0x1f23d4  add  x27,x0,x1
0x1f23d8  ldrb w2,[x0,x1]         ; 先读目标
0x1f23e0  strb w2,[x0,x1]         ; 已先写记录头
0x1f23f8  add  x0,x27,#0xa
0x1f23fc  bl   __strncpy_chk@plt
```

它只保证“未映射目标会在有效载荷复制前出错”，并不保证“目标属于池”。若落点是已映射且可写的 libmpr `.got.plt`，读与后续写都能通过。还应注意先发生的 `strb rec[0]`，以及之后的 `rec[8]`、终止 NUL、checksum 写；只验证 `ldrb` 不足以证明整条写序列成功。

### N4：idx×R 命中 GOT — **机制确认；原示例否定；修正后条件成立**

#### FindNextIndex 的真实算法与 hint

`CreateStringRecord@0x1f2300` 从 `pool+0x4000+0x3c44 = pool+0x7c44` 取 hint。`FindNextIndex` 中：

- `w4 = count`；`w7 = floor(count/64)`；`w6 = ceil(count/64)`。
- 第 `r` 轮的原始词号为 `q = (hint>>6)+r`，实际词号为 `q % w7`，读取 `pool+0x4000+8*(q%w7)`。
- 首轮从 `hint&63` 位开始，后续词从位 0 开始。
- 找到空闲位 `b` 后构造 `pos = b + 64*q`，返回 `pos % count`；不是简单“返回物理位图下标”。
- `count` 非 64 对齐时，扫描次数用 ceil、词回绕却用 floor，尾部 partial word 可能漏扫并重复前部词。AArch64 `UDIV` 除数为 0 时商为 0，不是 x86 式除零异常；`count=0` 则在扫描前返回 `-1`。

当 `0 <= hint < count`、对应位图词为 0 且 count 按 64 对齐时，首次调用可直接返回 `hint`。位图词为 0 表示 64 个槽全空闲；`Load` 自己的遍历会跳过这些记录，但仍执行到 count。

#### 原数值示例确实错误

独立复算：

```text
0x61de8000 + 0x428fe8       = 0x62210fe8  （不是 0x6220afe8）
25741588 × 64               = 0x62324500  （不是 0x6220aec0）
```

并且以 `.got.plt` 起始地址为目标时，记录头相对 libmpr 为 `0x428fc0`，位于 RELRO；`0x1f23e0` 会在 `strncpy` 前先触发写保护错误。该示例不能作为反证。

#### 修正到可写 `strnlen@got` 的算术实例

保持 `delta=0x61de8000`、R=64，可选：

```text
idx                         = 25,723,218 = 0x1888152
(idx × R) mod 2^32          = 0x62205480
记录基址（pool 相对）        = 0x10000 + 乘积 = 0x62215480
记录基址（libmpr 相对）      = 0x42d480        （可写，>=0x429000）
strncpy dst                 = 记录基址 + 10 = 0x6221548a
strnlen@got（pool 相对）     = delta + 0x42d4b0 = 0x622154b0
目标 - strncpy dst          = 38 字节（在 148 字节窗口内）
```

取 `count=align64(idx+1)`、`hint=idx` 且对应扩展位图词为 0，`FindNextIndex` 可返回该 idx；位图末端约 `pool+0x315028`，小于 10 MiB。此处证明的是**算术与映射可行性**，不是已验证创建顺序或完整利用。

另一个既有数组写几何也可精确复核：`R=15187`、`idx=108401` 时乘积为 `0x622054a3`，数组 `data[1]` 位于 `pool+0x10000+product+0xd = pool+0x622154b0`，恰为 `strnlen@got`。

### N5：143 MiB 落盘与固定池矛盾 — **确认“池扩张解释”被推翻；E/flush 读回可解释，N2 非必要**

`Flush` 给出直接的判别路径：

- `0x221580` 是独立 `malloc(0x4000)`，不是池扩张。
- `0x2215b0–0x2215c0` 在小脏区情形从 `gp_db + (block_index<<14)` `memcpy` 到该临时块。
- `0x221604–0x22160c` 在大脏区情形直接令源指针为 `gp_db + (block_index<<14)`。
- `0x221784–0x221798` 按逻辑块偏移 `Fsys_Seek`；`0x2217c8–0x2217d8` 从上述源指针 `Fsys_Write`。

`SetFlushArea@0x1f1900–0x1f1918` 又由 `idx×R` 推出块号。因此 **E 变体（越界写/越界读 + Flush 将同一 VA 内容写到文件逻辑偏移）有完整指令链**。固定池并不使“pool+143 MiB 的文件落盘”自相矛盾：若该 VA 恰好是相邻已映射可写页，Create 与 Flush 均可成功；若未映射，则会在写或 flush 读时崩溃。

所以：

- DEAD BEEF 落盘只能证明“某已映射 VA 的内容最终到达该逻辑文件偏移”，**不能证明该页是文件支持的池页**。
- 大文件高水位、`count×R`、hint→文件大小增长都不是 VA 映射长度测量。
- N2 溢出不是解释 N5 所必需；既有崩溃带、正常高偏移读回与固定分配代码共同使 E/相邻映射模型比“巨型自扩张池”更有依据。现有离线材料仍不能逐一判定历史每页的实际 owner，故不把每次落盘都强判为 GOT 命中。

---

## Q1–Q6 逐答

### Q1：全库是否确无池扩张代码？

**是，针对 `gp_db` 的结论高置信成立。** 固定分配点、固定 10 MiB 初始化/读取、无 SIDB `mmap/mremap/realloc`，且 `Flush` 的额外 malloc 是 16 KiB 临时块。需修正的只是“SIDB malloc 只有 3 处”为 4 处。结论应写成“未发现任何 `gp_db` 扩张或替换路径”，而不是“SIDB 没有任何其他分配”。

### Q2：N2 是否成立，真机 EFAULT 下能期待什么？

**局部无界长度成立；作为静态卡直接溢出链不成立/未证。** 状态 2 与首次长度一致性使正常静态文件只能以安全长度进入第二次读取。正常 PrFILE 路径最终经用户态 `memcpy`，不能直接套用内核 read 的 EFAULT/partial-read 语义。对真正的 POSIX read 分支，也只能预期首故障页前的不确定部分写入，不能预期完整溢出；Load 随后仍因返回值不等拒绝 DB。

### Q3：idx/R/count/hint 的载入校验如何，R>43 是否真实？

`Load` 有：实际读取总量与 `[0x2c]` 的首次一致性、version==1、16 字节 magic、四个头区 checksum、15 个固定位图分块 checksum、记录类型/内容分派检查。**没有以下检查：**

- 没有 `R` 的最小/最大值检查，也没有 `R >= payloadsize` 检查；`0x20ea5c–0x20ea68` 直接取 `[0x30]` 做 32 位乘法。
- 没有 `count <= 122880`、`count*R <= file_size` 或位图位于池内检查；`0x20ea3c–0x20ea50` 直接以 `[0x44]` 控制循环和位图读取。
- 没有对 `[0x7c44]` hint 的范围检查或 `hint < count` 检查；它在后续 Create 中直接作为扫描起点。
- 固定位图 checksum 只覆盖 `0x4000–0x7bff` 的 15 个 `0x400` 块；延伸位图不享有同等完整性校验。

**“Load 要求 R>43”是假命题。** 该说法只在 v21 表格出现，没有对应 Load 指令。真正的 `R > 0x9f` 检查位于 **CreateDBFile** `0x20f198–0x20f1a0`，并伴随 `R>=payload/string/binary/array block` 和 `file_size>=0x10000+R*count`；这些只约束相机主动建库的配置，不约束攻击者构造文件的 Load。R=64 可能使逻辑记录交叠，需要构造相应记录/checksum，但不是 Load 的统一拒绝条件。

### Q4：延伸位图进入记录区的前提是什么，全零时如何扫描？

成功 Load 的已声明文件区间内，记录区确实是文件字节：首轮把文件读入 `pool`，状态 2 的第二次读取再从文件偏移 `0x10000` 读到 `pool+0x10000`。因此若文件按 10 MiB 构造，延伸位图覆盖的记录区可由文件直接布置。

若只载入 `0x10000+小量`，其后的池字节**不是 Load 保证清零**：`Load` 没有 memset 整个池；首次大分配在 Linux 上通常来自零填充匿名 mmap，但也可能遇到池复用/旧内容。`CreateDBFile` 的固定 10 MiB memset 是另一条路径，不能倒用到所有 Load。因此“未载入区必为 0”只能作为特定 fresh-pool 条件，不能写成普遍保证。

位图词为 0 时，Load 遍历把 64 个记录都视为不存在；FindNextIndex 则从首轮 `hint&63` 起选择第一个 0 位。若 `hint<count` 且起始词为 0，通常直接返回 hint（count 非 64 对齐时还需考虑上述 floor/ceil 缺陷）。超大 count 不会因全零位图而提前结束 Load 的 for 循环，可能带来明显耗时，但不是内存安全阻断。

### Q5：RELRO/BIND_NOW 与替代目标

`readelf` 实测：

| 区域 | 地址范围 | 运行时含义 |
|---|---|---|
| PT_GNU_RELRO | `[0x41ebe0, 0x429000)` | reloc 后只读 |
| `.data.rel.ro` | `[0x41f100,0x426dc0)` | RELRO 内；其中 vtable 不是可写替代目标 |
| `.got` | `[0x426ff0,0x428fe8)` | RELRO 内 |
| `.got.plt` | `[0x428fe8,0x42db30)` | **仅首 `0x18` 字节在 RELRO 内；其余可写** |
| `.data` | `[0x42db30,0x4894a4)` | 可写 |
| `.bss` | `[0x4994a8,0x589d08)` | 可写 |

动态段没有 `DT_BIND_NOW`、`DT_FLAGS BIND_NOW` 或 `DF_1_NOW`，故为 lazy binding。关键槽：

- `system@got=0x42c368`：RELRO 外，可写。
- `strnlen@got=0x42d4b0`：RELRO 外，可写。
- `__stack_chk_guard@got=0x4275e8`：RELRO 内，不是可写替代目标。
- `gp_db` 的 GOT 引用槽 `0x4275e0` 在 RELRO 内，但其指向的实际 `gp_db` 数组位于 `0x506040`（`.bss`），本身可写。

因此不需要借助只读 `.data.rel.ro` vtable。若未来某目标 GOT 落在 RELRO 内，可评估 `.data/.bss` 中的回调、对象指针和 `gp_db` 数组，但本轮未逐一证明其写后消费者，不能把它们记为已闭合替代链。

### Q6：综合可达性与原结论对比

- **池固定、无自扩张：99% 置信。**
- **`.got.plt` 真实槽可写、无 BIND_NOW：99% 置信。**
- **R/count/hint 能驱动高槽位，read-before-write 不阻止已映射可写 GOT：95% 置信。**
- **在 M1 布局与触发链成立的前提下，SIDB→GOT 写条件性可达：90% 置信。** 这是静态可达，不等同于真机写入收据。
- **完整 system 链：未验收。** M1 仅 10/12 样本为 modal delta；仍需证明实际创建顺序、所有辅助写的页权限、lazy-binding 状态、目标指针字节可构造性以及覆写后确实调用目标槽。

最终状态应由“95% 关闭”改为：**路线重开；核心内存安全路径成立，GOT 条件性可达，端到端控制流劫持未证。**

---

## Evidence → Finding → Path

| ID | 类型 | 内容 | 证据/位置 | 状态与置信度 |
|---|---|---|---|---|
| E1 | Evidence | Capstone 全函数与分配器扫描 | `verify_sidb.py`、`verified-disasm.txt` | 已执行，高 |
| E2 | Evidence | ELF RELRO/动态绑定/重定位 | `readelf -lW/-dW/-SW/-rW` | 已执行，高 |
| E3 | Evidence | Fsys 实际读取与 memcpy 路径 | `libInfraFsys.so` 上述地址 | 已执行，高 |
| F1 | Finding | 10 MiB 池无扩张 | E1；Init/Load/CreateDBFile/Flush | 确认，99% |
| F2 | Finding | N2 静态直达被状态与长度门阻断 | E1/E3 | 部分否定，95% |
| F3 | Finding | 可写 GOT 与高槽位算术可结合 | E1/E2；CreateStringRecord/FindNextIndex | 条件可达，90% |
| F4 | Finding | 原 95% 关闭不再成立 | F1/F3/N5 | 推翻，97% |
| P1 | Path（callflow/attack 条件段） | crafted DB → Load 接受头 → hint/count 选高 idx → `mul w` 零扩展偏移 → 已映射可写 GOT → `strncpy/memcpy` | E1/E2/F3 | 静态闭合；真机未跑 |
| P2 | Path（历史落盘解释） | 高槽位 VA → SetFlushArea 块号 → Flush 从同一 VA 读 → Seek/Write 到文件逻辑偏移 | E1/N5 | 指令闭合；页 owner 未逐页核定 |

## 修复与下一步验收建议

1. Load 统一验证 `0x10000 <= file_size <= 0xa00000`，第二次读取前重新验证 `file_size-0x10000 <= 0x9f0000`；所有读循环推进 `dst += n`，并明确短读处理。
2. 对 `R/payload/string/binary/array/count/hint` 做几何一致性检查：记录大小关系、`count<=122880`、`count*R` 64 位无溢出且不超过实际文件/池容量、`hint<count`；位图访问不得越出 `0x4000–0x7bff`。
3. 所有 `idx*R` 用 64 位并检查 `off <= pool_size-R`；该修复应覆盖 Load、Select、Update、Create* 与 Flush，而非只修一个写点。
4. 编译为 full RELRO（`-Wl,-z,relro,-z,now`）可降低 lazy GOT 可写面，但不能替代边界修复。
5. 真机验收应分别记录：Load 状态迁移、FindNextIndex 实际返回值、每次写的 VA/页 owner/权限、GOT 前后完整字节、写后目标槽调用。仅凭“文件出现 marker”或“相机未崩”均不能单独判定 GOT 命中或未命中。

## 本轮未做事项

未启动动态仿真或真实设备，未复现 RCE，未对历史每个内存页做 owner 鉴定，未逐一审计 `.data/.bss` 的所有函数指针消费者。报告中的“条件性 GOT 可达”不得被引用为“system 已在真机执行”。
