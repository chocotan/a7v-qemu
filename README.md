# A7M5 QEMU（ILCE-7M5）

参考相邻 `a7c2-qemu` 建立的 **A7M5 独立移植工程**。运行 A7M5 自己的 ARM64 内核与用户空间；QEMU、DTB、根文件系统和输出均在本项目内构建。

**系统镜像取自 Sony 官方 ILCE-7M5 Ver.2.00 更新包 `BODYDATA.DAT`：`prepare` 用项目内固定的 `CXD90201_k0` 解密器解出 FDAT，再只提取其中六个分区。** 另需固定版本 QEMU 源码、下述构建依赖及原模块构建所需的 Sony 公开内核源码。固件包不包含在本仓库中。

**原厂拍摄主页 → MENU → DOWN / UP 焦点移动 → MENU 返回已在隔离 QEMU 实际完成。** 原 AP 生成拍摄 HUD、菜单文字、分类栏和焦点；软件 GPE 消费原绘制请求，原 MP 提交真实 framebuffer 到虚拟 LCD。保存的 LCD 内存独立解码与原 PNG 核同，返回主页的全部像素与进入前一致，两次验收 owner 均正常 QMP 退出。原图、两线程复核及准确边界见 [主页／MENU 完成记录](report/2026-11-06-a7m5-bringup/HOME-MENU-COMPLETED.md) 和 [机器收据](report/2026-11-06-a7m5-bringup/original-home-menu-validation.json)。

原 Linux `5.15.179-scel-rt84`、root shell、`bootin/im/AppFw` 和原输入链已实际执行。显示后端为明确的虚拟功能模型；物理 ASIC、CMOS 取景、拍照、录像、虚拟 SD 写入、持久内部盘和完整硬件冷启动均未通过。快采样可能取得跨页过渡帧，单个新 frame/返回码不能证明页面身份；本次菜单与焦点由稳定原图复核，返回判据要求完整像素一致。旧失败和原采样标志保留。能力矩阵见 [status.json](validation/status.json)。

## 当前界面截图

以下是原 AP 通过软件 GPE 和虚拟 LCD 输出的画面。主页、菜单、上下焦点和返回已完成本轮目标；真实 LCD／硬件链路留待后续，本轮推送后暂停。

| 拍摄主页 | 原厂 MENU |
| --- | --- |
| ![原 AP 拍摄主页](report/2026-11-06-a7m5-bringup/original-home-menu-home-bodidata.png) | ![原 AP MENU](report/2026-11-06-a7m5-bringup/original-home-menu-menu-bodidata.png) |
| **DOWN：Format** | **UP：Shutter Speed** |
| ![DOWN 焦点移动至 Format](report/2026-11-06-a7m5-bringup/original-home-menu-down-bodidata.png) | ![UP 焦点返回 Shutter Speed](report/2026-11-06-a7m5-bringup/original-home-menu-up-bodidata.png) |

按 MENU 返回后，虚拟 LCD 中的主页像素与进入菜单前完全一致。原图和验证详情见 [完成记录](report/2026-11-06-a7m5-bringup/HOME-MENU-COMPLETED.md)。

## Sony 全部源码

用户指定的 [ILCE-7M5 Ver.2.00 页面](https://oss.sony.net/Products/Linux/DI/ILCE-7M5_Ver200.html) 列出的 **60 个源码包全部已下载**，共 **268,767,134 字节**，保存在本目录：

```text
sources/sony-ilce7m5-ver200/
```

60 个页面 URL 与实际包清单一致，全部包已经过魔数、归档可读性和落盘 SHA-256 检查。主会话独立重算了全部文件的大小和 SHA-256。页面 HTML 快照、原始 URL、HTTP 信息及 `SHA256SUMS` 一并保留；逐包清单见 [source-downloads.json](validation/source-downloads.json)。

```bash
python3 scripts/download-sources.py
(cd sources/sony-ilce7m5-ver200 && sha256sum -c SHA256SUMS)
```

这些公开源码不包含 Sony 专有相机应用的全部源码，也不能据此认定它们与官方更新包每个二进制逐字节对应。

## 准备和启动

要求 Linux x86_64、Python 3.12+、`debugfs`、GNU `cpio`、`fakeroot`；构建还需 C/C++ 编译器、make、ninja、patch、pkg-config、bubblewrap、flock、flex、bison 及 glib、pixman、zlib 开发包。建议至少 8 GiB 可用内存。生成大文件前须满足64 GiB磁盘余量加本轮峰值；本次原AP验收另计4 GiB主RAM、16 MiB GPE RAM、512 MiB输出及12 GiB并发余量，预算不能算出则拒绝启动。

将 Sony 官方 ILCE-7M5 Ver.2.00 更新包放到本目录并命名为 `BODYDATA.DAT`（或以便捷路径用 `--firmware` 指定）。当前固定只接受这一原包：

```text
098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6  BODYDATA.DAT
```

在本目录执行：

```bash
./start.sh prepare
./build-qemu.sh
./start.sh status
./start.sh boot --timeout 60
```

构建默认使用项目上层已有的 `../../sources/qemu-11.1.2.tar.xz`，也可显式指定同摘要归档路径：

```bash
./build-qemu.sh /path/to/qemu-11.1.2.tar.xz
```

`prepare` 只读原包：验证 DAT 外层 CRC 与 FDAT 明文头，用 `vendor/fwtool` 子模块（固定上游提交）流式解密，只提取 firmware TAR 里的六个分区，再用 `debugfs` 提取 ext2、只读解析 FAT，生成独立 `runtime/prepared/root.cpio`。它不挂载主机设备、不修改原包；成功时删除解出的 firmware TAR，只保留分区与根树，失败时保留 staging 供诊断但同样删除该解密中间件。已准备的镜像不会被重复覆盖，启动前重新校验 boot 资产和 QEMU/DTC 构建摘要。

`boot` 启动原内核并进入 root shell，执行指定诊断命令后通过 QMP 正常退出；失败则保留原串口日志、CPU 寄存器和退出记录，并返回非零。可以指定 ASCII shell 命令：

```bash
./start.sh boot --command 'uname -a; cat /proc/meminfo'
```

不带参数的 `./start.sh` 等同 `boot`，仍是内核诊断入口。原 AP 主页／MENU 验收使用独立、摘要绑定的 launch 和显式 `ui-media-empty-slots-v1`、`software-dual-gpe-panel640-v3`、`software-mp-scanout640-v1`；本轮命令和正常首次使用 ENTER 的步骤见 [复现说明](report/2026-11-06-a7m5-bringup/HOME-MENU-COMPLETED.md)。普通 `boot` 不自动启用这些研究 profile。

本轮合批核对 28 个精确显示合同，其中 18 个原纯软件 setter 已恢复共享字段及回滚，另外 10 个操作明确返回未实现；相同原回复传输没有被提升为硬件业务成功。576 组原 Thumb setter 差分、84 组原结果 builder、软件像素向量及 O2/ASan/交叉构建已过。最终增量验收为 2 个 worker、59 个 host tests 和 21 个 subtests，三项 launch 原件守卫通过，既有更大历史检查单独保留、不累加。原 UI 黑帧根因及失败历程见 [BLACK-NATIVE-UI-CONTENT.md](report/2026-11-06-a7m5-bringup/BLACK-NATIVE-UI-CONTENT.md)。

## 与 A7C2 的关键区别

| 项目 | 本次 A7M5 资产 |
| --- | --- |
| SoC 标识 | 根文件系统 `/root/chassis`：`CXD90201` |
| 原内核 | Linux `5.15.179-scel-rt84`，ARM64、PREEMPT_RT |
| 根树版本标识 | `35020_04.2026041302`；未据此推断完整商品版本 |
| DDR | `0x200000000` 起，当前模型 4 GiB |
| 内核装载地址 | `0x200200000` |
| DTB | `0x2001F0000`；原入口会改写 x0 为 Image 基址减 64 KiB |
| 中断 | GICv3，单 Cortex-A53 |
| 串口 | 8250/DW APB 系列；A7C2 的 PL011 不能直接使用 |
| 运行时初态 | 官方更新包六个分区；当前 RAM 根树的 Backup bank 未建立，UI 使用显式本机资源 profile 推进 |

A7C2 的 appFw 地址、预加载 observer、设置模板、设备寄存器和 CP 模型没有直接套入 A7M5。原 P1 和主系统内核摘要不同，当前选择主系统内核，保留 P1 作独立对照。

## 检查与运行输出

```bash
python3 -m unittest discover -s tests -v
python3 scripts/download-sources.py --self-test
python3 source/check-build.py
```

每次启动使用独立目录：

```text
runtime/runs/<时间>/
  launch.json       # 实际 argv、进程 PID、输入摘要
  board.dts/.dtb    # 本轮设备树
  entry.bin         # 设置 ARM64 x0/x1/x2/x3 的入口
  console.log       # 原始串口 / QEMU 错误
  result.json       # guest 与命令结果
  failure-cpu.json  # 失败时可取得的 QMP 状态、CPU 寄存器
  shutdown.json     # QMP quit 与真实进程返回码
```

仅本机隔离 QEMU；不连接相机，不直通真实 SD 或物理磁盘，不执行实机刷写。原固件、提取树和运行产物保留在忽略目录中，公开源码包不含这些文件。

[来源](SOURCES.md) · [QEMU 构建细节](source/README.md) · [第三方许可](THIRD-PARTY.md)
