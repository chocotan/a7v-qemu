# 第三方代码与许可

| 组件 | 来源与许可 | 本项目用途 |
| --- | --- | --- |
| QEMU 11.1.2 | <https://download.qemu.org/qemu-11.1.2.tar.xz>；GPL-2.0 及上游各文件许可 | ARM64/virt、GICv3、16550 串口、TCG、QMP。完整源码只读归档单独提供；本项目补丁在 `source/qemu-a7m5.patch` |
| Device Tree Compiler / libfdt | 从相邻 `a7c2-qemu/source/dtc/` 的已有源码副本复用；GPL-2.0 / BSD-2-Clause，见 `source/dtc/GPL`、`BSD-2-Clause` 与文件头 | 编译本轮 DTB。逐文件身份见 `source/manifest.json` |
| fwtool.py（git 子模块） | <https://github.com/DavidBuchanan314/fwtool.py.git>，固定 commit `a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5`（branch `a7iv`）；MIT，见子模块内 `LICENSE.txt`；不含本地改动 | 解密官方 ILCE-7M5 Ver.2.00 的 `CXD90201_k0` FDAT，并只读解析 FAT12/FAT16 分区；需要 pycryptodomex |
| Sony ILCE-7M5 Ver.2.00 公开源码 | [Sony 官方发布页](https://oss.sony.net/Products/Linux/DI/ILCE-7M5_Ver200.html)，各包沿用自身许可证 | 用户要求的全部 60 包下载到本地 `sources/sony-ilce7m5-ver200/`；索引见 `validation/source-downloads.json` |

Sony 专有固件、分区镜像、原应用及设备设置不因本项目而获得重新分发许可，不包含在公开代码包中。本项目没有把软件模型的验证结果描述为 Sony ASIC 物理等价性。
