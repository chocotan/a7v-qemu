# M5 原生首设数据与逻辑时钟服务

当前 **`ui-locale-english-v1`** 只服务主页/MENU，默认关闭。36 destination + current English raw0 + summer-time-name 共38字段，与原 guide3/date 共用同一 kernel authority；moduleVersion4、ioctl ABI1/72B 保持。启用参数、精确38B顺序、AP前 root `cat` 诊断、11资源 guard 和失败语义见 [API.md](API.md)。English raw1不是 current 值；summer raw1 是显式虚拟 logical0，文本/工厂地区含义 unknown。

新增默认关闭的 **`ui-media-simulated-v1`** 复用同一authority，给镜像原simulate/Default路径提供两份有限只读配置。v48仅模拟角色已实际消费1024B但Slot0仍0；当前revision2给两个独立软件端点分别赋Slot0、Slot1角色，让原冷链重建三份ID缓存与各自Default状态，原程序建表/注册/发送通知。配置、来源、同代分块读取和验收边界见 [MEDIA.md](MEDIA.md)。代码待集中构建/原AP验证，不宣称NoCard或真实存储已恢复。

locale源码/host历史保留在 `runtime/research/ui-locale-english-impl/stage2/`；v45已实际消费38字段并写入English raw0，见 `validation/batch-v45-original-ap.json`。v46原0422控制已通过，但媒体查表失败19、主页/MENU尚未通过；原失败和旧receipt不覆盖。

**`ui-setup-functional-v1` + `virtual-clock-v1`，仅本机隔离功能 profile。** 一个 resident kernel module 持有同一 generation 的 `m5_ui_setup`；所有进程通过 `/dev/a7m5-ui-setup` 的同一 ioctl authority 访问三项 Backup 字段，原 direct-sync 时钟回调消费 32B payload。日期与三字节初态都由显式模块参数提供，不是 Sony 默认、原 bank seed 或 RTC 读回。

本交付仅做 host 验证和交叉构建；**未启动 VM、未 insmod、未证明原 AP 主页/MENU**。原 `udate.ko` 必须不加载。模块成功注册后永久 self-pin，无 exit/unregister，只随整个隔离实例终结。无法容纳业务错误的 callback（NULL 或少于4B）会 `panic` 阻止该 guest 继续启动；正常非法请求写 `payload+2` 的 s16 `-1024`，不会零 ACK。

## 构建与验证

本轮只构建该服务并保留旧生产 receipt：

```sh
python3 -B - <<'PY'
import importlib.util
from pathlib import Path
p=Path('source/services/ui-setup/build.py')
s=importlib.util.spec_from_file_location('ui_setup_build',p)
b=importlib.util.module_from_spec(s);s.loader.exec_module(b)
b.build(Path('runtime/research/ui-locale-english-impl/stage2/build').resolve())
PY
PYTHONDONTWRITEBYTECODE=1 python3 -m pytest \
  tests/test_ui_setup.py tests/test_ui_setup_native.py tests/test_ui_setup_locale.py \
  -k 'not native_adapter_o2_and_sanitizers and not device_lifecycle_init_failures_and_copyout_rollback' \
  -q --color=no
```

builder 已执行 C selfcheck 与 device lifecycle 的 O2/ASanUBSan 两配置；上述 pytest 排除这两个重复编译入口，保留其余 core/client/resource/AArch64/receipt 检查。主统一构建命令与旧输出契约保持：

```sh
python3 -B source/bootstrap/build.py
```

单独模块构建：`python3 -B source/services/ui-setup/build.py`。复用现有匹配原内核的 prepared 小树副本，不运行 kernel prepare、不改变共享配置。统一 bootstrap 构建纳入 core、monitor client、模块及生成 asset header，并刷新 source/generated/artifact SHA receipt。原六键配置继续为320B、`807a0060`。

| 产物 | 路径（项目根下） |
| --- | --- |
| native module | `runtime/research/ui-setup-native-impl/module/a7m5_ui_setup.ko` |
| 完整 monitor DSO | `runtime/research/bootstrap/libm5-monitor-memory.so` |
| module/source/host receipt | `runtime/research/ui-setup-native-impl/build-receipt.json` |
| 生成原件 guard | `runtime/research/ui-setup-native-impl/generated/assets_generated.h` |
| ordinary export 审核 | `runtime/research/ui-setup-native-impl/export-audit.json` |
| 原字节、imports/exports、ABI evidence | `runtime/research/ui-setup-native-impl/original-contract.json` |
| bootstrap 合并 receipt | `runtime/research/bootstrap/build.json` 的 `ui_setup` |

## 给后续 probe 的确切参数

本次没有修改或运行 probe。后续主管应将上述 `.ko` 上传到 guest **RAM** 中 `/tmp/a7m5-ui/ui-setup.ko`，完整 monitor 上传到 `/tmp/a7m5-ui/libmonitor.so`，沿用现有 OpenSSL SHA 读回和 receipt 守卫。此处 `/tmp` 是该隔离 RAM guest 的目录，不用于真机。

**加载顺序：** 原 `osal_uipc.ko` 已成功加载；原 `udate.ko` 未加载；在 probe 的 `hardware-isolation` 移走原 `.ko` 文件之前，且在原 `bootin/im` 启动之前加载本模块。init 会核原 `/system/vmlinux.bin`、OSAL/UDATE/Backup 原件、原 AppFw 与 im 的尺寸及 SHA，queue `0090013d` 的 queued/async/broadcast/sync 四项必须全部0。原 API 的注册仍在锁下拒绝已占 sync slot；预先 stat 本身不是额外原生 queue lease。

下面是**显式实验输入**：generation=7，UTC `2026-11-07 12:00:00.000`，zone/DST均0，完成态 `{0,0,1}`。日期只作为可复现 fixture，主管可在新实例选择其它1970..2037合法日期和非零代次；必须同步 monitor 的 generation。没有内置日期默认值。

```sh
# 仅供后续隔离 guest probe 使用；本次没有执行。
test ! -d /sys/module/udate || exit 1
/sbin/insmod /tmp/a7m5-ui/ui-setup.ko \
  ui_memory_only=1 profile=ui-setup-functional-v1 \
  clock_model=virtual-clock-v1 generation=7 \
  initial_fields=0,0,1 \
  initial_date=234,7,11,7,12,0,0,0,0,0,0,0,1,0,0,0 \
  initial_zone=0,0,0,0,0,0,0,0 || exit 1
test -c /dev/a7m5-ui-setup || exit 1
export A7M5_UI_SETUP_PROFILE=ui-setup-functional-v1
export A7M5_UI_SETUP_CLOCK=virtual-clock-v1
export A7M5_UI_SETUP_GENERATION=7
# 保留 probe 原有 display/input/boot/provider 环境和原 preload 组合。
# 将这些 export 加入原 bootin 启动命令，使 im 继承；不要清除原已验 flags。
```

若使用原 v38，模块在 `for module in [...]` 的资源加载段加入，位置在 `isolate` 命令执行之前；3个 export 加到原 `command` 的 export 段。`files` 表仅增加 `ui-setup.ko` 的 host artifact 路径。原输入 service/config 的320B/QID807a0060集成由主管保留；本目录不改它们或既有 probe。

## 数据与 native 合同

| 数据/操作 | 合同 |
| --- | --- |
| 首设请求 `02cf0014` | 精确1B bool，显式初值0 |
| 镜像 `01070140` | 独立1B bool，显式初值0 |
| 教学 `02cf136b` | M5 专属1B bool，显式初值1 |
| `Backup_get_datasize/nread/read/write` | 原三 guide ID；另仅两端显式 opt-in 时38 locale ID。其它 ID 原 `RTLD_NEXT`；write 是 `(subsystem,full_id,input)` 三参，固定大小成功返回实际复制数1 |
| 时钟注册 | 原 udate 自身 bytes 核出的 `osal_reg_sync_msg_queue_cb(0090013d,&handle,void(body,context),context)` 四参 ABI |
| 用户 → native | 原用户 ioctl `80000006` 将48B envelope分配成32B原消息、复制source，再走原 sync dispatcher。回调只借 body；OSAL负责 metadata、copy-back/free |
| op2 | 同 kernel state 的 UTC 锚点 + 普通导出 `jiffies`/`jiffies64_to_msecs` 的实际经过时间，返回本地日期/zone；原 kernel CONFIG_HZ=1000 |
| op0 | 只支持 core 允许的 reason1/2、date type0/1/2及已允许 timezone keep/sentinel。type3、op3、reason4/8、通知不实现 |
| 业务失败 | core 返回码非0时，写原 s16 `payload+2=-1024`。不把 `M5_SETUP_*` 或 Linux errno 填入Sony业务槽 |

`abi.h` 的 pointer-free ioctl request 为72B，包含 version/op/id/bytes/generation/qid/source/data32/result。SIZE/READ/WRITE 支持原三 guide ID 与显式启用的38 locale ID；未知 ioctl、ID、代次或长度拒绝。Linux ioctl 失败在 monitor 保持 `-1/errno`；clock admission 的本地失败统一返回原已核 transport-invalid `-1024`，原 caller先检查transport，不会错误消费一个零业务回复。

每次 Backup 写入，kernel 在同锁下真实 write/read/compare；copy-out 失败恢复之前字段及revision。monitor 再用同 fd、同 generation 发独立 READ，比对 result=1和目标字节才返回1。close失败也保留失败；并发另一写者插在独立读回之前会得到 EIO，不覆盖另一写者或假报成功。逐项三字段 complete/restore 仍由原 core 提供，失败时读回恢复；没有每进程静态 settings state。

## QID、来源与 actor

原 register 只按 low16 绑定 queue，callback 本身不带完整 QID。因而 monitor 对**精确** `0090013d`、48B envelope、原 source0建立同 fd admission，再调用原 `osal_snd_sync_direct`；所有其他 QID原样转发。kernel 将 admission 绑定到真实 current thread 的 pid/start_time及原 im 进程的 tgid/group-leader/start/boottime/mm/exec 代次；第一次绑定还通过 `/proc/self/exe` 核实际正在执行的 im 完整原 SHA，而非只看 comm。

回调用原 `osal_msg_size`/`osal_get_msg_src` 取得 transport 合同，核32B/source0、相同线程和完整 admission原payload，才调用 core。回调源码不减body指针、不直接读其前方16B、不free、不发送或注册未知端点。OSAL原 API 在自身实现中访问其自有 metadata，不能把这些 metadata 当成 payload。low16 alias上的原调用可能落到同一原 queue，但无精确 admission只能得到业务错误，不能误消费成功。无 callback 实际执行的原 transport0，在 END阶段被拒为EPROTO，并由monitor返回-1024。

一个永久原 im task 引用防止进程 cookie 复用；不引用GPL-only put_task_struct，不支持原 im 重启。每个 open会话只持一个32B ticket，最大64个；close真实移除会话，不解除resident module或另建state。有效同进程不同线程可分别使用 admission；fork、exec或TID复用不会继承成功的clock ownership。

## 证据与验证边界

旧协议证据详见 [原交付报告](2026-11-07_UI-setup-native-report.md)、[scope](scope.md)，当前 locale 边界以 [API.md](API.md) 为准。host adapter 与真实 `device.c` 的 lifecycle harness 分别执行O2和ASan/UBSan，断言数以本轮receipt为准。device harness的kernel I/O、SHA和OSAL是明确测试替身，只验证init/ref/queue/error/copy-out/回滚及调用流程；原bytes/SHA/导出另由只读内容门核验。preload测试是真实宿主进程及fork，用文件共享的 ioctl替身证明client没有每进程settings缓存，不冒称实际guest/kernel跨进程消费。

AArch64 `.ko` 的 vermagic、原 struct module/current task关键字段、72B ioctl/16B status和所有UND普通exports逐项核验。`cleanup_module`、unregister、GPL-only ktime和原Backup导入均不存在。原件、共享prepared配置保全见 `preservation.json`。不能把以上host/cross证据提升为native加载或原AP消费通过。
