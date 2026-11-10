# M5 本机 UI bootstrap

这些适配只用于本项目隔离 QEMU 的 UI 实验。原 kernel、`bootin/im`、GRM/DMM/ulogio 与 UI 业务继续运行；Backup bank、物理 ASIC、拍照录像均未由此实现。

```bash
python3 -B source/bootstrap/build.py
```

构建要求已经 `./start.sh prepare`，并安装 AArch64 headers、clang/lld。输出与输入摘要在 `runtime/research/bootstrap/`。DSO 只链接本次镜像内 glibc 2.31。

- `mwf-memory.c` 为原 MonDrv 提供两项明确保留 RAM 属性；其它用户态 Backup 调用转发原库。loader 观察只修改完整 SHA/原指令守卫后的原 im 私有 GOT，不全局 interpose `dlsym`。显式 `A7M5_UI_TRACE_BACKUP=1` 可记录实际转发的公共 `Backup_nread/read/get_datasize` 参数、返回码、errno和调用者，每线程最多256条；不解引用数据缓冲、不改值、不增发请求，`READ bytes=-1` 表示接口未显式给长度。默认关闭，不把请求日志当作配置已提供或业务已消费。
- `ui-install.c` 在原 im 查找 `grm_init` 后、进入该原函数之前安装 GPE。它以原函数地址核身份，显式加载原 `libgpe`，要求绑定 worker GOT，再安装新版 `source/display`。原句柄保持至进程结束；返回6时保留状态。
- `ipc-observe.c` 是独立被动诊断。它不回消息、不改变 native sender 参数/返回码/errno或所有权。正式 display 接线时不用这个 DSO，避免改变已守卫的发送者 GOT。
- `thread-inspect.c` 是只读 guest 寄存器/栈工具。不能对内核不可中断等待线程假设 `PTRACE_ATTACH` 能及时完成；原 ap-v8 超时保留，后续不把它作连续 UI 验收工具。
- `ui-mode-resource/` 是匹配原内核的显式 UI-only mode 属性模块。它只提供一字节模式资源和 datasize 查询，未知项拒绝，不建立参数库。已知 kernel Backup read 按**实际字节数**返回；不能混用用户态 status ABI。

- `boot-observe.c` 只导出分配和同步发送两个原API，保持参数、errno、数据和所有权。显式 `A7M5_UI_TRACE_BOOT=1` 时，每线程最多三笔40B boot查询；`A7M5_UI_TRACE_BOOT_MODEL=1` 再开启精确原AppFw caller的一次有界model32读回。原before不同、完整32B两次等于实际reply投影才计matched；preexisting/超时/拒绝保持false。
- `boot_model_profile.py` 对固定原AppFw SHA、ELF/PT_LOAD、调用窗口生成pins，并从权威boot服务核心提取同一投影，不维护另一份转换。guest核inode/offset/RX pins/匿名RW范围；worker保留原DSO，最多1秒/1000次，只读原model，不调用业务函数或修改gate。
- `cold-ui-boot.json` 是完整九字段的本机功能输入及逐项来源/约定，部署时必须绑定实际run代次。它不是Sony原始启动/Backup记录；attr0保留原分类检查，eecap非0不表示成像ready。源文件的验收标志不随某次运行自动改写，实际结果另见 `validation/`。

最小内存服务源码分别在 [Kikilog](../services/kikilog/README.md)、[逻辑电池](../services/upm/README.md)、[只读启动记录](../services/boot-factor/README.md)。它们各自的 `build.py` 复用匹配原内核的prepared小树并审核普通exports；原proprietary OSAL会传递taint，因此不能引用GPL-only接口。构建、原模块加载、原请求消费、model/LCD验收分别记录。内存启动记录错误没有已证wire error槽，native void callback的transport无法拒绝风险已在服务文档列明。

`build.py` 还生成派生 `libIMDB-ui.so`，仅关闭 qemu target 中无后端的指示灯/触摸初始化，两处 mask 字节有固定原 SHA、原值与全差异范围自检。原库保留，guest 内覆盖前后必须分别用原 OpenSSL 读回摘要；它不是原厂行为基线。

当前功能内存 profile 在原保留区之外显式增加 `23f500000..245000000` uncached 独占范围，使同机型 P1 DMM 配置返回的 `242cf8000` 等实际资源有归属；新增范围属于仿真配置，不称为 Sony 原 boot 内存合同。GPE 在实际 kernel cmdline 没有该保留 token 时拒绝安装。虚拟 LCD 另用 `2f0000000..2f0800000`，与全部 DMM 范围和启动资产不重叠；边界由 `tools/a7m5_vm.py` 统一生成并测试。

原运行失败、实际加载与显示验收分开。当前进度与原字节证据见 [UI-BOOTSTRAP.md](../../report/2026-11-06-a7m5-bringup/UI-BOOTSTRAP.md)。只有原 AP 输入、真实 raster/proxy、同提交 LCD 消费、独立像素读回和正常退出齐备，才可标记主页/MENU完成。
