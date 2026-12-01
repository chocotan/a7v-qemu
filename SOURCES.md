# 输入与源码来源

本工程只在本机隔离 QEMU 中研究 ILCE-7M5（A7M5）系统。固件、解包系统和运行输出放在忽略目录中；本文件只记录**输入**，不代表任何启动、显示或拍摄能力已通过，当前验收状态以 [validation/status.json](validation/status.json) 为准。

## Sony 源码（Ver.2.00，2026-11-06 下载）

官方页面：<https://oss.sony.net/Products/Linux/DI/ILCE-7M5_Ver200.html>（页面标示 `ILCE-7M5 Ver.2.00`，下载目录 `download/DI/20260514/ILCE-7M5_Ver.2.00/`）

页面列出的**全部 60 个源码包**已下载，共 **268,767,134 字节**：39 个 `tar.xz`、20 个 `tar.gz`、1 个 `tar.bz2`，合计 136,600 个归档成员。逐包文件名、完整 URL、字节数和 SHA256 见 [validation/source-downloads.json](validation/source-downloads.json)；页面 HTML 快照存为 `sources/sony-ilce7m5-ver200/index.html`。

页面链接按 URL 去重后全部保留，不做“只要内核”的裁剪：60 个包的基名互不相同（本页未出现同名不同版本），`linux-kernel`、各 `gstreamer*`、各 `libusb*` 均各自独立成包。Linux 内核在 `linux-kernel.tar.gz`（151,536,976 字节，顶层目录 `linux-kernel/`）：

```text
a0bfc71e8ec4c2296fe736884ed6b0e8ca12ad0fa544089b5454c7f966584f80  linux-kernel.tar.gz
```

下载目录：`sources/sony-ilce7m5-ver200/`（工作区本地副本，按仓库忽略规则不入库）。其中 `manifest.json` 保存每包原始 URL、最终 URL、HTTP 头信息、大小、SHA256、校验方式与失败留证，`SHA256SUMS` 是覆盖 60 个源码包与 `index.html` 的独立校验清单。

```bash
python3 scripts/download-sources.py            # 下载/补齐，校验失败重试 3 次并在 failures/ 留证
python3 scripts/download-sources.py --self-test  # 离线检查链接枚举、HTML 错误拒绝、重名/不安全文件名、归档魔数与下载失败留证
(cd sources/sony-ilce7m5-ver200 && sha256sum -c SHA256SUMS)
```

校验范围：HTTP 状态、`Content-Length`（有则比对）、`Content-MD5`（有则比对）、落盘读回 SHA256、归档魔数（gzip/xz/bzip2/zip/RPM），再用 `tar -tf` 完整列目录或 `unzip -t` 检查可读性。本机没有 `rpm`/`rpm2cpio`，`src.rpm` 只能校验 lead 与头部魔数并定位主头，**载荷未打开**；本次页面也未提供 RPM。未安装任何系统依赖；下载脚本不解包、编译或执行源码包。移植调查随后按需读取了官方内核的 `.config` 和少量平台源文件，放在本地 `runtime/research/`。

**分账说明**：以上只证明 Sony 公开发布了这些源码，不等同于相机内实际运行的二进制，也不等同于官方更新包中每个文件的来源。本机系统镜像现在直接取自 Sony 官方 ILCE-7M5 Ver.2.00 更新包（见下一节）；这些公开源码包与更新包二进制的对应关系仍未逐文件比对。QEMU 构建、原内核启动、原 AP 与原 LCD 的当前验收分别见 `validation/status.json`，源码下载完成不提升这些功能状态。

## Sony 官方固件更新包（系统镜像输入）

本机原件：`final/a7m5-re/BODYDATA.DAT`（只读使用，项目内 `BODYDATA.DAT` 是相对符号链接）。

```text
376,540,720 字节
098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6  BODYDATA.DAT
```

| 项 | 值 |
| --- | --- |
| FDAT 头 | `UDTRFIRM`；model `0x50030020`；region `0x1`；version `2.00`；头 CRC 通过 |
| 解密器 | `CXD90201_k0` |
| 解密全流 | 375,069,184 B；SHA-256 `2f4a80c097c6342c9f36114c30ca18c908815e8d0cb321091edc94a5c52f5778` |
| firmware 区 | offset 229,888；374,839,296 B；SHA-256 `f1203f52f28a7cf6e284ff665ffedf27f86f9b31df361c07b77f67672b10bf11` |
| updater 区 | offset 512；229,376 B；SHA-256 `ee5426353d42ed3f3f40f38e92859a1c0ff0ec1b049d6408ee994e934d290dd0`；`hsqs` |

`prepare` 只从 firmware TAR 取六个分区，全部与先前使用的 `dev.tar` 对应成员同摘要：

```text
670a9cb4abc981d066ba87efcf4223f294b4d733b7b0df15258164221124a198  nflasha1   31,989,760 B
2265f091b14f36badb536712cf4d26d981ba6e3da5d6552b8069227d5d96a576  nflasha3   53,564,416 B
bac110d0f567c79cbc9b81457926faebe240a2c3d549e56d0ee945bb1b5d91eb  nflasha5   93,401,152 B
a7093e696423edcb55d2ee546befa5e0d83b14a3f4d760340302cab15ccbc950  nflasha7    6,499,328 B
d7d0e519c497acbc2e7e4e5b51777e92e964fd09980274a2bad915b331f40273  nflasha8   28,619,776 B
30871c6b9338095cc6cf391e9a545086a36e4155db15ec36fc11396069b5f849  nflasha15 559,457,280 B
```

解密实现固定为 DavidBuchanan314/fwtool.py `a7iv` 分支提交 `a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5`，以 git 子模块放在 `vendor/fwtool/`（<https://github.com/DavidBuchanan314/fwtool.py.git>，MIT；本地无改动，见 `vendor/README.md`）。该提交的 `encrypt()` 明确不支持，本项目不声称能生成或签名更新包。检出需 `git submodule update --init --recursive`；运行 `prepare` 需要 `pycryptodomex` 或 `pycryptodome`。

## 模拟器与工具链

| 组件 | 固定版本／来源 |
| --- | --- |
| QEMU | 11.1.2 官方源码，归档 SHA256 `731b5681e4bb18be313231579b8efd0296c5b015fa36dc533874b639ba838016`；补丁与逐文件前后摘要见 [source/manifest.json](source/manifest.json) |
| DTC | 本机只读副本 `final/a7c2-qemu/source/dtc`（Makefile 版本 1.6.1；原 Meson 元数据 1.6.0），文件摘要同样记于 `source/manifest.json` |
| Sony 源码 | 本文件上一节，ILCE-7M5 Ver.2.00 全部 60 包 |

设备模型与源码重建仅用于本机功能模拟；物理 ASIC 兼容性、实机行为与真机写入均不在本工程范围内。
