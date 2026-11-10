# A7M5 Kikilog memory slice v2

仅用于DT `model="A7M5 isolated QEMU bring-up"` 且模块参数`ui_memory_only=1`的本机guest。原模块/库/设置不修改，无Backup/NVRAM/物理硬件能力。本目录为唯一源码；构建输出在`runtime/research/kikilog-build/`。原合同与调查在`runtime/research/kikilog-bootstrap/`。

## v2 原加载兼容修复

v1在原v29 guest因依赖Proprietary `osal_uipc`继承taint，四个GPL-only符号被拒绝：`of_property_read_string`、`__mmdrop`、`ktime_get`、`put_pid`。原v1代码/模块/receipt/hash和全部旧验证保存在`runtime/research/kikilog-build/v1-history/`，原guest拒绝不回填。

v2保持自身GPL许可原样，全部UND必须从原Image的**普通**export范围或原osal_uipc的普通`__ksymtab`证明，不使用GPL-only、bridge、强载、改kernel表或改vermagic。DT守卫改为普通`of_get_property`取原bytes后精确长度+含NUL逐字节比较，仍只接受原model完整值。时钟改为64位`get_jiffies_64()`（AArch64内联读普通`jiffies`）→普通`jiffies64_to_msecs`，避免32位毫秒结果在约49.7天回绕；起点为jiffies模型的原计数偏移，依旧只用于单调timer差值，不冒充Sony墙钟。

fd actor不再依赖GPL pid/mm put API，也不保存可解引用的旧对象指针。只读取当前活task/group leader的TGID、leader start_time/start_boottime及leader/mm的整数地址cookie，与open时snapshot全部比较。fork/vfork/跨进程继承/SCM共享即使mm相同仍拒绝；同thread group允许。exec换mm、de_thread换leader保守拒绝；PID/地址复用还需两个新进程创建时间完全相同才会匹配。旧cookie从不转换回指针或解引用，close仅释放本模块owner allocation，不访问已退出actor。这是fd进程身份检查，不是原生qid pin。

Host新增同组pthread及真实fork/继承fd检查，另有PID/地址复用、exec/de_thread、空mm、死cookie和DT坏长度/内嵌NUL模拟检查。AArch64 probe核对原module布局及task字段；测试证据与guest仍分账。

## 当前实现

- miscdevice nodename `usb/kikilog`，权限0600；guest devtmpfs注册真实字符设备。不能在宿主insmod。本任务不创建宿主设备、不VM。
- 六个原ioctl，精确标量/4B容量/16B读请求；raw容量`0x203fd0`，实际RAM header+数据+export snapshot，已有记录读回是真实字节。
- 原OSAL `0x81100a36` 与 `0x811006e9`各注册async和sync callback。前者通过原alloc/setsrc/sync-send/free实际转发20B，后者才提交核心；void native callback的transport返回不能当业务接受，业务拒绝有计数和`M5_KIKI_REJECT`日志。
- 仅接受原bootstrap `type=0x11e,id=0,flags=0x10020` timer-start、`0x20020` timer-stop，以及`type=0x113`、id中类码c/e、flags严格为2100/2200/2010。其他类型/flags/长度拒绝并记录。时间为明确功能模型的单调毫秒；read诊断/新输入推进计时，stop/close冻结实际elapsed，不伪称Sony墙钟。
- 256条完整20B输入及sequence/time/elapsed保存在RAM；每条真实写raw的combined-id/单调时间或elapsed共8B。记录满或128项pending满时拒绝新输入，不覆盖旧数据。数据及pending在注销/close后保留，需下一owner显式注册才投递。
- 每条12B通知只在记录提交后生成，source显式设置`0xa5a5a5a5`，sync返回后producer free。失败不移除pending、不删除记录。无首通知、无假ready。

## 重要受限范围：没有原生queue owner/generation pin

原`osal_stat_msgq`会截低16位，返回queued/async_callbacks/broadcast/sync_callback四个u32；**不能证明SID、owner或allocator世代**。本实现不提供假pin：仅一个活fd，fd绑定TGID/创建时间/整数地址cookies/token，继承fd在另一进程拒绝；qid须匹配normal dynamic范围且当前有sync callback。只在该fd **KL_NOTIFY注册ioctl的同步窗口** 使用调用者刚提供qid，逐条重查callback后发通知；后台输入只提交journal和pending，绝不自行使用长期缓存qid。

因此后来的记录需要同owner再次执行KL_NOTIFY才能投递。这是有意的最小slice边界，不能称完整异步Kikilog。未知/无callback/范围不符qid拒绝；同低slot被原allocator复用但SID/世代改变的情况**现有public ABI无法可靠识别**，也无法证明qid确属该fd进程。`owner_pin_verified=0`在read诊断/构建receipt/日志中固定如实报告。只有主会话接受此明确同步窗口限制并保证原AP queue在调用内不撤销，才可进入guest验证；若要求强原生qid owner/pin，则本项仍阻塞，不应把host live参数测试当原生证明。

输入queue注册只在原query确认无queued/async/sync consumer时进行；不替换已有原Kikilog服务。close先禁止admission、原unregister所有自己的callback并等待inflight归零，再释放owner。detach失败进入quarantine并保留额外module ref，拒绝重新open/卸载，不释放仍可被callback引用的静态状态。

`osal_msg_size`读body-8；`osal_set/get_msg_src`写/读body-12；reg APIs为四参`(u32,void **handle,void (*)(void *,void *),void *context)`，unreg为两参`(u32,void *handle)`。原wrapper释放queue锁后调用callback；sync只借body，async callback收到一个owned ref并在消费/拒绝后原free。详细原bytes/export证据见build输出`native-abi.json`。

## 生命周期与未实现项

KL_INIT只在原callbacks成功注册后对caller成功；部分失败拆除自己的资源，实际已经到达的记录保持证据。KL_UNNOTIFY清目标，pending不丢。导出lease是owner绑定的独立snapshot，新增记录不改该snapshot；KL_FINISH或close释放lease。copyout失败主动撤回export，避免挂住。

这里没有恢复所有held-status重放/日志数据库/原operation日志/加密、完整suspend/exit ioctl。未知ioctl（包括80044a22）返回ENOTTY并留证，绝不空ACK。原库init_ope的Backup依赖仍未解决。未验证原AP是否需要更多初始记录/flags；拒绝日志是下一次有界推进的依据，不默认扩大白名单。

## 构建与验收分账

项目根目录运行：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/kikilog/build.py
```

只复用现有prepared build，不改配置、不运行modules_prepare、不构建完整kernel。生成OSAL symvers来自原`osal_uipc.ko`的真实`__ksymtab` PREL32 exports；所有最终UND再按原main Image的PREL32 export bytes、**ordinary/GPL表范围**、namespace及kallsyms地址核对；依赖Proprietary时GPL-only/未知class一律拒绝。校验vermagic完全等于`5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64`、无MODVERSIONS/签名、无Backup UND、prepared关键输入SHA不变。没有拼接module或改vermagic。

host tests覆盖真实输入/读回、坏长度/未知命令、提交后通知、失败保留、错owner/注销/重开、export snapshot/边界、原bootstrap timer时间推进与停止、容量满原子拒绝。host普通及ASan/UBSan与原AArch64 ABI/build分别记录。

guest load、原queue实际消费、原notify/AP回调、原LCD/UI/MENU均必须保持false，直到主会话另行实测。不要将交叉编译通过提升为UI恢复。
