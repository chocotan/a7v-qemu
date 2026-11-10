# 六键 virtual physical input

这是显式本机功能 profile `virtual-six-tact-resident-v1` 的正式实现：维护六个虚拟按键的实际0/1状态，经原OSAL向 `0x807a0020` 发送16B边沿。2026-11-10起，同一 `0x007a0001` 不可变配置另包含原MediaDetect的两个软件事件路由，**总8行/416B，虚拟writer仍只接六键**。历史六键构建/host结论见下；原MENU输入已接收并转换，实际LCD/主页/MENU仍未通过，新媒体路由的原AP消费另立验收。

该 profile 限定一台隔离 VM 内单个常驻原 AP/Recv，不支持 AP 重启、InfraInput 析构、强制卸载或 OSAL unregister。主监督器须先验证主页和原 `I-InputRecv` 已建立，再启用 producer。队列 stat 不是 receiver generation pin；本实现不把它报成该证明。

## 统一构建

在项目根执行（`0x807a0060` 只是本次明确选择的候选队列，主会话须确认实际无冲突）：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m pytest tests/test_virtual_input.py -q
PYTHONDONTWRITEBYTECODE=1 python3 source/services/virtual-input/build.py --status-qid 0x807a0060
```

需要现有 `cc`、pthread、`aarch64-linux-gnu-*`、Python pytest/pyelftools，以及已经准备好的匹配 5.15.179 内核构建输入。不运行 modules_prepare，不改共享 prepared 树。所有产物、原 stdout/stderr/rc 与失败记录写入 `runtime/research/input-batch-impl/`。`build-receipt.json` 记录原内核/原库固定 SHA、源码、generated header、模块、同一 C 配置 blob 和实际未执行项；`export-audit.json` 对每个 UND 核普通 EXPORT_SYMBOL。原 proprietary `osal_uipc` 的 taint 按正常依赖继承，源码 license/vermagic/原 exports 不变。

构建**必须**传 `--status-qid`，没有默认值。该命令只生成一份 `generated/virtual_input_config_generated.h`，模块与 `input-config.c` 都用它。生成的 `input-config.bin` 来自编译后的 C provider 实际 read，Python 不维护第二份编码器。`config.aarch64.o` 可供主 bootstrap 构建接线；主若重编译 C，须把同一 generated 目录加入 include path。

模块的加载参数也必须显式包含相同 `status_qid`、`ui_memory_only=1` 和 `profile=virtual-six-tact-resident-v1`，且须在启动原 im/InfraInput constructor **之前**完成加载。本目录没有加载/VM 启动脚本。模块在注册前核 DT model、实际 kernel release 和七份原文件的固定大小/SHA；这属于内容 guard，不等于运行内核或已加载代码 RAM attestation。

## 主 bootstrap 接线

纯 C API 在 [../../bootstrap/input-config.h](../../bootstrap/input-config.h)，实现 [../../bootstrap/input-config.c](../../bootstrap/input-config.c)。本交付未改 `mwf-memory.c`、任何既有 build.py、tools/probe、stream2 或 cp-capid。

| API | 行为 |
|---|---|
| `a7m5_input_config_size(profile,id)` | 只对精确 profile + `0x007a0001` 返回 416；其他返回 `-ENOENT` |
| `a7m5_input_config_read(profile,id,out)` | 与原 Backup_read 一样没有容量参数；写恰好 416B，成功返回 **416** |
| `a7m5_input_config_copy(profile,id,out,capacity)` | 有容量的调用方使用；小于 416 返回 `-EMSGSIZE`，不写输出 |
| `a7m5_input_config_status_qid()` | 返回本次编译选择的实际 status QID |

主 `Backup_get_datasize` / `Backup_read` 只在明确开启该 profile 且 ID 精确匹配时调用上述 size/read，其余保留原 reader。不要按 caller、返回地址、进程或请求 type 分发不同 blob；两个 lookup、所有 caller 必须看到同一内容。该 API 不读取环境变量、不修改原单例、head=-1 或 constructor，也不手工创建原线程/队列。

原 `libbackup.so+1e38` 的 Backup_read 取同步 reply slot 返回，并非 `backup_sync_msg` 的 transport rc；原 `backup.ko+24f0` 调 `195c` 读内容，后者 `19ec` memcpy 后 `1a08` 返回实际 data size。因此这里成功返回416，不能返回空ACK 0。read 没有 capacity 参数，接线方必须使用同一 size API 分配后再调用；有容量的本机 caller 用 copy。

## 完整 blob 与六键政策

完整容器长416B：16B type2 header、384B八行、16B type0 terminator；没有杜撰magic/version前缀。

| 偏移 | little-endian 内容 |
|---|---|
| `0x000` | `{opaque0=0,skip=384,type=2,payload_bytes=384}` |
| `0x010` | 六个虚拟按键行，每行12个u32 / `0x30`字节 |
| `0x130` | 原媒体槽事件 `0x0c000003/4` 两行，flag均`0x40`允许原多订阅，osalId均0 |
| `0x190` | `{0,0,0,0}` type0结束记录 |

行按 unsigned keyCode 升序排列：`UP=3 LEFT=15 DOWN=30 MENU=1ab ENTER=1ac RIGHT=1af`（均为十六进制）。原 AP 三元组逐字证明 physical==logical、condition=`7ffffffe`，证据引用见下面 E1。condition 属于原 12B 注册表，不另塞进 type2 行。

六个普通键行依次为 `{keyName=0,infraName=0,keyCode,localCode=0,yuusen=0,repeat_time0=0,repeat_time=0,group=0,flag=0,osalId=本次QID,dummy1=0,dummy2=0}`。这些零值是明确本机政策，不是 Sony factory 配置。六键各为 binary tact：初态 released=0、pressed=1、sub/ex=0、from_type=1。重复边沿拒绝；原 repeat 线程仍自然创建，运行期原 override 的行为保留。

原媒体两行只把flag设为`0x40`（共享bit6），osalId为0，其余字段0。原`libObj+d2160`读flag+20、`d2164 TBNZ bit6`允许相同键跨callback；否则原SetEventKeyList遇重复直接拒整批。原App1085正常键表在3c9920c/3c99218也包含这两个媒体键，原MediaDetect已独立订阅，因此先前flag0虽然能路由媒体，却导致正常键组注册失败且table为空。`034902`被动原观测见normal恢复入口而未见callback移除，不能再把空表当作晚时清空；本次只修明确虚拟配置的共享属性，不改原注册API/强插订阅。媒体状态约定继续为：不向虚拟状态服务查询、不合成卡状态、原GetPhyKeyStatus保持UNKNOWN。原MediaDetect通知、原AP callback及原InfraInput生产/队列/释放实际驱动这些路由。原 `libObj+d34d0` 对缺少的keyCode直接丢弃，原SetEventKeyList也按同表lookup；六行旧配置因此不能路由这两个软件事件。两条原AP注册项的physical/logical/condition及原media表均由固定原ELF核定；其它十四槽不自动扩展。

只有 type2 被实现。type7/其他 type lookup 自然 miss，同一完整 blob 不因 caller 改变。本交付不声称完整 Backup、所有物理键或拨盘可用。

## 状态 callback 与 producer

原四参 `osal_reg_sync_msg_queue_cb(qid,&handle,void(body,context),context)` 注册实际 sync consumer；同 low16 的现有消费者导致初始化失败。`osal_reg_public` 是一个全局两槽 `int(u32,body)` singleton，现由 CP 服务持有；本服务使用高 nibble 8 的原 local route，**不第二次注册/替换该全局表**。`native_abi.h` 保留准确声明和 16B layout 检查，原 CP public 路线不受输入服务接线影响。

状态请求精确 24B：`{opcode,key,sub,status,ex,from_type}`。已知合法查询由同一 owned key record 写完整实际结果。core 在 producer prepare→finish 期间返回 EAGAIN；void adapter 将完整可信请求的 **status** 改为原 `7fffffff` unknown，保留其余 20B，真实 pending 不伪装 released。未知键/op 和 quarantine 采用相同原业务 unknown 状态。非法长度/source/actor 完全不写请求，只记 ledger；callback 不 free 借用消息，原 caller copy/free。

原 `libObj+cf6f0` 以 24B/flag4 调 helper；`d55c8` copy 回原栈，`cf750` 从栈 +4c（请求 +0c）直接返回 status。`cf5f8` 本身在缺 osalId/helper 失败时返回 `7fffffff`。因此该值是原 caller 实际消费的业务结果，没有新增 error 字段，也不依赖 void callback 的返回码传播错误。

producer 分配原 16B `{key,sub=0,status=0或1,ex=0}`，source 设为自己实际注册的 status QID，向 `807a0020` 发送。不得用 allocator 默认 `a5a5a5a5` 或 Recv self-source。send 成功只表示 local enqueue；producer 不再触碰/free 该 body，receiver 可在 send 返回前已读并 free。确定 send 失败才 caller free；freefail 保留 pointer/quarantine；模糊结果不尝试再次 free，不 commit、不补 release、不重试。

状态 service 仅允许实际绑定的原 im actor 发起原 getter。第一次合法、已知键查询可自然绑定原 im 进程；主 bootstrap 也可在**原 im 自身**用只读设备 fd 调 `VP_BIND_READER` 提前绑定。绑定保留一个真实 group-leader task ref，最多一个、永久至 VM 销毁；producer 检查该进程 exit/exec/mm 生存边界。它不是独立 Recv 线程 pin。

## 主 key 工具的最小 ABI

[abi.h](abi.h) 提供本机字符设备 `/dev/a7m5-virtual-input` 的 ABI。单个长寿命 key 进程以 O_RDWR 打开；第二 writer fd 返回 EBUSY。fork/exec/其他进程不能继承使用已有 ownership。原 im 只读 fd 仅能 `VP_BIND_READER`，不能发键。

1. 主监督器核原 ctor 已自然建立四线程、原 Recv/主页已就绪并在 VM 生命周期保持；确认无 AP 重启/析构。
2. reader 已由自然 getter 或原 im 的只读 BIND 绑定后，writer 用 `VP_ACTIVATE` 传 16B `{lease:u64非零,version:u32=1,flags:u32=VP_MAIN_RECV_READY}`。lease 首次绑定后不可换代；flags 是监督器前置承诺，不是内核伪造的消费者证明。
3. 每条 write 恰好 16B `struct vp_edge`，只有六 key、binary status、sub/ex=0。未知键、非 binary、重复按/释放、pending、uncertain 都拒。成功返回16，只记 enqueue。
4. `VP_READBACK` 返回 ABI v1 的 224B `struct vp_snapshot`：六键实际状态、lease/generation/event serial、pending/uncertain/retained、status 成功/unknown/拒绝计数与最后 rc/source/size/tgid。成功 commit 才 generation/serial 各加1。
5. close 不发伪 release、不清 held、不转让 actor。相同仍活的进程可 reopen，并用原 lease 重新 activate；不同 actor 永不接管。主须先真实释放 held keys。AP/Recv 停止、模糊 send 或 freefail 后收尾交主监督器处理，不能 unregister/卸载后继续。

原 OSAL stat 可能创建空队列，不能仅凭 stat0 判 Recv 存在。core/host 的缺 consumer 路径拒绝且不分配/commit；native 的有效区间由主监督器的真实 Recv 验证和常驻政策限定，尚未获得 per-thread generation/drain/free 观测。

## 验证与证据

host 的独立 pthread consumer 实际取 16B、核 owned source、在 producer 返回前读 pending 状态并 free heap。24B 同步查询另用真实 heap body，经 void callback 实际改写、transport 固定返回0，caller copy-back 后才 free；测试从 business status 和 ledger 区分成功与 UNKNOWN。正常六键 3,072 次交替边沿加故障/重开场景实际消费5次；每种 O2 与 O2+ASan/UBSan 配置分别执行。完整24B同步状态读回、UNKNOWN保留op/key、非法size/actor输出不变、所有权/真实fork与继承fd/第二hostfd、旧token、缺consumer、alloc/send/free失败、模糊send与代次均有 assert。宿主 actor 的 PID/fork 为真实，其他 task scalar 是标注 fixture；host fd 是 Linux 测试端点，未执行 native char file_operations，host consumer 不等于 native OSAL。

| Evidence | 内容 |
|---|---|
| E1 | `runtime/research/input-event-v38/ap-bindings/bindings.json` 及原 AP 六条 12B；builder/pytest 实核原字节 |
| E2 / E-imports | 既有 `config-contract/consumer-evidence.json`、`virtual-device/abi-evidence.json` 和 SOURCE-ABI；复用原 imports/exports、getter/helper/Recv/Main 证据 |
| E3 | `runtime/research/input-batch-impl/original-contract.json`：七原件固定 SHA，原 Backup_read/全局public/getter 合同 pins |
| E4 | `host-receipt.json`、pytest日志、实际 binaries/config blob；O2 和 ASan/UBSan 分别记账 |
| E5 | `build-receipt.json`、`actor-abi.json`、`export-audit.json`、`preservation.json`；仅交叉 build/export/内容 guard |

| Finding | 证据 | 状态 |
|---|---|---|
| F1 六键 physical/condition/type2 policy 与同一实际size/read | E1/E2/E3/E4 | source + host |
| F2 void callback 以原 UNKNOWN status 表达真实未知，合法状态实际写回 | E2/E3/E4 | source + host；native callback 未执行 |
| F3 owned source、16B实际读取/free、事务/quarantine | E2/E4/E5 | host + cross build；原 OSAL enqueue/free 未执行 |
| F4 permanent self-pin + 一真实 AP task ref，原public表不覆盖 | E3/E5 | source + cross build；常驻AP/Recv前置须主监督器实际核 |
| F5 原四线程、28/32B、六键 main/MENU/LCD | E2/E5 | 本轮未执行，保持false |

历史Path P1，`path_type=callflow`：原六行320B provider(F1) → 原 constructor(未执行) → 本机六状态/原16B producer(F3) → 原Recv/28B/Main/cache/bindings(E2) → 原32B callback/AP/LCD(F5)。本轮实际执行终点是 host consumer 和 AArch64 交叉 build。

实施顺序：只读复用已完成研究 → 移交六键core/native/config → 一轮host/sanitizer与交叉build → 交主统一接线。历史研究原型仍保留其 fixed EOPNOTSUPP 结论；本实现的受限常驻合同和业务unknown适配是新增成果，不回填旧验证。
