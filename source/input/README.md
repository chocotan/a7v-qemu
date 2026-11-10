# M5 正常按键 sender 与可选接收观察器

仅支持本机隔离 M5 QEMU 的 MENU/ENTER/UP/DOWN/LEFT/RIGHT。`source/input/` 是本项交付源码；`runtime/research/input/status-final/` 的 packet helper 保留为历史证据，不再双向维护。

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/input/run.py
PYTHONDONTWRITEBYTECODE=1 python3 source/input/build.py
```

产物及实际命令、来源 SHA、ELF/GLIBC 检查分别在 `runtime/research/input-build/` 的 `host-tests.json`、`build.json` 和 `*.elf.txt`。构建不启动 VM、不修改原镜像或其他工具。

## guest 用法

由主运行器将构建产物加入独立实验 guest；在原 AP ready 后，通过主运行器既有 CLI 执行：

```sh
a7m5-key MENU          # 默认 tap：ON → 50ms nanosleep → OFF
a7m5-key tap ENTER
a7m5-key on MENU       # 显式单边；主机必须另行关联并发送 OFF
a7m5-key off MENU
```

键名为上述六个大写名字，action 为 `tap/on/off`。不接受裸数字、下游 `0201...` 事件或其他键。SIGINT/SIGTERM 中断 tap 等待时仍尝试 OFF，并返回非零；SIGKILL/进程崩溃无法保证发送释放。正常 tap 的等待请求固定 50ms，guest 调度可能延长。

正常 M5 原码：MENU=`1ab`、ENTER=`1ac`、UP=`3`、DOWN=`30`、LEFT=`15`、RIGHT=`1af`。按下 status=1、释放 status=0，repeat 与其余字段按显式功能按钮合同置零；不声称是物理扫描值。32B 布局及原状态分支来源见 `runtime/research/input/status-final/REPORT.md`。

## native 初始化与所有权

helper 使用 `dlopen("/usr/lib/libosal_uipc.so", RTLD_NOW|RTLD_LOCAL)`。M5 原 DSO `.init_array@1bd90` 的 ABS64 relocation 指向 `u_osal_init@2898`，真实调用 `u_uipc_init@3758 → do_init@3440`。它注册 atfork 回调，原样打开 `/dev/uipc`、执行原 ioctl/mmap；其 NEEDED 自动加载原 `libpthread.so.0` 等。**这不是 pthread_once，不再显式调用 do_init，不伪造初始化成功。** 原 ctor 忽略内层错误，所以 `M5_KEY_NATIVE_LOADED` 仅证明加载返回；allocation/send 的真实 rc 另行记录。

每边执行原 API：

```text
osal_valloc_msg_wait(0x005503e0, &msg, 32, 1)
copy exact 32-byte packet
osal_set_msg_src(msg, 0x005503e0)
osal_snd_msg(0x005503e0, msg)
```

send=0 后消息已转移，helper 不读取/不 free；send≠0 时仅 free 由本次成功 allocation 获得、仍属于 caller 的消息。allocation 失败却留下非空指针时记录 owner=unknown，不擅自 free；free 失败保留 caller-owned 状态。成功仅表示原 native API 接受提交，不表示 AP 已消费。

退出码：0=提交成功；2=参数/接口无效；3=加载/符号/信号设置失败；4=allocation失败；5=send失败且cleanup成功；6=send失败且cleanup失败；7=等待/中断错误（tap仍尝试OFF）；8=allocator返回0却没有消息；**9=tap的ON已提交但OFF失败，release_uncertain=1**。原 rc 不丢失，日志分别输出 allocation_rc/send_rc/cleanup_rc。ownership 数值为 0=无消息、1=caller-owned、2=已转移、3=unknown。

单独 `on` 的 `release_required=1`，单独 `off` 失败的 `release_uncertain=1`；不记录未经消费证明的“已释放”。

## 可选被动 DSO

`libm5-key-observe.so` 仅导出 `osal_rcv_msg_tmo`，按主运行器既有 preload 机制加入原 AP 进程即可；不要替换既有 preload 或全局 loader 配置。本工具不自动安装 observer。

M5 正确 ABI 是 **`int(uint32_t queue, void **message, int32_t timeout)`**。原 `0x69e0/69ec` 使用 W2，`u_osal_rcv_msg_tmo@3dd8` 在 `0x3e10` 将 W2 写入32位 ioctl字段；不能用 long timeout。原 size/source getter 从 `msg-8/msg-12` 读取 u32。

observer 先恢复入口 errno 再调用 `RTLD_NEXT` 原函数；返回后保存原 errno，仅对实际 queue=`005503e0`、rc=0、非空消息且原 size=32 记录真实 source、全部字节和字段，最多64条/进程。记录在原调用者 free 之前完成，随后原样返回 rc/errno；无 sender/free interpose、不补消息、不修改 body。缺少真实符号时 fail-stop 126，不伪造 receiver；因此只在上述原库身份和正常链接范围下启用。host 使用真实 DSO 链验证了 RTLD_NEXT、超时极值、返回值、body、errno 及上限。

## 来源与验证界限

原 `appFw.so` SHA：`23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`；原 `libosal_uipc.so` SHA：`a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d`。完整原 SHA、布局历史来源、原 UIPC bytes、constructor relocation 和 ABI 在构建 receipt / `native-abi.json` / `windows.json`。源骨架只读参考 `source/bootstrap/thread-inspect.c`，未修改它。

clang AArch64/lld/nostdlib 显式链接原 `libc-2.31.so/libdl-2.31.so/ld-2.31.so`，未链接宿主新 glibc；不使用 strtoul/C23 重定向。构建逐产物拒绝高于 GLIBC_2.31 或 GLIBC_PRIVATE 的符号需求，并核 observer 只导出 receive。

host mock 验证12个完整包、失败 rc/所有权、ON后OFF失败与EINTR后的释放尝试；不等于原 allocator/内核/原 AP 执行。原 UTM/UIPC/utimer Live 是主线既有前置，本工具未自行验机。guest sender、原接收观测、MENU打开/返回均尚未执行，`input_verified=false`。
