# 第三方子模块

`vendor/fwtool` 是 DavidBuchanan314/fwtool.py 的 git 子模块，不复制源码：

```text
https://github.com/DavidBuchanan314/fwtool.py.git
commit a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5  (branch a7iv)
```

该提交提供 `CXD90201_k0` FDAT 解密（ILCE-7M5 Ver.2.00），以及本项目读取 `nflasha1/nflasha3` FAT 所需的 `fwtool.archive.fat.readFat`。上游按 MIT 发布，许可证随子模块保存。

克隆与更新：

```bash
git clone --recursive https://github.com/SONY-FW/a7m5-qemu.git
# 已有检出：
git submodule update --init --recursive
```

`tools/a7m5_assets.py` 直接把 `vendor/fwtool` 加入 `sys.path`。子模块保持上游原样，本项目不再维护 FAT 写入的本地排序补丁；当前代码只消费 `readFat`。运行 `prepare` 另需 `pycryptodomex`（或 `pycryptodome`）供上游 AES 使用。
