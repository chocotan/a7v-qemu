# 本次范围

- 用户授权：在当前目录参考 `a7c2-qemu` 构造 `a7m5-qemu`；补充下载 `https://oss.sony.net/Products/Linux/DI/ILCE-7M5_Ver200.html` 列出的全部源码。
- 输入：用户提供的 `dev.tar`，固定 SHA-256 `9c9a946b5197344febab3f729cf4576e01f4b2a8aeaedaa31ea6a8a2acd857f9`；只读使用本地 QEMU 官方源码归档与相邻项目参考代码。
- 写入范围：本项目内源码、文档、下载源码包、派生根树、QEMU 构建和私有运行证据。
- 网络：仅公开 Sony 源码页面与页面指向的 Sony/Azure 公开源码下载主机；不探测真实相机。
- 不在范围：真机、USB/真实 SD/物理磁盘直通、实机固件写入、修改原 `dev.tar` 或其他机型运行实例。
- 验收：源码、构建、host 检查、原内核、原 AP、原 LCD、输入与成片分别记账；实际未通过的阶段保持 false。
