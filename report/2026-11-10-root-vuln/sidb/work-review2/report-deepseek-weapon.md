# 替代利用原语挖掘 — 数据-only 攻击面 / 组合武器 / 免泄露武器 / Flush

日期: 2026-11-18 (深挖轮, 轮次截断于 A 段完成、D 未展开)
执行者: deepseek worker (独立反汇编, 未采信证据包结论)
目标: `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so` (4758576 B, 全符号表)
工具: readelf, python3 + capstone 5.0.7 (`PYTHONPATH=analysis/sd-security-audit-20261106/m5-gstreamer/test-deps`)
新增脚本(本轮, 均在 `work-review2/tmp/ds2/`):
`tdx.py`(首版索引, 有跨基本块污染, 已弃用) / `adrp.py`(adrp+add+ldr/str 配对, 8 指令窗口, 分支清栈, skipdata=True) /
`reloc_globals.py`(RELATIVE 重定位枚举) / `globals.py`(候选全局 + GOT 槽 + 引用函数归属)
产物: `reloc_globals.txt`, `globals.txt`, `globdat.txt`, `syms.txt`, `pairs.pkl`

> **截断声明**: 本轮把预算集中在 A 段(工具链 + 全库符号/重定位/引用归属), A 段给出可用结果;
> **B/C/D 未做新的反汇编**(D 段的 `sidb::Flush` 逐指令逆向**没有完成**, 只有引用点证据)。
> 下列 B/C 结论中标 **[推演]** 的是基于本轮 A 段事实 + 上轮已核事实的推理, 不是新的二进制证据;
> 标 **[未验证]** 的一律不得当作结论使用。

---

## 0. 本轮新确立的硬事实(全部有工具输出支撑)

### F1. 数据符号的 GOT 槽在 RELRO 内 → 不可写; 可写窗口起点是 0x429000
`readelf -lW` + `-SW` + `-dW`(上轮已核, 本轮复核一致):
```
LOAD RW  0x41ebe0 filesz 0x07a8c4 (memsz 0x16b128)
GNU_RELRO 0x41ebe0 filesz 0x00a420 → [0x41ebe0, 0x429000) 只读
.got      0x426ff0 .. 0x428fe8     ← 全部落在 RELRO 内 = 只读
.got.plt  0x428fe8 .. 0x42db30     ← 前 0x18(0x428fe8..0x429000)只读, 其余全可写
.data     0x42db30 .. 0x4994a8
.bss      0x4994a8 .. 0x589d08
无 DT_BIND_NOW/FLAGS/FLAGS_1 (lazy binding)
```
新结论(上轮未说清): **所有 `R_AARCH64_GLOB_DAT` 槽都在 `.got`(0x426ff0 起)**, 即
**指向数据全局的 GOT 槽是只读的**, 不能"把 GOT 槽改成我的指针"。
`.got.plt` 里可写的是 `R_AARCH64_JUMP_SLOT`(调用跳转槽), 才是 GOT 劫持的唯一落点。
`globdat.txt`: GLOB_DAT 636 条, 其中 sidb 命名空间 43 条。

### F2. sidb 全局是"两级间接"访问, 所以可写目标是全局本体(在 .bss/.data)
编译器对 `sidb::gp_db` 的典型序列:
```
adrp x8, 0x427000 ; ldr x8, [x8, #0x5e0]   ; x8 = &gp_db   (0x4275e0 = GOT 里的地址, 只读)
ldr  x?, [x8]                              ; x? = gp_db 的值(池指针)
```
⇒ 直接 `adrp` 到 `0x506040` 的指令**全库只有 1 条**(0x98638, 且那条是 `g_macAddr` 0x506136)。
**因此"按 adrp 找引用"会 100% 漏掉 sidb 全局**; 必须经 `R_AARCH64_GLOB_DAT` 槽反查。
本轮工具已按此修正(`globals.py` 同时查 `direct` 与 `viaGOT`)。

### F3. 写原语三个入口都**在函数入口处读 gp_db**(支持 B 段"重定向池"的前提)
`globals.txt` 实测引用点:
```
sidb::CreateStringRecord       0x1f22a4  (+0x5c)   viaGOT 0x4275e0
sidb::CreateBinaryRecord       0x1f2bb0  (+0x48)   viaGOT 0x4275e0
sidb::CreateArrayBinaryRecord  0x1f2e40  (+0x74)   viaGOT 0x4275e0
```
→ 池基址(或 DB 对象指针)在**每次 Create 调用时**重新从 `gp_db` 取, 不在进程启动时缓存。
⇒ **一次插卡流程内, 先写 `gp_db`、后触发的 Create 会用新值算偏移**。这是 B 段组合武器的机制基础(此前只是假设, 本轮有引用点支撑; 具体解引用次数/字段偏移仍**[未验证]**)。

### F4. 可写区里的"指针型全局"总量与分类(RELA 枚举, 精确不靠猜)
`reloc_globals.py` 结果: 可写区 `[0x429000,0x589d08)` 内 `R_AARCH64_RELATIVE` 共 **960** 条:
| kind | 数量 | 说明 |
|---|---|---|
| 指向本库 `.rodata`(字符串) | 912 | 绝大多数是 `std::string` 字面量 / debug 选项表 / 命令表的名字字段 |
| 指向本库 `.text`(函数指针) | 43 | 集中在 `0x496fe0 .. 0x497420`, 步长 0x18/0x20, 目标 0x294ac8..0x30849c(单一簇) |
| 指向 `.data.rel.ro` 等 | 5 | `0x42db30 → 0x42db30` 自指(iostream init), `0x445178/0x445188/0x4451a8/0x4451b8`(静态对象互指) |
**重要否定**: 43 个函数指针簇全部位于 `0x496fe0-0x497420`, 目标函数在 0x29-0x30 万区间, 是编译期静态初始化的表(无 OBJECT 符号), 不是运行时可换的 handler; 且它们的**所有槽位都在 .data(可写)**, 但改写后要命中"谁调用它"才有意义 — 该簇的消费者本轮**未定位** [未验证]。
⇒ **"data-only 攻击面里真正有价值的不是静态表, 而是 .bss 里运行时赋值的指针"**(见 F5)。

### F5. `.bss` 运行时赋值的指针型全局 — 已核实引用归属清单

| 全局 | 地址 | 大小 | GOT 槽 | 引用函数数 | 写后效果(静态判断) |
|---|---|---|---|---|---|
| `sidb::gp_db` | 0x506040 | 40 | 0x4275e0 | **96** | 池/DB 对象指针。改写 ⇒ 之后**所有** sidb 读写以攻击者值作基址 = 二次任意读写 |
| `sidb::g_msidconv` | 0x4e77bc | 512 | 0x428d98 | 78 | 槽位↔驱动器号映射对象; 改字段影响 slot 归一化 |
| `sidb::g_rwlock` | 0x5060c8 | 64 | 0x428290 | 57 | pthread rwlock 结构; 破坏 ⇒ 死锁/无锁化(竞态窗口) |
| `sidb::g_dbStatus` | 0x4e77a8 | 20 | 0x428920 | 56 | 状态数组基址 + 计数; 与 `Load` 的 `state[slot]` 分支直接相关 |
| `sidb::gp_onmem` | 0x506108 | 40 | 0x427b30 | 19 | on-memory DB 对象(Select/IssueUniqueId/Init/GetValue) |
| `sidb::g_flushArea_set` | 0x4fbb50 | 240 | 0x427920 | 7 | Flush 脏区集合; 决定"哪些区间会被写回卡" |
| `sidb::g_stringHash` | 0x4f1bb8 | 40840 | 0x427a08 | 7 | 字符串记录哈希表(指针数组!) |
| `sidb::g_binaryHash` | 0x4e7a28 | 40840 | 0x428c68 | 6 | 二进制记录哈希表 |
| `sidb::gp_evtRecordChangedFunc_vec` | 0x506010 | 24 | 0x428d08 | 5 | **回调函数指针 vector**, `sidb::Thread` 消费 |
| `sidb::g_fsysHandle` | 0x4f1b90 | 40 | 0x427450 | 4 | 数据库文件句柄对象 |
| `sidb::g_dbFilePath` | 0x4f1af0 | 160 | 0x427ee0 | 2 | `std::string`(SSO 160B): 改 length/指针 ⇒ 越界读/析构 free 任意指针 |
| `sidb::g_flushInfo_deq` | 0x4fbc40 | 400 | 0x4289c0 | 2 | Flush 队列(`sidb::Flush+0x16c` 唯一消费者) |
| `sidb::s_threadHandle` | 0x4fbb48 | 8 | 0x427638 | 1 | 线程句柄 |
| `sidb::g_deque` / `g_pseudoMediaId` / `g_usedRecordNum` | 0x506070 / 0x4fbdd0 / 0x4fbdd4 | — | 无 GOT | **0 引用** ⇒ 死符号, 不是攻击面(反向排除) |
| `mpr::sp_execRecMovie` | 0x4a63e8 | 8 | 0x4281f8 | **21** | 录制执行器对象指针(EnqueueExec* 全部经它) |
| `mpr::sp_execEdit` | 0x4a16d0 | 8 | 0x428820 | 2 | 编辑执行器 |
| `mpr::sp_execAudio` | 0x4a16b0 | 8 | 0x427318 | 8 | 音频执行器 |
| `mpr::Codec::sp_payloadCodec` | 0x4e7030 | 8 | 0x427e40 | 3(+1 直接) | 编解码对象; `CallbackFromAvbbc+0x148` 直接 ldr |
| `mpr::MoviePlayer::s_callback` | 0x4bffa0 | 16 | 0x427298 | 2 | **播放事件回调 fnptr+ctx**(`Callback+0x54` 调用) |
| `mpr::MoviePlayer::s_movieReader` | 0x4bffb0 | 8 | 0x4281f0 | 4 | reader 对象 |
| `mpr::s_copyFsysHandle_Dst` | 0x4a1ec0 | 8 | 0x428908 | 1 | 拷贝目标 fsys 句柄 |
| `mpr::dmac::mp_dmac` / `mp_dmac2` | 0x508b50 / 0x508b58 | 8 | 0x427408 / 0x427730 | 1 / 2 | DMA 拷贝通道对象;**`memcpy2` 用它做实际拷贝** |
| `mpr::DmmMemInfo::mp_AreaExtListStart` | 0x508c38 | 8 | 0x427a80 | 8 | DMM 区链表头 |
| `mpr::memory::s_mprFixedArea` | 0x5897a8 | 160 | 0x427208 | 2 | 固定区分配器描述符(`GetFixedArea`/`init`) |
| `mpr::stillrecord::s_hashRequestQueue` | 0x4b0340 | 384 | 0x428cb0 | 4 | 哈希/加密请求队列 |
| `mpr::dbg::g_cmd_tab` / `dbgcmd::g_cmd_tab` | 0x42db58 / 0x4952d0 | 6144 each | 0x428350 / 0x428b68 | 1 / 2 | 调试命令分派表(name+handler 结构数组) |
| `mpr::gp_evt*FuncE` × ~60 | 0x4a2998..0x4a2bb8 | 8 each | 各自 GOT | 未逐一统计 | 事件回调指针数组(外部 app 注册) |
| `mpr::udateHdl` / `mpr::sp_dateChange` | 0x4b08a8 / 0x4b0520 | 8 | — | **0** | 无 adrp/GOT 引用 ⇒ 本轮视为死符号(可能有间接访问, 未穷尽) |

内容约束(对所有上述 8 字节指针槽):
- 写原语最小粒度 = 1 字节(`CreateStringRecord` 的 `__strncpy_chk` 起点 `base+0xa`、`CreateArrayBinaryRecord` 的 `base+0xc`、`CreateBinaryRecord` 见 README 的 40B 形态);
  ⇒ **可以只写 1~3 字节做"部分覆盖"**, 保留原指针的高字节(ASLR 基址)。这是唯一不需要泄露的可行方向(见 C 段)。
- 若整槽覆盖, 写入值必须是绝对地址 ⇒ **必须已知 libmpr / libc / 堆基址**。

---

## A 段小结(数据-only 攻击面)

**排序(按"写后效果强度 × 引用面 × 触发可达性")**:
1. `sidb::gp_db` (0x506040) — 96 个消费者, 写原语三个入口自己就读它。最强。
2. `sidb::gp_onmem` (0x506108) / `g_dbStatus` (0x4e77a8) — Select/Load 分支直接依赖, 可改变 `state==2` 分支选择(与上轮 N2 路径 B 可达性缺口直接相关: **若 `state[]` 基址可被改写, 就能自己把某 slot 置 2**, 补上上轮"缺 w24=1 调用者"的缺口 — **[推演, 未验证]**)。
3. `mpr::MoviePlayer::s_callback` (0x4bffa0) / `gp_evt*Func` — 纯函数指针, 但值必须绝对地址。
4. `mpr::sp_execRecMovie` (21 消费者) / `sp_execEdit` / `Codec::sp_payloadCodec`。
5. `mpr::dmac::mp_dmac2` — `memcpy2` 实际走它 ⇒ 改成伪造对象 = **任意内存拷贝**(但同样需要已知地址)。
6. `sidb::g_dbFilePath` (std::string, SSO) — 改 length ≥ 16 后析构/赋值会 `free(内部指针)` ⇒ 任意 free(内容 = 指针值, 同样需绝对地址)。
7. `mpr::memory::s_mprFixedArea` — 分配器描述符, 改 `base/size` ⇒ 后续固定区分配返回攻击者指定的"看起来任意"的指针, 但分配结果用于何处未验证 [未验证]。

**本段最有价值的新事实**: 不是"有更多指针", 而是 **(a) 数据全局的 GOT 槽只读, 所以只能改全局本体; (b) sidb 全局的引用必须经 GLOB_DAT 反查, 直接 adrp 会全漏; (c) 三个写原语入口每次调用都重读 gp_db** — 后者是组合武器的支点。

---

## B. 多记录组合武器 — 机制基础已成立, 精确顺序未验证

### B.1 已核事实
- WritePrimitive 三种形态的落点相对池基址: string `pool+0x10000+idx*R+0xa`; array `pool+0x10000+idx*R+0xc`; binary(40B) 见 m5card/README §2。
- 三者入口都 `ldr` gp_db(F3)。⇒ **顺序语义: gp_db 被改写后, 下一次 Create 的 `pool` 基址即改变**。
- `mul w0,w24,w0`(32 位) + R 由文件 `[0x30]` 自定 ⇒ 对任意目标偏移 T, 存在唯一 `idx ≡ T*R^-1 (mod 2^32)`(R 取奇数即可双射)。**所以"一次插卡内写多个不同地址"不需要 R 变化**: 每个目标独立解 idx。本轮新增的这条使"多目标"在算术上无条件成立(上轮只证明了单目标)。

### B.2 设计(推演, **[未验证]** 触发与顺序)
① `array(数据→`strnlen@got` 内容 = system 需要绝对地址)` — **在没有泄露的前提下不可行**; 若无泄露, ① 只能改为 `array → strnlen@got` 的**低 2~3 字节部分覆盖**(见 C)。
② `string → gp_db 部分覆盖`: `CreateStringRecord` 落点 `+0xa`, 而 `gp_db` 是 40 字节对象。若 gp_db 前 0xa 字节不参与"池基址"计算, 则 string 写只能改到 gp_db 的**后半字段**; 若池基址取 `*(void**)gp_db` 前 8 字节, 则 **string 写根本够不到**(起点 +0xa > 8) ⇒ 必须用 **array(+0xc) 或 binary** 才能改前 8 字节; string 只能改 +0xa 之后的字段。**这一条是本轮必须指出的坑: 任务书假设"string→gp_db 部分覆盖", 但 string 的写起点是 +0xa, 覆盖不到 gp_db+0..7 的池指针。**(证据: 上轮 D2.2 的 `0x1f23fc bl __strncpy_chk(x27+0xa,...)`)
③ gp_db 改写后, 第三次 Create 用新池基址算 idx ⇒ 要写到的目标地址 = `new_pool + 0x10000 + idx3*R + 0xc`, 其中 `new_pool` = 我们写进 gp_db 的值。⇒ **这等于把"任意写"升级成"以任意基址为参照的写"**, 但依然需要一个我们**已知的**绝对基址; 唯一能"已知"的绝对基址是"已经被泄露过的"或者"部分覆盖得到的"。⇒ **组合武器的真正价值 = 用 ② 把 gp_db 改成"指向 libmpr 自身某个可读区"的指针后, 后续 Flush 会把该区写回卡上 = 定向泄露**。这是 B 段唯一自洽的免泄露路径:**②不是武器化步骤, 而是把写原语变成读原语(经 Flush)的步骤**。[推演]

顺序(自洽版本):
```
1) array/binary → gp_db+0..7 = <libmpr 内某地址>   ← 需绝对地址, 只能用部分覆盖/已知 delta
2) (同一插卡流程内) 触发再一次 Create/Select/Update ⇒ 全部 sidb 访问以新基址进行
3) Flush 把 pool+0..[0x2c] 写回卡 ⇒ 读到 libmpr 内容 ⇒ 得到 libc 基址
4) 下一轮(重新写卡)按真机参数做 GOT → system
```
⇒ 结论: 组合武器**不能绕过"首次需要知道一个绝对地址"**。除非 ② 本身用部分覆盖(见 C)。

---

## C. 免泄露直接武器 — 设计原则(本轮只给设计与判据, 未实测)

真机事实(用户提供, 本轮采信为观测): 探针 v1 `binary` 写 @ `0x429b57` 六槽 → **相机死机重启**。
`0x429b57 & 7 = 7` ⇒ 跨槽起点, 40 字节覆盖 `floor(0xb6f/8)=365 .. 371` 共 6~7 个 `.got.plt` 槽
⇒ 与"写落在 `libmpr+0x429b57`"**自洽**, 即 **delta=0x61de8000 在真机上很可能已经是正确的**(与 DEVLOG v23 的重解读一致),
死机原因应是"6 个调用槽被垃圾数据覆盖 → 下一次调用即跳飞", 而不是 delta 错。

### C.1 什么设计让错位不永久损坏
必须同时满足四条(逐条给判据):
1. **落点只在 RAM**: 写原语只能到 `pool+0x10000+idx*R`, 池是 `posix_memalign(0xa00000)`/`malloc(0x17d00)` 的匿名内存 ⇒ 不可能写卡/写 flash。**判据: 重启后卡上 `DATABASE.BIN` 的 sha256 若变化, 只可能来自 Flush(见 D), 不是写原语。**
2. **错位落点必须在"进程死掉也没关系"的区域**: 未映射 → SIGSEGV(媒体线程) → 相机重启; 已映射可写 → 静默破坏(危险类型: 破坏 malloc 元数据/锁 → 死锁而非崩溃)。
   ⇒ 设计上应**优先选未映射概率高的偏移**(远离池/堆/库映射), 并接受"进程死"作为失败信号。
3. **不要在同一个 DB 里同时写"会立即被调用"和"会破坏 Flush 源"的槽**: 一旦命中 6 连槽, 进程立刻失控, Flush 可能没跑完 ⇒ 卡上 DB 保持原样 ⇒ 下一轮可直接重放(有利)。
4. **每轮都必须可重新写卡**: `DATABASE.BIN` 是 PC 侧生成的, 重放成本 = 一次 `cp` + 一次完整开关机。**这就是"重试循环"的全部代价**, 不存在"永久损坏"面(除 §2 的静默堆破坏导致的启动循环: 那种情况下拔卡即可恢复, 卡本身无损)。

### C.2 但"免泄露"仍缺一块
命中 GOT 后要跳到一个**有用的**绝对地址: `system` 需要 libc 基址。两条免泄露方案:
- **(i) 同库部分覆盖**: 只覆盖 `strnlen@got` 的低 1~2 字节, 保留高位 = libmpr/libc 基址。
  1 字节覆盖是**完全 ASLR 无关**的(基址 4KB 对齐 ⇒ bit12 以上不变), 但只能跳到原目标 ±255B 内;
  2 字节覆盖要求 libmpr 基址 64KB 对齐(该库 `p_align=0x1000`, **不保证**) ⇒ 有 1/16 概率把基址低 4 位写错。
  [未验证: 真机 libmpr 基址对齐粒度 —— 可用探针卡一次 dump 顺便测出来]
- **(ii) 相对布局常量**: 同一进程内 libc 与 libmpr 的相对距离在 ld.so 顺序装载下**跨启动稳定**(基址随机只平移整块)。
  因此只需**一次**泄露(探针卡 dump 一轮)得到 `system-libmpr`, 之后所有轮次硬编码即可 —— 这仍然是"一次性泄露", 不是"免泄露", 但把每轮成本从"每轮都要泄露"降到"只泄露一次"。
  ⇒ **结论: 严格的"免泄露直接武器"不存在; 存在的是"一次泄露 + 无限重试"**。这也是为什么探针卡那一轮(读回 `.got.plt` 指针)是整个链条的**必经一步**, 而不是可选优化。

### C.3 重试循环的工程化判据
- 命中判据必须**远侧可观测**: 卡根出现标记文件(现有载荷) > 相机行为(不可靠)。
- 每次失败后: 完整关机(不是重启应用) → 重新写 `DATABASE.BIN`(因为 Update 成功后只读位会被写回, DB 不可重放) → 再插。
- 抽样预算: delta 若真如 QEMU 所见是"同会话恒定/跨启动恒定", 则 1 轮即可; 若跨启动随机, 则需要按映射熵重抽(不可估, 需真机两轮 dump 对比 `libmpr` 基址是否变化 —— **这是下一轮最该做的单点实验**)。

---

## D. Flush 机制 — **本轮未完成**(只有引用点, 无逐指令逆向)

已获得的、可作为下一轮入口的事实:
- `sidb::Flush` @ `0x22148c`; 函数内 `+0x16c` → `viaGOT 0x4289c0` = `sidb::g_flushInfo_deq`(400 B deque, 唯一消费者就是 Flush)。
- `sidb::Flush` 是 `g_flushInfo_deq` 的**唯一** adrp 引用者 ⇒ 队列只在 Flush 里被推进。
- `g_flushArea_set`(0x4fbb50) 的写入者: `sidb::SetFlushAreaHeader` (0x1f0270, `+0x20`)、`sidb::SetFlushArea` (0x1f18ec, `+0x28`)、`sidb::Init` (0x1f3c90, `+0x1f4`) ⇒ **脏区由这三处登记**; `SetFlushArea` 内部还读 gp_db(`+0x30`)。
- 触发时机(timer / unmount / Update 之后)**本轮没有查证**, 上轮报告的"未验证"状态保持不变。**不得引用任何"Flush 写回长度 = [pool+0x2c]"的说法为已核事实。**
- 需要下一轮做的最小集: `mdis.py 0x22148c 0x222000` 全函数; 然后 `xr3.py` 找 `sidb::Flush` 的调用者与定时器注册(`sidb::Init` 里的 thread + `sidb::Thread` 循环), 并对 `0x4000 块 + 1MiB 上限` 这两个常量做立即数检索(`grepimm.py "#0x4000" "0x100000"`)。

---

## 附: 复现命令(本轮脚本)

```bash
export LANG=C LC_ALL=C
P=/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps
cd final/a7m5-re2/report/2026-11-10-root-vuln/sidb/work-review2/tmp/ds2
PYTHONPATH=$P python3 reloc_globals.py            > reloc_globals.txt   # 960 条指针槽分类
PYTHONPATH=$P python3 adrp.py 0x506040                                  # 单点引用(经 GOT 时为空, 属正常)
PYTHONPATH=$P python3 adrp.py --range 0x4994a8 0x589d08                 # 全部 .bss 访问点
PYTHONPATH=$P python3 globals.py                  > globals.txt         # 候选全局 + GOT 槽 + 消费者
readelf -rW libmpr.so | awk '$3=="R_AARCH64_GLOB_DAT"' > globdat.txt    # 636 条数据 GOT 槽
```
坑: 用 `Cs.disasm()` 时**必须** `md.skipdata=True`, 否则遇到 .text 里的对齐数据就静默停止
(本轮第一次跑只覆盖了 0.5% 的 .text, 差点得出"gp_db 无引用"的错误结论)。

---

## 结论(可直接引用的部分)

1. 数据全局的 GOT 槽(`.got`, 0x426ff0-0x428fe8)**在 RELRO 内, 只读** ⇒ 数据-only 攻击面只能改全局本体, 不能改指针表本身。
2. sidb 全局一律经 `R_AARCH64_GLOB_DAT` 两级间接访问, 直接 adrp 反查会全漏; 本轮给出 30 个候选的地址/大小/GOT 槽/消费者函数数(§A)。
3. 写原语三个入口**每次调用都重读 `gp_db`** ⇒ "先改 gp_db, 再让后续 Create 用新基址"在机制上成立; 但 `CreateStringRecord` 的写起点是 `+0xa`, **覆盖不到 `gp_db` 的前 8 字节池指针**, 必须用 array/binary —— 任务书 B 段的原始设计需要修正。
4. 严格的"免泄露直接 GOT→system"不存在; 现实方案是"一次泄露(探针卡 dump)+ 之后无限重试硬编码", 或"1 字节部分覆盖(ASLR 无关但只能跳到 ±255B)"。
5. 探针 v1 死机与 `delta=0x61de8000` 自洽 ⇒ delta 很可能已正确, 死因是 6 连 `.got.plt` 槽被垃圾覆盖。**下一轮最高价值实验: 两轮探针 dump 对比 `libmpr` 基址, 一次性判定"delta 跨启动是否恒定"**, 这决定重试循环是否必要。
6. **D 段(Flush 逐指令逆向)未完成**, 上轮"Flush 未验证"的状态未改变。
