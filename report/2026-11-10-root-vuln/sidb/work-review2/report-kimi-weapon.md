# Sony A7M5 SIDB→GOT→system 武器化利用链完整推演

## 执行摘要

在“探针 v2 已成功泄露 `libmpr_base` 与 `libc_base`”的前提下，**首选仍是数组记录精确覆盖 `strnlen@got`，随后由 NRT 槽的第一笔 `strnlen(path,0x106)` 转为 `system(path)`**。这条链的控制流和命令执行时序可以静态闭合，但真机 root 仍须以新生成且内容正确的 `P` 文件验收，不能把探针 v1 的死机重启记成 RCE。

本轮有四个新结论：

1. **`system()==0` 是最稳路径，不是失败。** `sub_1f25f0` 把返回值当长度；0/1 会走 `0x407` 错误返回，ConvW 随后提前清理，但不会撤销已经执行的命令。触发串应以 shell 内建 `echo` 或 `:` 收尾。
2. **非零大返回值才危险。** 例如 shell 退出 127 返回 `0x7f00=32512`，会在 `0x1f26a4` 用约 32510 的偏移写栈外；`system()==-1` 更会形成约 +4 GiB 的无效访问。成功 `P` 在返回前已经写完，因为该 glibc 的 `system` 同步等待 shell。
3. **当前诊断命令的挂载点解析有实质错误。** `/proc/mounts` 的第二字段才是挂载点，第三字段是文件系统类型；现有 `cut -f3`/旧 awk 草案会得到 `exfat` 而非目录。并且 `cut` 没有 PATH 目录 symlink。可改用 shell `set -- ...; d=$2`，避免 awk/cut。
4. **`gp_db[1]` 重定向不是单纯改基址。** Create 尾部的 `SetFlushArea` 立即重载新指针并读 `new_base+0x30`，后续 Create 还从新基址读取 R/count/hint/bitmap。可行方案必须让新基址指向受控伪头；在数组写可用时，完整 8 字节重写到原池内伪头比字符串低 2/3 字节部分覆盖更合理，但复杂度仍高于直接 GOT 方案。

本轮只做离线静态分析和既有真机现象推演；未写卡、未启动新 VM、未执行真实设备命令。

## 范围、样本与证据等级

授权范围沿用 `m5card/README.md`：用户自有 Sony α7M5，固件 `35020_04.2026041302`；同案例只读分析约定见 `m5card/independent-k123/scope.md`。`network_profile=offline`。

| 项 | 值 |
|---|---|
| 目标 | `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so` |
| SHA256 | `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` |
| 格式 | ELF64 AArch64 shared object，stripped |
| libc | `original-root/lib/aarch64-linux-gnu/libc-2.31.so` |
| libc SHA256 | `69128523631e868c86a2552e0f1768c29e03652a9e733a0fc2191bb9912856e7` |
| 工具 | Capstone 5.0.7、pyelftools、readelf、aarch64-linux-gnu-objdump |
| 真机新输入 | 用户本轮陈述：v1 写 `libmpr+0x429b57` 后死机重启；v10 写 `0x42995c` 后存活到 strnlen |

真机新现象在本报告中作为用户提供的观察使用；本轮没有取得新的串口日志、崩溃 PC 或卡上读回文件，故不虚构崩溃指令地址。

## A. 最终武器卡：逐环节与失败模式

### A1. 写入和触发时序

最终形态保持现有数组方案：

```text
CreateBinaryRecord @ HINT=108400
  → 40B 写落 libmpr+0x42995c（v10 真机曾带存活到 strnlen）
CreateArrayBinaryRecord @ HINT+1=108401
  → data[0] 落 libmpr+0x42d4af
  → data[1..8] 落 strnlen@got 0x42d4b0 = libc_base+0x40598
NRT 槽 sub_1f25f0
  → 0x1f2650: bl strnlen@plt
  → 实际 system(idx2 的完整 A:/...;cmd;... 路径)
```

数组写的优势是 `data[1..8]` 可以包含完整小端指针及 NUL，不受字符串文件名/终止符约束。探针 v2 后应使用**当次泄露计算的 `libc_base+0x40598`**，不再使用 QEMU 旧常量 `0x7ff7652598`。

写后仍须满足两个条件：

- 数组记录的 checksum、`SetFlushArea` 等尾部操作能在 GOT 已损坏的情况下返回；这些目标本身没有被当前数组数据覆盖，静态上可行。
- 从数组写结束到 NRT 第一笔 `strnlen` 之间，不得调用被记录头、32B 数据或 checksum 附带破坏的相邻槽。当前写不只影响 `strnlen`：`data[9..31]` 还会覆盖 `SECVLT_get_attr`、相邻内部函数槽及 `Fsys_Format` 的部分字节；记录头和 checksum 也有额外足迹。v1 死机正说明“槽在可写 GOT 页”不等于“槽无活跃消费者”。

因此，真机 v1 的证明边界是：**写路径触发、目标区可写且存在活跃消费者**；它不是 strnlen 命中证明，也不是 system 执行证明。

### A2. system 返回值到底怎么崩

`sub_1f25f0` 的真实指令序为：

```asm
0x1f2650  bl   strnlen@plt          ; 劫持后 = system(path)
0x1f2654  str  w0, [x21]            ; 保存为字符串长度
0x1f2658  cmp  w0, #1
0x1f2660  b.ls 0x1f27a8             ; 无符号 <=1
...
0x1f2680  sub  w26, w0, w26, lsl #1 ; A:/ 路径会再减 2
...
0x1f26a4  strb wzr, [x25,w26,uxtw]  ; 以伪长度定位终止符
...
0x1f27a8  mov  w0, #0x407
```

| system 返回 | 典型原因 | 下游结果 | payload 是否已运行 |
|---|---|---|---|
| `0` | shell 最后命令退出 0 | 立即返回 `0x407`；最稳 | 是，若 spawn 成功 |
| `1` | 被信号以特定状态结束等待等少见情形 | 同样走 `0x407` | 视 shell 状态 |
| `2..255` | 信号状态或小状态值 | 被当长度，可能继续但语义错误 | 通常已开始执行 |
| `256` | 最后命令 `exit 1` | 去盘符后伪长度 254，暂未越出 4 KiB 缓冲，但后续逻辑不可信 | 是 |
| `32512 (0x7f00)` | 最后命令退出 127，例如命令不存在 | 去盘符后约 32510，`0x1f26a4` 栈外写，可能 SIGSEGV/栈破坏 | 前面的命令可能已执行，最后一条失败 |
| `-1 (0xffffffff)` | spawn/wait 失败 | 去盘符后 `0xfffffffd`，约 +4 GiB 访问，极可能崩溃 | spawn 失败时完全没有 |

NRT 调用点之后：

```asm
0x2104cc  bl   sub_1f25f0
0x2104d0  cbnz w0, 0x210018         ; 0x407 → ConvW 统一错误出口
```

所以主链正常成功时，**MAIN/WAV 不再处理是预期结果，不是利用失败**。ConvW 的错误清理不撤销文件副作用。

### A3. 崩前 P 是否完成：是，前提是命令顺序正确

目标 libc 的 `__libc_system@0x40598` 跳到内部 `do_system@0x3fff8`。实测反汇编显示它：

1. 设置信号掩码和 spawn 属性；
2. `0x40174` 调 `posix_spawn`，参数为 `/bin/sh`、`sh -c <payload>`；
3. `0x4020c` 调 `__waitpid` 同步等待子进程；
4. 返回原始 wait status，或失败时返回 -1。

因此 system 不是“异步点火后立即返回”。只要命令串按以下顺序：

```sh
...;cp /proc/$PPID/maps "$d/P";sync;echo 0062.MP4
```

则 `P` 的创建与 `sync` 都发生在 system 返回、ConvW 报错或任何后续崩溃之前。最后 `echo` 是 shell 内建，既满足片段号尾部约束，又强制返回 0。

`P` 作为成功信号仍须满足：测试前不存在旧 `P`，测试后读回内容确为媒体进程 maps，含预期 `libmpr.so`/libc 映射。单独看到一个历史同名文件不算新收据。

### A4. PATH、cwd 和当前 payload 的具体坑

固件事实：

- `/bin/sh -> ../bb/bin/busybox`。
- `/sbin/init` 导出 `HOME=/` 和 `PATH=/sbin:/bin:/usr/sbin:/usr/bin:$PATH`。
- `/bin/grep`、`/bin/cp`、`/bin/sync`、`/bin/echo` 等存在；`cut` 虽可由 BusyBox 提供，却没有 `/bin`、`/sbin`、`/usr/bin`、`/usr/sbin` 对应链接。
- `system` 继承媒体进程环境和 cwd。`./P` 会写继承 cwd，不保证是卡挂载点，不能替代 `$d/P`。

当前 `build_card.py` 的解析：

```sh
d=$(grep -m1 exf /proc/mounts|cut -d' ' -f3)
```

有两个独立问题：

1. `/proc/mounts` 格式是 `device mountpoint fstype options ...`，所以挂载点应为 **字段 2**，不是字段 3。
2. `cut` 依赖 BusyBox standalone-applet 行为；仅有 applet 清单不足以证明裸 `cut` 可由该 PATH 找到。

更短且消除这两个依赖的形式是：

```sh
set -- $(grep -m1 exf /proc/mounts);d=$2;cp /proc/$PPID/maps $d/P;sync;echo 0062.MP4
```

`set`、命令替换和 `echo` 是 shell 功能；grep/cp/sync 均有 `/bin` 链接。要彻底消除 PATH 疑问，可写 `/bin/grep`、`/bin/cp`、`/bin/sync`，但仍须受记录路径 148B 限制。`$PPID` 在 system 直接spawn的 shell 中应为媒体进程 PID；生成 `P` 后仍要读回核实 maps owner。

开头的 `A:/PRIVATE/.../C0062` 会被 shell 当作不存在的命令并返回 127，但分号列表会继续执行；只有**最后**命令的状态成为 system 返回值，所以末尾 echo 很关键。

### A5. fork/exec 与资源限制

静态证据不支持“相机禁止创建进程”：

- 本版 glibc system 走 `posix_spawn`，内部由 libc 完成 clone/fork/exec 语义。
- `bootin.elf` 本身有真实 `fork`、`execve`、`waitpid` 调用，并用于启动媒体进程。
- `im.elf` 也导入 `fork`，未导入 `setrlimit/prlimit/seccomp`。
- 启动脚本未见 ulimit；`bootin.elf` 的 `getrlimit(7)` 是读取 `RLIMIT_NOFILE` 以关闭继承 FD，不是设置进程数限制。
- 既有整机审查未发现 seccomp、SELinux/AppArmor 或降权。

仍需保留运行时失败分支：PID/内存耗尽、cgroup 或实际 `/proc/<pid>/limits` 未在本轮真机读取，可能令 spawn 返回 `EAGAIN/ENOMEM`。此时没有 `P`，且 `system==-1` 很可能随后在 `0x1f26a4` 崩溃。静态“允许 fork”不等于已实测本次插卡时资源充足。

## B. gp_db[1] 重定向备选

### B1. 需要知道什么，v2 dump 能否提供

实际媒体池指针位于 `gp_db[1] = libmpr+0x506048`；`0x506040` 是数组起点/`gp_db[0]`。

v2 的 GOT dump **不直接覆盖** `0x506048`，所以不能从窗口中直接读出旧池指针。但如果 dump 中识别出某个已知 GOT 槽，则可由几何反推：

```text
P  = gp_db[1]
B  = libmpr_base
F  = 该 GOT 槽在 DATABASE dump 中对应的 pool 相对文件偏移
Go = 该槽的 libmpr 相对偏移
P + F = B + Go
=> P = B + Go - F
=> delta = B - P = F - Go
```

因此“成功且槽位归属无歧义”的 v2 泄露可同时确定 B、libc、delta 和 P；若只识别出 libc 指针、不能确认 dump 对应哪个 libmpr 槽，则上述推导不成立。

### B2. L=2/3 部分覆盖的真实语义

若字符串数据恰好从 `gp_db[1]` 首字节开始，长度 L，源串中间不能有 NUL：

```text
L=2: P' = (P & ~0x00ffffff) | b0 | (b1<<8)
     byte2 被终止 NUL 清零，byte3..7 保留；b0/b1 不能为 0。
     只保留原 16 MiB 区域，高字节不变，通常得到非页对齐指针。

L=3: P' = (P & ~0xffffffff) | b0 | (b1<<8) | (b2<<16)
     byte3 被清零，byte4..7 保留。
     这不是“同 16 MiB”，而只是同 4 GiB 区域。
```

所以不能仅凭“同 16 MiB 窗口”就认定可指向原池内另一个偏移。特别是原池页对齐、低位含零，而字符串内容又不能写内部 NUL；L=2/3 得到的新地址是否已映射、是否含可用头部，需要旧 P 和实际 maps 知识。

记录头也不是免费副作用：若数据从 `gp_db[1]` 开始，记录基址约为其前方 `0xa/0xc`，头部写会碰 `gp_db[0]`，尾部 checksum 还会写更远的 `.bss`。这些位置可写不代表没有消费者。

### B3. 同函数尾部和第二次写的硬门

即使新指针数学上可写，仍有两个立即消费者：

```asm
; CreateArray/CreateString 尾部调用 SetFlushArea
0x1f18f4  ldr x3, [gp_db_GOT]
0x1f18f8  ldr x3, [x3, slot*8]   ; 立即取得 new_base
0x1f18fc  ldr w4, [x3,#0x30]     ; 立即读取 new_base->R
```

下一次 Create 也会从 new_base 读取 R、payload/chunk、count、hint 和 bitmap。**旧 P 中的原始 R/count/hint 不会自动跟着指针迁移。**

一个可实现的完整设计应是：

1. 用第一笔数组写把 `gp_db[1]` 全 8 字节改为 `P'=P+k`，其中 `P+k` 仍在原始已载入 10 MiB 文件映像内。
2. 在原 DATABASE 文件偏移 k 预先放第二份伪头，配置 R'、count'、hint'、bitmap 和各 chunk 字段。
3. 保证 `SetFlushArea` 读取 `P'+0x30` 成功，ConvW 数组收尾对 new_base 的引用也安全。
4. 下一次 Create 才按 `P'+0x10000+(u32)(idx'×R')+field` 写最终目标。

数组记录可以直接携带 `P'` 的完整 8 字节，并可用其余字节保留 `gp_db[2..4]`，不必受 L=2/3 的终止 NUL 限制。可是 ConvW 在数组创建后、五槽循环前还会重新加载 gp_db 做数组关联操作，故“伪头设计”只是必要条件，完整链仍需指令级验证。

**裁定：B 是有潜力的二次任意写/读方案，但目前不如 A 闭合。** 只有直接 GOT 几何或附带写无法解决时才值得优先投入；不能把一次部分覆盖公式当成任意写已完成。

## C. 其它 GOT 目标和攻击者字符串消费者

### C1. execve/popen 类

`libmpr.so` 的未定义导入中有 `system`，没有 `popen`、`execve`、`fork/vfork/posix_spawn` 导入。fork/execve 存在于 libc/bootin 的实现或导入中，不是修复链里另一个可直接覆盖的 libmpr GOT 命令执行槽。

所以本链没有“比 system 更直接的第二个 execve/popen 槽”。其它路线仍是把某个以路径为 x0 的 GOT 调用改指 system。

### C2. strstr：确定存在，但会重复执行

`strstr@got = 0x4292c8`。在 `sub_1f25f0` 正常 strnlen 之后，以下三处均以派生路径缓冲 `x25` 为 x0：

```text
0x1f272c  strstr(x25, pattern1)
0x1f273c  strstr(x25, pattern2)
0x1f274c  strstr(x25, pattern3)
```

将 strstr GOT 改为 system 后，x1 的 pattern 会被 system 忽略，派生路径仍含前置命令。缺点是：

- system 返回 0 被当成“未找到”，三个调用会顺序执行 payload 三次，后续路径槽还可能继续触发。
- 返回非零会被当成字符指针并做差/拷贝，极易崩溃。
- 到达 strstr 前已有路径掩码/替换，必须保证命令位于未改区域。

仅适合幂等、多次执行无害的 payload，优先级低于 strnlen。

### C3. string_hash：返回语义较好，但创建分支未闭合

`sidbhash::string_hash@got = 0x42da48`。`CreateStringRecord` 尾部：

```asm
0x1f2478  mov w1, w19          ; 长度
0x1f247c  mov x0, x22          ; 原路径源串
0x1f2480  bl   string_hash@plt
...
0x1f24a4  mov  w0, #0
```

改指 system 后，返回值只被当作 32 位 hash 传给 `regist`，不会像 strnlen 那样成为内存长度；CreateStringRecord 最后仍返回 0。这是更温和的返回语义。

但它只在 `SearchStringRecord` 后进入 CreateStringRecord 时触发（`0x1f276c→0x1f2784`）。当前 idx2 路径已经预置在 DB，若搜索命中就会跳过 Create，根本不到 string_hash。因此它是**条件候选**，不是当前卡的等价替换；需要专门构造搜索 miss 并重新验证触发串。

其余 strlen/strchr/strrchr/strncasecmp 在全库有调用，但本轮没有证明它们在数组写后、NRT 触发前以攻击者路径为 x0 被调用。`strncpy/stpncpy/__snprintf_chk` 的 x0 是目标缓冲，`SearchStringRecord` 的 x0 是 slot，不能直接换 system。

## D. 跨 boot delta 与自适应设计

### D1. 一次泄露用于下一 boot 的风险

历史 QEMU 样本只能提供先验：12 例中 10 例 `delta=0x61de8000`，另两例为 `0x612e3000`、`0x63aee000`，极差约 40 MiB。它不是“真机下一 boot 有 83.3% 不变”的统计证明。

v1 与 v10 都按主 delta 计算并呈现与预期 GOT 区域一致的行为，增强了“真机这些轮次确为主 delta”的判断；但 v1 没有泄露绝对基址，不能排除下一次启动变化。

要区分两个独立变量：

| 变量 | 影响 | 变化后的典型结果 |
|---|---|---|
| `delta=B-P` | 决定数组写是否落到 strnlen GOT | 写偏：未映射崩溃，或踩其它映射/活跃槽 |
| `libc_base` | 决定 data[1..8] 的 system 绝对值 | 即使 GOT 写中，也跳到旧地址/错误代码，无 P、挂死或崩溃 |
| `libmpr_base` 单独变化 | 若 delta 不变，当前写公式不直接用 B | 可不破坏几何；但 gp_db 推导和泄露解释需更新 |

因此真正需要复用的是 **`(delta, libc_base)` 联合状态**，不是单独 delta。下一次 boot 两者都重新抽样时，v2 的绝对 system 地址可能先于几何失效。

### D2. 多记录覆盖多候选 delta 并非自适应

静态 DB 没有“观察本次布局后选择正确记录”的分支。把低/主/高三个候选各做一条数组写，只意味着实际布局下产生三处不同落点；任何一笔较早的错误写都可能先崩溃或破坏活跃消费者。

以当前 `data[0]` 目标偏移 `0x42d4af` 为例，候选几何在实际主 delta 下的偏移会变为：

```text
低候选 → libmpr-0x6d7b51（库基址以下）
主候选 → libmpr+0x42d4af（期望 GOT）
高候选 → libmpr+0x21334af（远超本库末尾）
```

其它 actual/candidate 组合同样会落到库下、库后很远的未知映射。当前没有证据证明所有 decoy 落点在每一种组合下都可写且无消费者；也没有机制防止正确 GOT 写在下一笔 strnlen 立即提前触发。因此**不推荐盲喷多 delta 记录**。

只有同时满足以下条件才可重新考虑：所有候选在所有布局下的附带落点均已证明安全；错误候选不会终止修复；触发严格延迟到最后；所有 system 地址候选也一致。现有证据不满足。

### D3. 更实际的自适应顺序

1. **首选同一媒体进程生命周期内泄露→改卡→重插**，不要断电重启。这样 B/libc 不变；但拔卡可能 Unload/free 池，重插后 P/delta 仍须二次确认，不能默认不变。
2. 若必须下一 boot，先在多个完整冷启动重复 v2，直接统计 `(delta,libc_base)` 联合分布，再只选最高频的一对；这仍是概率利用，不是自适应保证。
3. 武器 payload 第一件事仍写当前 maps 到 `P`。`P` 同时证明 system 和给出本轮真实布局；无 P 时结合 DB 是否增长、marker/flush 区和是否重启区分“修复未触发”“delta 写偏”“libc 旧值”“spawn 失败”。
4. 不把 v1 死机、相机一直加载或 DB 变大单独记为 root；只有新鲜且内容匹配的 `P` 才是端到端成功。

## 最终优先级与验收判据

| 排名 | 路线 | 当前裁定 |
|---|---|---|
| 1 | 数组 data[1..8]→strnlen GOT，NRT 立即触发，末尾 echo 返回 0 | 静态最完整；优先真机验收 |
| 2 | gp_db 全指针重写到原池内伪头，再二次写 | 可行设计方向，但立即消费者和 ConvW 收尾待验 |
| 3 | string_hash GOT→system | 返回语义好，但必须强制 Create 分支 |
| 4 | strstr GOT→system | 可达性较强，重复执行/非零指针语义差 |
| 不采用 | 多候选 delta 盲写 | 无自适应能力，早期错误写风险不可控 |

最小真机通过标准：使用 v2 当次推导值；预删旧 P；触发串修正挂载点字段并末尾 echo；插卡后读回 P，确认其 maps owner 和 libmpr/libc 地址；同时记录是否发生 `0x407` 后的修复错误/重启。**P 出现即命令执行已发生，即使相机随后崩溃；P 缺失则需按上述四类失败分诊，不能直接否定 GOT 写。**

## Evidence → Finding → Path

### Evidence

| ID | source_ref | repro_command / 来源 | content_hash |
|---|---|---|---|
| E-vuln | `report-kimi.md`、`verified-disasm.txt` | 既有 Capstone/readelf 复核；本轮再次查看关键指令 | libmpr `23a1cd…d88a` |
| E-trigger | `dis_0x1f25f0.txt`、`dis_0x20f900.txt` | 查 `0x1f2650/2654/2658/2660/26a4` 与 `0x2104cc/4d0` | n/a |
| E-system | `libc-do-system.txt` | `aarch64-linux-gnu-objdump -d --start-address=0x3ff80 --stop-address=0x40598 <libc>` | libc `691285…56e7` |
| E-env | `original-root/sbin/init`、`init2`、rootfs symlinks、im/bootin imports | 只读查看 PATH、`/bin/sh`、fork/execve/getrlimit | n/a |
| E-layout | `sidb/LAYOUT.md`、用户本轮真机新现象 | 既有 12 样本统计；v1/v10 真机观察由用户提供 | n/a |
| E-imports | `readelf -Ws/-rW libmpr.so` | system/strnlen/strstr/string_hash 槽；无 popen/execve 导入 | libmpr 同上 |

### Findings

| ID | 结论 | evidence_ids | 状态 | 置信度 |
|---|---|---|---|---|
| F-A1 | system==0 导致 0x407 提前退出，是最稳成功返回路径 | E-trigger,E-system | 静态确认，真机待 P | 高 |
| F-A2 | 大非零返回会被当长度；127/-1 有明确栈外写风险 | E-trigger,E-system | 静态确认 | 高 |
| F-A3 | 当前挂载点取错字段且裸 cut 有 PATH 风险 | E-env | 静态确认 | 高 |
| F-A4 | fork/spawn 无静态禁阻，运行时资源限制未测 | E-system,E-env | 条件结论 | 中高 |
| F-B1 | gp_db 改写后必须提供新基址伪头并过立即重载 | E-vuln,E-layout | 静态确认必要条件 | 高 |
| F-B2 | v2 可反推 P，但不直接 dump gp_db；L2/L3 有强制 NUL | E-layout,E-vuln | 静态确认 | 高 |
| F-C1 | strstr/string_hash 是备选，但各有重复/创建门 | E-trigger,E-imports | 条件候选 | 中 |
| F-D1 | 下一 boot 须关注 delta 与 libc 联合变化；多记录盲喷非自适应 | E-layout | 推演结论 | 高 |

### Paths

**P-main（attack，静态闭合、真机未验收）**

```text
crafted DB / MEDIAPRO / THM 失配
 → Update → ConvW
 → CreateArray data[1..8] = 真机 libc_base+0x40598 → strnlen@got
 → NRT sub_1f25f0 → system(idx2 path)
 → shell 同步执行 cp maps→P、sync、echo
 → system 返回 0 → 0x407 → ConvW 清理
```

残余风险：delta/libc 跨 boot、附带 GOT 消费者、实际 spawn 资源、P 挂载点解析。

**P-gpdb（attack，条件路径）**

```text
第一笔数组写 gp_db[1]=P+k
 → SetFlushArea 立即读取伪头 R
 → ConvW 数组收尾安全（待验）
 → 下一 Create 使用伪头 R'/count'/hint'/bitmap
 → 第二次池外写最终目标
```

残余风险：伪头布局、头部/checksum 旁路写、数组关联消费者、两阶段创建顺序。

## 复现命令与本轮未做事项

```bash
LIB=final/a7m5-qemu/runtime/original-usr/lib/libmpr.so
LIBC=final/a7m5-qemu/runtime/original-root/lib/aarch64-linux-gnu/libc-2.31.so
sha256sum "$LIB" "$LIBC"
readelf -rW "$LIB" | grep -E 'system|strnlen|strstr|string_hash'
aarch64-linux-gnu-objdump -d \
  --start-address=0x3ff80 --stop-address=0x40598 "$LIBC"
```

未运行真实设备、未写武器卡、未获得 v2 泄露值、未执行完整 system、未验证 gp_db 两阶段创建。报告不将任何静态路径记为“真机 root 已通过”。
