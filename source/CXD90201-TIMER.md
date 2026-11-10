# CXD90201：原 utimer 启动的最小 timer 切片

目标是让主会话继续推进**原拍摄主页面与 MENU**。此实现只覆盖 A7M5 Linux 5.15.179 实际消费的 timer/clock/IRQ 合同，不把完整 timer 或 SoC 模拟作为本阶段目标。没有运行原 kernel、bootin、appFw，也没有修改 `tools/`、主测试或原固件。原 VM 的实际 hwtimer/utimer 消费由主会话下一轮验收。

## 主会话接线

1. 从 `initcall_blacklist` **仅去掉** `__boottime___udif_init_udif_hwtimer6`；其他 GPIO/DMA/USB/WDT/power blacklist 不变。
2. 四路 hwtimer 来自原 UDIF 静态 `udif_devices` 表，不新增 DT timer 节点。保留原 Sony IO iomap，覆盖 `0xf1a20000..0xf1a23fff`、`0xfc5e10a0`、`0xfc5e14a0` 和 `0xf4400000` 的原 VA。
3. 保留当前 GICv3 DT 地址 `0x08000000` / `0x080a0000`；QEMU 把 `0xf4400000/0x10000` alias 到**同一** distributor MemoryRegion。原 hwtimer 观察到的初始化/affinity/expiry 路径没有直接 GICR 物理地址消费，因此本切片不加额外 `0xf4480000` alias。
4. 保留 UART `scu,lin-reset` 节点 `0xfc5e1400/0x300`、ID4/5 和 reset-names。新的 timer/SCU DeviceState 统一持有该区域，UART bank与timer bank分开存储。hwtimer直接写 SCU，不需要新增 reset provider DT节点。
5. A7M5 board在每个 CPU realize前设置 `cntfrq=16000000`。主 DT architected timer若有 `clock-frequency` override，应同为16000000；无需更改原 kernel指令。仍使用主会话自己的两CPU、memrsv与initrd布局。
6. 原入口仍必须先向 `0xf4100020` 写16000000，再向 `0xf4100000` 写1；模型不预填 fake enabled/ready。

## 原 ABI 与实现范围

原证据：[既有只读调查](../runtime/research/modules/EARLY-MODULES.md)、[本轮身份与代码窗口](timer-origin.json)。所有常量均取 A7M5 本次原 Image / `.ko` 和 Sony公开源码，没有复用 A7C2 常量。

| 资源 | 最小实现 |
|---|---|
| hwtimer | `0xf1a20000 + ch*0x1000`，ch0..3；32位、1MHz free-run |
| IRQ | GIC INTID104..107，即 SPI input72..75；QEMUTimer使用 `QEMU_CLOCK_VIRTUAL` 触发真实 IRQ线 |
| CTRL +0 | 原值 `0x32` 停止、`0x1032` free-run/IRQ off、`0x1132` free-run/IRQ on；其他模式原子拒绝 |
| CLR +4 | bit4清计数、bit0清pending；写0不改变状态；不是空ACK |
| CMP +8 | 32位绝对比较期限；跨32位回卷安排真实下一期限 |
| READ +0xc | 当前真实计数；停止/时钟门控时保持；中断ack不清计数 |
| clock | `0xfc5e10a0` DATA / +4 W1S / +8 W1C，mask0xff；每路PCLK/DCLK占两位 |
| reset | `0xfc5e14a0` DATA / +4 W1S释放 / +8 W1C断言，mask0x55；每路bit2*ch |
| UART reset | `0xfc5e1440/44/48` 维持已验mask0x300与ID4/5行为；assert仍调用原UART core cold-reset |
| common counter | `0xf4100000/0x1000` 改为有限MMIO；CNTCR+0、CNTFID0+0x20保留入口写入；只读+8/+0xc提供64位16MHz计数 |
| GIC原地址 | `0xf4400000/0x10000` alias同一GIC distributor，`0xf440020c` 实际修改INTID104..107 pending |

`hwtimer_probe` 在原Image+`0x3d5d18` 逐路初始化；ch3调 `hwtimer_sync_timers`，无条件reset/start四路，因此不能因guest只启两CPU就缩减为两路。`utimer_init_counter` `.text+0x193c` 立即经 `.text+0x1ecc` 调 `hwtimer_read_clock_cpu(0)`，所以不能只让模块链接而继续屏蔽builtin probe。

原 handler先CLR1，再写CTRL0x1032，再逐项消费到期软件timer。模型pending由实际期限产生，ack会降低同一IRQ；free-run持续计数，下一软件期限由原handler重新arm。错过期限时原 `hwtimer_on.isra.0` 直接写 `0xfffffffff4400200 + 4*(irq>>5)`，本模型不私造第二份GIC状态。

### 明确的未知项

公开头虽然定义 TIMERLOAD(+0x10)、periodic和oneshot数值，但本次实际hwtimer/utimer消费窗口没有给出其计数重装/重复中断合同。因此LOAD访问、未消费模式和未定义status offset明确返回 `MEMTX_ERROR` 并记guest-error，**不猜其成功值**。本任务需要的原free-run比较路径已经实现；未来若原AP确实消费这些寄存器，再凭新证据扩展。

common counter +8/+0xc是显式功能读回视图；本次原消费证据为入口CNTCR/CNTFID0写入以及CNTVCT读取，没有把这两个新MMIO读back当作原AP已消费。CTR使能后的计数按125ns/2tick精确推进、disable保持；CPU architected counter另按虚拟时钟推进，原入口只设置一次enable的路径为当前合同，未实现关闭该控制位后对所有CPU计数源的硬件门控。

所有未支持SCU offset、未知位或混合合法/非法mask的写都在修改状态前拒绝。32bit宽度之外由MemoryRegion访问约束拒绝。没有把整SCU映成零RAM，也没有引入CP、USB或capture资源。

## 16MHz architected counter的必要换算

原 `udif_cycles_to_usecs` 固定 `(cnt+8)>>4`，`utimer_read_freerun` 读取CNTVCT_EL0；默认QEMU Cortex-A53的62.5MHz与这个原ABI不符。只设置CPU的16MHz属性还不够：上游 `gt_cntfrq_period_ns` 将62.5ns截成62ns，counter会快约1.6%。

本补丁只在 `gt_cntfrq_hz==16000000` 时使用精确 `floor(ns*2/125)` 与反向 `ceil(ticks*125/2)`；GT PPI、WFE/WFxT deadline统一经纳秒提交，避免读counter与deadline各用一种比例。其他频率保留原整数周期行为。转换做INT64时间上限检查；没有改CPU指令语义、原firmware或AP计时参数。

## 代码与历史

累积补丁仍是 [qemu-a7m5.patch](qemu-a7m5.patch)，[manifest.json](manifest.json) 保存11个QEMU目标的官方before / 当前after SHA、完整patch SHA及8个Sony timer源码摘要。核心新增文件是 `hw/timer/cxd90201.c`；board中移除旧入口RAM、旧独立UART reset回调，改为同一DeviceState拥有timer/common-counter/clock/reset四个region。timer设备显式禁止迁移，防止未保存时钟/IRQ状态的迁移被误接受。

原已验v8 binary SHA `07331d69db97469b7c2f1f9dd3ea548ba3730fd64a55bc4f65ce2c3013692190`、patch、manifest、receipt、脚本和六个原修改文件已逐字节保存在 `runtime/qemu/history/pre-cxd90201-timers-v8/`，其 `preserved.json` 绑定全部历史摘要。不替换旧失败或旧验收。

`build-qemu.sh` 仍用现有独占锁和网络隔离构建；DTC内容相同则不重写 `runtime/tools/dtc`，本轮写范围保持 `source/`、该脚本与 `runtime/qemu/`。

## 验证范围

构建由 `runtime/qemu/run-timer-build.py` 管理首轮，原 `timer-build-v9.log/json` 保留编译API失败。必要link修正后的 `timer-build-v9-link-fix.log` 已实际完成链接和host检查，随后夹具失败原件保留；仅改夹具后在同一binary运行最终qtest，没有为未变C源码重复构建。原源码重放在 `runtime/qemu/patch-check-cxd90201-timer/`，按官方before SHA与生成after SHA逐项核对，fuzz=0；checkpatch已为0 errors / 0 warnings。

现有 [smoke-board.py](smoke-board.py) 保留UART的状态/alias/非法访问检查，并调用 [cxd90201_checks.py](cxd90201_checks.py)。测试使用 `-accel qtest -smp 2` 的dummy CPUs、无kernel/firmware；QMP cont只开放虚拟时钟callback，不执行CPU指令，最终stop后正常QMP quit并核owner rc，无信号收尾。

最少内容检查：四路计数推进、每路比较期限前后真实IRQ与同GIC pending、ack清除、停止与clock gate不产生新到期、单路reset与UART互不破坏、跨32位回卷、原GIC地址和upstream地址双向set/clear同源、16MHz common counter/禁用/恢复、未知mode/LOAD/SCU写的原子拒绝。结果必须同时依据实际读回、IRQ事件和guest-error，不能把qtest的OK当作MemTxResult或功能完成。

最终 `runtime/qemu/board-smoke-3e6l7q14/result.json` **通过**：64项timer读回、33项UART读回和4项入口/alias物理读回；原GIC输入72..75均实际raise/lower，32位回卷再触发一组72升降。owner3635575 QMP quit已确认、rc0/已退出、无VM信号。CPU前后prelaunch/paused，中间仅qtest dummy CPU允许虚拟时钟callback，没有执行kernel或CPU指令。

最终binary SHA256 `c451666d544c5127a2d9156f7d13ff768913b7a754119114872ab5072e9d2ec4`，patch SHA256 `92771c9b98e8c573bf5f6fe83cb48784e36afce4fcdf6ffef00ef007b2c0f99b`；manifest、11个实际源码SHA和build receipt再次读回核同。集中交接状态见 `runtime/qemu/timer-handoff.json`。

失败同样保留：首次编译使用了该QEMU版本不存在的link setter，已在 `history/cxd90201-first-compile-failure/` 保存patch/manifest/原日志。无kernel `board-smoke-jcy2owtn` 因未指定SysBus IRQ group未能安装observer；`board-smoke-l6mznql3` 进一步证明qtest输出intercept会断开原GIC接收者，因此改用GIC输入的旁观observer，未修改硬件来迎合测试。两轮都正常QMP quit/rc0/无信号；不回填旧失败。

原kernel builtin hwtimer probe、原utimer模块和原拍摄主页面/MENU未由本子任务运行或验收。未知LOAD/其他模式继续拒绝，后续优先主原AP联调，不扩全硬件。
