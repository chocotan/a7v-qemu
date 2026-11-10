# A7M5 最小 QEMU 板级构建

此目录提供 QEMU 11.1.2 的独立补丁和本地 DTC 源码。板级入口为显式 machine 属性 `a7m5=on`，包含已验 UART/alias、原 utimer 启动需要的四路 CXD90201 free-run timer、窄范围 timer/UART SCU reset、16MHz计数器和同源原GIC地址alias。当前目标仅是帮助主会话进入原拍摄主页面与MENU；完整SoC、CP、USB与拍摄不是本切片交付。构建先做host检查，再用独立无kernel qtest/dummy CPUs验证真实虚拟时钟和IRQ，正常QMP quit。详见 [CXD90201-TIMER.md](CXD90201-TIMER.md)。

## 构建与交接

在 `final/a7m5-qemu/` 运行：

```bash
./build-qemu.sh
# 指定另一份相同的本地源包时：
./build-qemu.sh ../../sources/qemu-11.1.2.tar.xz
```

默认源包为项目顶层 `sources/qemu-11.1.2.tar.xz`，只读使用，SHA-256 为
`731b5681e4bb18be313231579b8efd0296c5b015fa36dc533874b639ba838016`。
首次构建运行 configure；已有本项目 `build.ninja` 时直接增量 ninja，由 Ninja/Meson 跟踪源码与配置文件变化。
依赖为 Python 3.12+（`tarfile.data_filter`）、C/C++ 编译器、make、ninja、patch、pkg-config、bubblewrap、flock、flex、bison，以及 glib/zlib 开发文件。QEMU 自行建立本目录的 Python venv；Meson 可使用本机安装或源包携带的 wheel。全程禁下载，bubblewrap 将网络隔离、其他路径设为只读。默认 8 个编译任务，可用 `A7M5_BUILD_JOBS` 调整。

| 产物 | 项目内路径 |
| --- | --- |
| QEMU binary | `runtime/qemu/build/qemu-system-aarch64` |
| DTC binary | `runtime/tools/dtc` |
| 当前构建记录 | `runtime/qemu/build-receipt.json` |
| 后台构建日志 | `runtime/qemu/build.log` |
| 累积补丁 | `source/qemu-a7m5.patch` |
| 源包、补丁、修改后文件与 DTC 摘要 | `source/manifest.json` |

DTC 从相邻交付的 `source/dtc` 本地复制，后续构建只读取本项目副本。其 Makefile 版本为 **1.6.1**，原有 Meson 元数据为 1.6.0。源码中的 GPL/BSD 许可文件保留。

## 主会话使用的接口

在主会话管理的完整命令中使用以下参数：

```text
-machine virt,a7m5=on,secure=off,gic-version=3,acpi=off
-accel tcg -cpu cortex-a53 -smp 1 -m 4G
-nodefaults -display none -monitor none -serial stdio -nic none
```

这些是板级参数片段，入口、DTB、kernel、initrd 和正常退出由 `tools/a7m5_vm.py` 管理；这里没有 guest 启动脚本。

| 项目 | 值 |
| --- | --- |
| 启用方式 | `-machine virt,a7m5=on`；默认 off，无 profile 环境变量 |
| DRAM | `0x200000000` 起，实际大小由 `-m` 决定；`-m 4G` 覆盖至 `0x2ffffffff` |
| UART0 | 上游 `TYPE_SERIAL_MM` 16550A 核心的 `a7m5-uart` 局部子类，phys `0x09000000`；由 machine 的 `a7m5-uart0` 子对象持有 |
| UART reset | `0xfc5e1400/0x300` 与timer由同一DeviceState持有；UART仍是ID4/5的reg0x40 bit8/9，初态0x300、+0x44 W1S、+0x48 W1C；timer仅新增reg0xa0的mask0x55 |
| DW 能力探测 | `0x090000f4..0x090000fb` 8 B 与 `0x090003d0..0x090003d3` 4 B，1/2/4 B 只读零，表示附加功能不存在 |
| 原早期 debug UART alias | phys `0xfc592000`，将原 UART0 的 `0x20` 字节寄存器区直接 alias；共享设备状态、IRQ 和同一 chardev，不增加第二 serial 消费者 |
| 入口计数器窗口 | `0xf4100000/0x1000` 有限MMIO；保留+0x20频率/+0使能原写入合同，真实16MHz计数，未知访问拒绝 |
| 原 hwtimer | 四路 `0xf1a20000 + ch*0x1000`、1MHz free-run、绝对比较及CLR ack；真实IRQ INTID104..107 |
| UART IRQ | GIC SPI index 1，即 INTID 33，level-high |
| UART 寄存器 | regshift 2，little-endian；支持 32 位访问，8 个寄存器共 `0x20` 字节 |
| UART clock | 24,000,000 Hz；模型 baudbase 为 clock/16 |
| GICv3 distributor | virt `0x08000000/0x10000`，原址 `0xf4400000` alias同一个region |
| GICv3 redistributor | 保留 virt `0x080a0000`，不新增未消费的原址alias |
| ARM timer | A7M5 CPU cntfrq为16MHz，原kernel固定换算匹配；62.5ns/tick使用精确正反换算 |
| 文件/PC 装载 | 显式编译 `CONFIG_GENERIC_LOADER=y`，支持 `-device loader,...` |

自动生成的 virt DTB 为 UART0 声明 `ns16550a`、reg-shift 2、reg-io-width 4、24 MHz，并更新 serial0/stdout-path。主会话提供自己的最小 DTB，使用 `snps,dw-apb-uart`、`snps,uart-16550-compatible`、`fifo-size=<16>`，reset 供应者为 `scu,lin-reset`、`0xfc5e1400/0x300`、`#reset-cells=<1>`，UART reset IDs 为 4/5、名称为 `preset`/`s_rst`。板级保持已验标准16550A及两个返回零的DW能力窗口，并增加下述原utimer需要的有限timer/SCU功能；未知DW扩展与SCU位仍拒绝。原驱动实际消费由主会话另验。

## 当前最小timer交付

新binary SHA-256 `c451666d544c5127a2d9156f7d13ff768913b7a754119114872ab5072e9d2ec4`；累积patch SHA-256 `92771c9b98e8c573bf5f6fe83cb48784e36afce4fcdf6ffef00ef007b2c0f99b`。一次集中源码构建中首个编译因link setter API不匹配失败，修正为QEMU11.1.2已有API后完成链接；该失败原件保留。之后两次qtest夹具的IRQ观测接线失败保留，均QMP quit/rc0/无信号；未重复构建未变binary。

最终 `runtime/qemu/board-smoke-3e6l7q14/result.json` 通过64项timer读回、33项UART读回和4项入口/alias物理摘要读回，实际GIC输入72..75各见升降，另验32位回卷。observer改为GIC输入旁观，保留timer→GIC真实连线；输出intercept会断线的失败未当硬件失败回填。owner3635575前后停止、中间仅qtest dummy CPU开放虚拟timer callback，最终QMP quit确认、rc0、无信号。

主会话只移除 `__boottime___udif_init_udif_hwtimer6` blacklist，四路由原UDIF静态表注册，无需新DT节点；其他blacklist不动。原utimer/原AP是否实际消费仍待主单轮VM，完整拍摄主页面/MENU不因host检查而标通过。LOAD/periodic/oneshot未有实际合同，明确拒绝，不扩完整硬件timer。

此前的v8与更早失败/验证记录如下。

## 验证与首版失败

```bash
bash -n build-qemu.sh
python3 -B source/check-build.py
python3 -B source/smoke-board.py
perl runtime/qemu/qemu-11.1.2/scripts/checkpatch.pl --no-tree --no-signoff source/qemu-a7m5.patch
```

`check-build.py` 检查 QEMU 版本、`a7m5` 属性及入口映射描述、generic loader 的 addr/file/cpu-num/force-raw 选项，以及 DTC 高地址内存节点的编解码；receipt 保存 binary SHA-256，并明确 `guest_boot_verified=false`、入口写读回及 UART alias 的 guest 消费未验证。

主会话 v3 在 pre-MMU 写 `0xf4100020` 时发生未映射外部 abort，原记录为 `runtime/runs/20261106-222523-580868/failure-cpu.json`：PC `0x200` / EL1h、X5 `0xf4100000`、X6 `0xf42400`、X30 `0x200a3e8ac`。与 [`FIRST-BOOT.md`](../runtime/research/kernel/FIRST-BOOT.md) 的原 `Image+0x5e8b28` 指令一致：依次向 `+0x20` 写 `16000000`、向 `+0x0` 写 `1`。因此映射独立的 `memory_region_init_ram` 存储区，不预填这两个值，也不将其放进 guest 普通 DDR 的 DT 声明。原 debug helper 从 `0xfc592014` 等待 LSR bit `0x40`，故 alias 的目标是同一个 16550A MMIO region；alias 不复制寄存器或创建第二 UART。该轮不添加原 GIC alias，不启用任何 A7C2 timer。前一版 binary、patch、manifest、receipt 和日志保留在 `runtime/qemu/history/pre-entry-window/`。

首个入口窗口版本导致主 v4 的 `DEVICE: Object ... is not an instance of type device`，原日志在 `runtime/runs/20261106-223003-489375/console.log`，原返回码 -6。最初怀疑 UART helper wrapper 生命周期，因此改为显式 `qdev_new(TYPE_SERIAL_MM)`、由 machine 持有子对象、完成映射和 alias 后才释放本地引用；但专属 smoke `runtime/qemu/board-smoke-bvzfok_4/result.json` 仍实际得到 -6。此失败已否定“只调整 UART 引用即可解决断言”。原 `include/system/memory.h` 的 `memory_region_init_ram` 契约明确禁止非 Device 的非 NULL owner；`system/memory.c:memory_region_register_ram` 无条件 `DEVICE(owner)`，而 MachineState 不是 DeviceState。最终把入口 RAM owner 从 `OBJECT(machine)` 改为 `NULL`（全局 RAM 迁移归属），保留 UART 显式持有。此前两版保存在 `runtime/qemu/history/uart-alias-v4-assert/` 和 `runtime/qemu/history/uart-owned-before-ram-owner-fix/`。

修正后的真实 smoke 为 `runtime/qemu/board-smoke-l72rbfgq/result.json`，绑定 binary SHA-256 `d6bec2a20b06ad9d52b7f21a65bab1f6379172ceab8dbc8f02c6cb236e2cbbd3`。CPU 前后均为 `prelaunch/running=false`；host loader 写入后，QMP `pmemsave` 实际读回入口 `+0x20=16000000`、`+0x0=1`，UART0 scratch `0x0900001c` 和原址 alias `0xfc59201c` 均为 `0x5a`；UART 子对象 realized=true。QMP quit 有确认，owner3534750 正常 rc0 退出、发送信号数组为空、console 无断言。这里只证明 stopped-board 初始化及 host 受控寄存器存储/alias，原 kernel 写入和实际打印消费仍由主会话验证。以后每次构建必须在上述 smoke 通过后才交接，不能只看 help 或旧 receipt。

## v8 UART reset历史基线

v8 binary SHA-256 为 `07331d69db97469b7c2f1f9dd3ea548ba3730fd64a55bc4f65ce2c3013692190`，patch SHA-256 为 `df4696f994f7f2e8aff1dbf8b67aea487526ff2b577e34de7cdaf5bf4de04620`。`manifest.json` 与 receipt 同时绑定六个 QEMU 修改目标及原 `8250_dw.c`、`8250_dwlib.c`、`reset-lin.c` 三个源证据摘要。

原 reset 表的 ID4/5 为 active-low reg `0x40` bit8/9。模型只允许读取 `+0x40/+0x44/+0x48`，只允许向 W1S/W1C 写入 `0x300` mask 内的位；非法 offset、state 直接写及混合未知位原子拒绝，返回 `MEMTX_ERROR` 并输出 guest-error。任何有效 assert 写均调用 UART 的 `device_cold_reset()`。原 16550 核心 reset 只注册在全局回调，单独 cold-reset 无回调；故仅为 `a7m5-uart` 子类安装 reset 适配，调用原 `serial_reset()` 清 IRQ/FIFO/寄存器；`serial.c/.h` 只将既有函数导出，其他 profile 的全局注册和默认行为不变。这里实现 assert 时的 core reset 和 release 状态存储，不模拟时钟门控、其他 SCU 位或完整 reset-held 总线行为。

`8250_dwlib.c` 在固定偏移 `+0xf8` 读 UCV，零代表无附加特性；Sony workaround 则将 `0xf4` 经过 regshift2 后在 `+0x3d0` 做 **readb**。因此两个小 IO region 允许 1/2/4 B 读取零，写入明确拒绝，不映射整片 4 KiB 零 RAM。原 debug alias 仍只有同设备的 `0x20` B 标准寄存器。

真实验证为 `runtime/qemu/board-smoke-bysj2ast/result.json`，原 qtest 请求/回复、物理 mtree、guest-error 均在同目录。4 项入口/alias 读回与 33 项 UART 读回均通过：两路 W1C assert 后 state 分别 `0x200/0x100`，scratch/IER/LCR 清零、LSR 回到 `0x60`；W1S 后 `+0x44` 回读 `0x300`，alias 写入可从 UART0 读回；UCV 32-bit 和 shifted CPR 8-bit 均为零。混合未知位写拒绝且 state/scratch 不变，只读能力写拒绝。qtest 的 ACK 不暴露 `MemTxResult`，判据因此同时要求实际状态、精确映射边界及 guest-error 原件，绝不把 ACK 计作通过。owner3555573 前后 `prelaunch/running=false`，无 kernel、无 CPU 执行，QMP quit 有确认、rc0、无信号。

首轮新 smoke `board-smoke-yv1p8ntk` 是夹具顺序失败：新增真实初始 cold-reset 清掉 loader 预置 scratch；原 rc0/正常 QMP 退出和失败结果保留。将 scratch 写移至初始化后的 qtest，再验同一 binary 即通过，不改硬件或原错误。`runtime/qemu/history/pre-uart-reset-model/` 保留此前已验 binary 和源码/receipt。早期 v4/v5 DEVICE 断言原件同样未改。

首版最小配置遗漏 generic loader。主会话第一次尝试在 QEMU 设备前置即以 rc=1 拒绝，未进入 kernel，原日志保留在 `runtime/runs/20261106-222058-760425/console.log`。该版构建日志和 receipt 保留为 `runtime/qemu/build.log.v1` 与 `build-receipt.json.v1`。额外只查询 `-device loader,help` 时，QEMU 即使输出 `Device 'loader' not found` 仍返回 0，原件保留为 `loader-help-v1.json`；新增内容断言已实际拒绝首版，见 `loader-regression-v1.log`。修正版增加 `CONFIG_GENERIC_LOADER=y`，并把实际选项检查纳入每次构建收尾。

补丁从原始 tar 中的六个修改目标重放后做逐文件 SHA-256 比对；checkpatch 使用 `--no-signoff` 后为 0 错误/0 警告。构建树独占 `runtime/qemu/.build.lock`，不会使用或修改相邻项目构建树。若修改源码后 manifest 拒绝，需审查并更新本目录补丁和摘要；脚本不会自动覆盖不符源码。

本阶段的证据链为：原 DTB 的 DW UART/4 GiB DDR/GICv3 声明与 v3 pre-MMU abort → 显式 UART/RAM profile、共享早期 UART alias 及精确 4 KiB 入口存储 → 源码重放、编译和 host 工具检查 → 无 kernel 停止板级的受控写读回及 QMP 正常退出 → 主会话独立 loader/guest probe。原固件启动、kernel 实际 MMIO 消费、中断和原用户空间消费均由主会话另记，本构建记录不将它们标记通过。

主会话后续 v8 `20261106-225653-552757` 已实际验收原 Linux 5.15.179、LIN reset / DW ttyS0 probe0、root 身份读回、RAM 内容比对删除和 QMP 正常退出，见 [原内核验收](../validation/kernel-boot.json) 与 [移植报告](../report/2026-11-06-a7m5-bringup/README.md)。本文件的 host receipt 保持 `guest_boot_verified=false`，表示构建检查自身没有运行原 kernel；不回填旧失败或 host 结果。完整相机启动、原 AP / LCD / MENU 与拍摄仍未通过。
