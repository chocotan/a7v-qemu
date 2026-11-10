# A7M5 QEMU 移植与问题记录

当前已实际完成 **原厂拍摄主页 → MENU → DOWN / UP 焦点移动 → MENU 返回**，完整返回像素与进入前一致，原LCD保存内存已独立解码核同，owner正常QMP退出。源码、原图、两worker复核和复现见 [HOME-MENU-COMPLETED.md](HOME-MENU-COMPLETED.md) / [original-home-menu-validation.json](original-home-menu-validation.json)。物理ASIC、CMOS/成片、录像、虚拟SD写入和完整硬件启动仍未验，不称完整相机模拟。下方v8原内核/root shell、资产导入及60个源码包记录是保留的历史基线。

授权与写入范围见 [scope.md](scope.md)，主要失败和修复见 [timeline.md](timeline.md)。本报告采用普通固件逆向/移植结构；不涉及漏洞利用或实机写入。

2026-11-10后继原LCD文字／图标及主页／MENU恢复历程见 [BLACK-NATIVE-UI-CONTENT.md](BLACK-NATIVE-UI-CONTENT.md)；[EMPTY-MEDIA-SLOTS.md](EMPTY-MEDIA-SLOTS.md) 记录原空槽RM消费。用户要求的本轮磁盘清理已净回收37.632GiB，完整失败内容无损归档、恢复命令与保护／拒绝清单见 [DISK-CLEANUP-2026-11-10.md](DISK-CLEANUP-2026-11-10.md)。不可变旧启动包的差分迁移、受保护恢复基准及唯一恢复入口见 [IMMUTABLE-CPIO-KEEPERS.md](IMMUTABLE-CPIO-KEEPERS.md)；迁移终态前不计计划回收量。下方v8各项仍为历史基线，不回填。

2026-11-09 原AP主线的当前入口为 [HANDOFF-2026-11-09.md](HANDOFF-2026-11-09.md)。已新增原CP cold-normal/20a3实际消费、原Crypt的TEE初始化持锁处理、finder HDR及DMM负业务回复；细节分别见 [CP-COLD-NORMAL.md](CP-COLD-NORMAL.md)、[TEE-INITIALIZATION.md](TEE-INITIALIZATION.md)、[FINDER-HDR-DMM062A.md](FINDER-HDR-DMM062A.md)。这些控制切片不代表原LCD/主页/MENU已恢复。2026-11-10原MP更新与真实MENU接收修复后，当前原UI缓存/转换器及绘制调度证据见 [UI-RENDER-SCHEDULING.md](UI-RENDER-SCHEDULING.md)；类名 `rep_boot` 不能独立证明启动阶段，未以其名猜页面。后继原事件已定位到原启动控制器的无动作MENU处理、原35b延期请求与媒体流程准入；旧原input singleton只有六键而缺两个实际媒体软件事件。416B八行修复、原RAM及两worker证据见 [NATIVE-MEDIA-INPUT-ROUTING.md](NATIVE-MEDIA-INPUT-ROUTING.md)，原LCD验收单独记账。下方v8内容与旧status是该历史基线的原验收，不回填。

## 输入与来源

| 证据 | 内容与身份 | 复现 |
| --- | --- | --- |
| E-archive | 用户提供 `dev.tar`：816,962,048 B；SHA256 `9c9a946b5197344febab3f729cf4576e01f4b2a8aeaedaa31ea6a8a2acd857f9` | `sha256sum dev.tar` |
| E-main | 原主内核 11,003,912 B；SHA256 `b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3`；Linux 5.15.179-scel-rt84 | `runtime/prepared/manifest.json`、各轮 `launch.json` |
| E-p1 | 原 P1 内核 SHA256 `fb2c39d5a290c64dcabd3d050e529d688a8f9d5102df010342ebf38961ac974c`，与主系统内核不同 | `runtime/prepared/originals/p1/boot/vmlinux.bin` |
| E-platform | `/root/chassis=CXD90201`；根树版本 `35020_04.2026041302` | `runtime/prepared/root/root/chassis`、`version.txt` |
| E-source | Sony 页面全部 60 包 / 268,767,134 B；主独立枚举 URL 与重算全部摘要通过 | [逐包清单](../../validation/source-downloads.json)；`python3 scripts/download-sources.py` |
| E-kernel-source | 官方内核源码包 151,536,976 B，SHA256 `a0bfc71e8ec4c2296fe736884ed6b0e8ca12ad0fa544089b5454c7f966584f80`；含 `.config` 与 CXD90201 平台 | 本地 `sources/sony-ilce7m5-ver200/linux-kernel.tar.gz` |
| E-ext2 | nflasha7、nflasha15、独立 initrd.img 的 `e2fsck -f -n` 均 rc0；仅证明原 ext2 结构检查 | `runtime/ext2-checks.json`、对应日志 |

原归档没有单独的 `/setting`、`/tmp` 初始化树及 Backup 初始状态。未用 A7C2 或其他相机的私有设置替代这些数据。`dev.tar` 的来源身份仍为用户提供，未把源码页 Ver.2.00 当作该归档商品版本的独立认证。

### ELF 依赖证据 E-imports

用 `readelf -h -l -d` 检查原 busybox、bootin.elf 和 im.elf，均为 AArch64 ELF64 动态程序。busybox 使用原 `/lib/ld-linux-aarch64.so.1`、glibc 2.31 和 libcrypt；bootin 依赖 libbackup / libosal_uipc / pthread / libc；im 另依赖 libIMDB、libosal_utm、libutil_date、libSTMcmdexecute、libcrypto.so.3、C++ 运行库等。没有把宿主机程序放进 guest 冒充原应用，也没有由依赖表推定原 AP 已完成初始化。

## 关键发现与实现

| 发现 | 证据与位置 | 状态／置信度 |
| --- | --- | --- |
| F-platform：A7C2 板级地址和串口不可直接套用 | E-platform、原 `linux.dtb`、原 main Image；CXD90201 / GICv3 / A53 / DDR 0x200000000 | 已核，high |
| F-dtb：原入口改写 x0 为 Image 基址减 64 KiB | 原 main `Image+0x83e8c0` 的 ADR/LDR/ADD/SUB，原 loadaddr.txt 最后一项 0x2001f0000 | 已核原字节并用于装载，high |
| F-entry：开启 MMU 前实际写 0xf4100020 / 0xf4100000 | 原 main `Image+0x5e8b28`；v3 PC=0x200，X5=0xf4100000；v6 原读回 +20=16000000 / +0=1 | 原消费已核；只实现寄存器存储，high |
| F-iomap：新内核要求 physaddr 字段 | 官方 arm64/mm/mmu.c 的 map_io()、原 DTB 四组映射、v6 原启动打印映射 | 已核，high |
| F-console：原 main 没有 PL011 路线 | 原字符串、官方 `.config` 的 SERIAL_8250_DW=y、SERIAL_OF_PLATFORM=n；原串口 compatible=snps,dw-apb-uart | 已核，high |
| F-reset：Sony DW probe 强制申请两个 reset | 官方 8250_dw.c 的 devm_reset_control_get("preset"/"s_rst")；原 reset-lin.c 的 id4/5；v8 原 LIN / UART probe 均 0 | 原消费已核，high |
| F-lifecycle：宿主退出判据存在 4 项缺陷 | 独立审查 mock 复现、主核相关代码；Popen 后写记录失败、异常 rc 被接受、记录失败漏清理、旧 READY 胜过终态 | 已修，故障回归通过，high |

`tools/a7m5_assets.py` 固定归档摘要，拒绝逃逸路径、符号/硬链接与重复成员；使用只读 debugfs/FAT 解析器，生成独立 RAM 根树。`tools/a7m5_vm.py` 生成单 CPU DTB 和 ARM64 入口，保留原内核字节，校验 QEMU / DTC / patch / boot 资产身份后启动。未实现的 Sony GPIO、DMA、USB、看门狗和电源等 12 个原 initcall 以显式参数停用，名称逐项与本次 main Image 符号核对；这些驱动没有被计为运行通过。

最初 CPIO 缺少字符设备节点；后来通过 fakeroot 把 `/dev/console` 5:1、`/dev/null` 1:3、`/dev/ttyS0` 4:64 写入真实 newc 元数据，主用 `cpio -itv` 与独立字段解析回归核对。旧根树完整保留为 `runtime/prepared-v1-no-initial-console/`，新根树配方为 2。

### 板级模型边界

QEMU 使用独立上游 11.1.2 源码和 `virt,a7m5=on` 属性，将 RAM 起点改为 0x200000000，使用上游 GICv3、A53 和 16550。原调试串口 0xfc592000 为同一 UART 的寄存器别名。入口 0xf4100000 仅有 0x1000 字节寄存器存储，不实现 Sony 时间计数、IRQ 或完整 timer。UART reset 与缺省 DW 附加能力必须按原驱动合同验证，不能据 host 读回推定固件消费。

第一次添加入口 RAM 时，错误地把 Machine 对象当作 `memory_region_init_ram` 的 Device owner，v4/v5 因 QEMU 类型断言自行 abort（rc=-6）。早期对 UART wrapper 生命周期的怀疑没有证实为该断言根因；最终改 RAM owner 为 NULL，并将 UART 显式交由 machine 持有。此后独立无 kernel / CPU 未运行的板级 smoke 通过：入口受控写读回一致、两串口地址 scratch 相同、正常 QMP quit / rc0。源码重放、编译与 host smoke 分别有记录，不能相加成原固件验证。

## 原执行路径与失败

P-boot（callflow）：固定输入摘要 → 提取 nflasha7 根与 nflasha15 /usr、nflasha3 /system、nflasha8 /cp → 真实 newc 设备节点 → ARM64 入口 → 原 main Image → Sony DTB / iomap → 原 GICv3 / ARM timer → 原 kernel initcall → /init → 串口 shell。

P-source（callflow）：Sony 页面快照 → 枚举全部源码 URL → 60 个独立归档下载 → 魔数与完整归档可读性 → 落盘读回摘要 → 主独立 URL 集合 / 60 包大小与 SHA256 复核。

已保留的原运行：

| 轮次 | 目录（runtime/runs/） | 真实结果 |
| --- | --- | --- |
| v1 | 20261106-222058-760425 | QEMU 缺 loader，前置 rc1，未执行 kernel |
| v2 | 20261106-222328-604949 | 无串口、超时；QMP quit0，未发送 VM 信号 |
| v3 | 20261106-222523-580868 | CPU PC0x200 / EL1h，首次定位入口未映射写；QMP quit0 |
| v4 | 20261106-223003-489375 | QEMU Machine owner 类型断言，自身 rc=-6 |
| v5 | 20261106-223720-900603 | 同一类型断言仍在，原 rc=-6，不回填 |
| v6 | 20261106-223923-372874 | 原 Linux / GICv3 / ARM timer / initcall 已运行，实际执行 /init；console 不可用，init 退出导致 panic；QMP quit0 |
| v7 | 20261106-224249-903815 | 补字符节点与时钟后仍因 DW mandatory reset 不存在而 probe=-2；原 init 退出并进入 Sony exception monitor；QMP quit0 |
| v8 | 20261106-225653-552757 | 原 LIN reset probe0、原 DW ttyS0 IRQ33 / 16550A probe0；原内核 root shell、UID/GID 各四个0、RAM 写入比对删除与命令 rc0，owner3556876 QMP quit0 / 已退出 / 无外发 VM 信号 |

### v8 内容型验收

主会话直接读取原 `console.log`，以行首锚定确认 `Uid` / `Gid` 的四列均为零，确认 `A7M5_RAM_WRITE_READBACK_OK` 是独立原输出行而非串口回显命令。写入命令先 `echo` 创建 RAM 文件，再用 guest 自己的 `cat` 与 shell `test` 比对内容，成功后删除并检查不存在；不是只看写命令返回码。原命令最终 rc0。日志没有 Kernel panic 或 Sony exception monitor，原 init 已挂载 proc/sysfs/devtmpfs/tmpfs 并实际执行原 shell 与工具。

主独立核对 `shutdown.json` 的 QMP quit=true、returncode=0、exited=true、vm_signals_sent=[]，再以宿主 PID 存活检查确认原 owner 已退出。输入内核、CPIO、QEMU 及四份原记录摘要见 [kernel-boot.json](../../validation/kernel-boot.json)。当前 QEMU SHA256 `07331d69db97469b7c2f1f9dd3ea548ba3730fd64a55bc4f65ce2c3013692190`，CPIO 配方2 SHA256 `fa4257259b3c0a8167ce1b941a15c17fb198352aaa52cfc9d2dbd18839cbfe57`。

此后未重复运行已通过的同一内核切片。完成的是单 CPU、RAM 根树与串口命令基线；持久内部盘、原 init2/bootin/im/appFw 完整启动链和相机 UI 另行验收。

## 验证与复现

```bash
./start.sh prepare
./build-qemu.sh
python3 -m unittest discover -s tests -v
python3 scripts/download-sources.py --self-test
python3 source/check-build.py
./start.sh boot --timeout 60
```

14 项 host 回归覆盖归档拒绝、资产/构建改动拒绝、ARM64 PC-relative 入口、DTB/内存隔离、真实 CPIO 字符节点和上述生命周期失败；下载器自检另记。主还只读执行三个 ext2 e2fsck，全部 rc0。构建中真实板级 smoke 为独立检查。运行中出现过的失败、测试 fixture 修复和无法使用的 GLM 审查渠道均未作为“通过”计算；独立代码审查最终由 GPT 子代理完成，并由主复核和测试。

当前能力矩阵以 [status.json](../../validation/status.json) 为准。原内核 root 基线和原串口消费已通过，尚未恢复原 AP 服务、私有设置初态、原 LCD / MENU、相机按键输入、虚拟 SD、CMOS、镜头、AF 或成片；对应状态保持 false。完整启动与拍摄工作应在本目录后续增量推进，不能套用 A7C2 已验结果。
