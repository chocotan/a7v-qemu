# M5 显式 UI-only no-SSBI 资源 v2

v1 的源码、34376 B 模块、receipt、失败原件和摘要已原样保存在 `runtime/research/bootstrap-kmod/ui-mode-resource/v1-history/`。当前交付为 v2；原 error-only 否定报告也保持不变。

`a7m5_ui_resources.ko` 只在隔离的本机 UI 功能 profile 中，为原 DMM 的 `0x0051000f` 一字节 mode 提供 **0**，表示本虚拟 profile 不启用额外 SSBI 路径。这是显式功能 policy；不是 Sony 原值、工厂默认值或参数库。没有 Backup bank、写接口、`/dev/backup` 或 ready 能力；`backup_ready=false`。

原 error-only 方案的否定结论仍有效，本目录独立实现用户随后授权的新 profile。

## 合同

- 必须以 `ui_only_no_ssbi=1` 加载；默认 0 及其余整数均拒绝，返回 `-EPERM`。
- DT 根节点的 `model` 必须精确为 `A7M5 isolated QEMU bring-up`；缺失、无效或不匹配返回 `-ENODEV`。
- 业务导出恰好两个：`int Backup_read(unsigned int id, void *output)`（W0/X1 → W0）和 `int Backup_get_datasize(unsigned int id)`（W0 → W0）。
- `id==0x0051000f && output!=NULL`：只写一个字节 0，返回 **1 字节**。
- 已知 ID 的 datasize 返回 1；未知 ID 的 datasize 返回 `-ENODATA`。
- 已知 ID + NULL：`-EINVAL`；其他任意 ID，包括 NULL 或无效 output 指针：`-ENODATA`，完全不写。
- 参数权限为 `0400`，加载后不能经 sysfs 切换 profile。

隔离 guest 后续验证时的加载参数为 `insmod a7m5_ui_resources.ko ui_only_no_ssbi=1`。本轮未执行；主会话负责只加载已审核 core+DMM，隔离其他不检查未知 ID 错误的 importer，并执行真实 DMM 配置/allocator/消息验证。这个模块不能与原 `backup.ko` 的同名导出同时提供，也不适合通用固件环境。

## 构建与检查

本轮从已保全、verified 的 v1 复用原 prepared 树，实际执行如下。`--incremental` 会核对 v1 receipt、内核生成文件和 probe 摘要后才进入构建；当前已经完成 v2 时会拒绝重复用 v1 迁移入口覆盖代次。

```bash
python3 -B source/bootstrap/ui-mode-resource/check_ulogio.py
python3 -B source/bootstrap/ui-mode-resource/build.py --incremental
python3 -B source/bootstrap/ui-mode-resource/verify.py
```

v2 没有重复解包、olddefconfig、modules_prepare、ABI probe 编译或 symvers 重建；只编译已改 C/header 对应模块与 host 检查。无参数 `build.py` 保留完整首次准备配方，不能用它重复本轮已验证准备阶段来冒充推进。

使用本项目固定 SHA 的官方完整 tar、实际 config、原 main Image 与 kallsyms；输出全部位于 `runtime/research/bootstrap-kmod/ui-mode-resource/`。所需已有工具为 make、aarch64-linux-gnu-gcc/binutils、host cc、flex、bison、tar，以及 Python pyelftools/capstone。没有全内核构建或 VM。

构建脚本保留 tar 自带且与实际 config 逐字节相同的 `.config` 到 `archive.config`，实际配置另存 `original.config`，在 `kernel-build/` 运行原 Kbuild 的 `olddefconfig` 和 `modules_prepare`。生成配置只允许已审核的工具版本/能力差异；原有 active 选项保持，新增 instrumentation、RANDSTRUCT、签名或版本校验变更均不放行。实际构建器为 GCC 16.1.0，原 Sony 为 GCC 9.4.0，差异在 receipt 中明确记录。

`modules_prepare` 不生成原内核 `Module.symvers`。脚本从固定原 main Image 的 PREL32 导出记录重建 7404 条真实 export 输入，并逐条与固定 kallsyms 对照；`CONFIG_MODVERSIONS` 未设且原 CRC 表为空，CRC 栏使用正常的 unused zero。没有虚构模块元数据或使用 `KBUILD_MODPOST_WARN`。

`a7m5_abi_probe.c` 仅编译常量证据，不链接到 `.ko`。`verify.py` 核验真实导出、恰好两个业务导出、运行时 relocation、原模块描述符尺寸/对齐/init/exit 锚点、原生 C 布局常量和只写一字节的生成指令。成功将 `build-receipt.json.status` 设为 `verified`；失败标为 `rejected_abi_verification` 并保留错误。

## 交付

- 模块：`runtime/research/bootstrap-kmod/ui-mode-resource/module/a7m5_ui_resources.ko`
- 构建 receipt：`build-receipt.json`；检查证据：`validation.json`
- 每条实际命令及返回码：`logs/*.json`；对应 stdout/stderr 同目录保存
- 报告与摘要清单：[v2 运行报告](../../../runtime/research/bootstrap-kmod/ui-mode-resource/2026-11-07_UI-mode-resource-v2-report.md)、[SHA256SUMS.json](../../../runtime/research/bootstrap-kmod/ui-mode-resource/SHA256SUMS.json)

原 kernel Backup_read 返回读取字节数，v1 的成功返回 0 已在 v2 纠正。原 `ulogio_read_backup` 对 size 和 read 都检查精确长度；未知 `fa006e` 在 size 检查就拒绝，调用者退出后不执行 DMA。未知 `fa0132` 的 size 不是 4 时直接回退到已初始化 `ulog_cfg`，不会调用 read。该回退要求原 ulogio/config/backing 确已建立；原 initfile 缺省分支也可能返回 0，不能只看 insmod 返回码。主须给原模块显式 `ulogio_initfile`，并验证原表、真实 RAM 和回复。

原 DMM 的 `0x0061000b` 请求是 area `0x61`，实际走原 LBM lookup 分支；`fa0132` 的零 area 回退是另一路。这里不提供 logRAM 地址，不伪造回复。

当前 v2 `verified` 仅表示 host ASan/UBSan 和静态 AArch64/内核 ABI 检查通过；v2 guest 加载和原 DMM 实际消费均未执行。主报告 v1 已真实加载是 v1 的独立 guest 证据，不回填到 v2。
