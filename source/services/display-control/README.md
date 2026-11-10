# M5 有限 display control provider

当前有限接口合计60项，前32项保留既有行为；新增28项中，18项已恢复原纯软件配置字段更新，另10项返回明确的“未实现”结果ffffffff，不代表60项显示业务均实现。新增范围为 `014b/016a/016b/016c/015f/011f/0120/0164/011e/0159/0111/015e/0161/0404/0409/0401/0402/0400/0408/0405/0406/040a/041e/0131/015a/0128/0169/0135`，逐项请求长度来自固定原AP完整producer，结果opcode/12B长度及u32结果来自固定CP原builder。`evidence.py`固定全部窗口，`core.c`只有这28项精确表，未知/尺寸/tag/source/owner/代次不符仍拒，不按前缀泛化。原16B/18B数据查询不套入该12B结果合同。

18项纯软件setter为 `011f/0120/0164/0111/015e/0161/0404/0409/0401/0408/0405/0406/040a/041e/0131/015a/0128/0169`。`fields.c/.h`实现原CP共享字段byte/known布局、byte→u32零扩展、原宽度写入及条件保留：0111只有mode1/2才更新41c/420/424；0405仅索引0–7写入五张byte表；0131/015a的零参数保留旧值及unknown。双bank加独立expected副本做完整读回，发送前再次核对，失败回到原active/revision；原有slot保持位置，其他字段未知，不默认造已知0。软件setter完成只表示这些实际owned字段已更新，原物理apply、YUV读取、ready和像素单独验收。

其余10项仍只返回ffffffff，不能把它们升级为配置或硬件成功。全部28项保存整个原请求快照（最大176B），投递前重新比较完整payload，真实OSAL分配/内容核同/发送/原requestfree；source仍只准原81cf6xxx，013e单独原80946xxx策略不扩展。queue/rollback/duplicate/reentry/actor/lease守卫保留，晚期输入或field-bank改变拒绝并清理真实reply。每项原CP builder执行0/ffffffff/非零poison三组结果（84例）；18项原Thumb handler另作576组canonical值/known/条件保留/rollback差分，不cut业务handler，仅cut日志辅助与最终transport。原AP实际消费与完整主页/MENU另外验收，原断言不改。以下20项描述属于原历史切片，不回填。

2026-11-10 并发修正：`032334` 原 `3a7b9a0→3a72840` 的041f send与另一正常VDF sender重叠，旧native `mutex_trylock(state_lock)` 在进入dc_dispatch/日志前返回BUSY，原wrapper1076断言。该命令在`030733`同一原产物已rc0消费，因此不是新增wire域。普通进程上下文改用同一 `mutex_lock` 等待串行；同task重入仍在锁前置reentry_fault并拒，atomic/IRQ上下文仍拒，qid/actor/lease/metadata/queue/rollback全部保留。CP路由在CP锁之前走独立display receiver，未引入CP→display交叉持锁；`/dev`快照与所有send共享同一state_lock。host适配与既有线程检查同步为等待后完成真实store/readback/free，重入/发布后失败用例不变。该修正仅处理正常线程竞争，不把任何原像素或硬件ready提升为通过。

本目录实现显式 `display-control-ui-v1` 的20条M5有限操作（模块实现v6）：原10条显示策略、4条TC byte→u32配置，`0165`的18B设备尺寸/aspect数据查询，以及`0154`的有限OSD选择配置。查询必须有同generation的显式`virtual-vdf-info-v1`资源；默认关闭，不从BSS造回复。原v46–v49已实际消费0422并独立读回u32，v51原panel1已完成u32读回及requestfree，0165有一笔真实18B数据发布；独立原AP reply copy/free尚未直接采到。v52原0154 u327已消费；v53原013a与三次0148数据接受/投递/free通过，当前新0500/0144原验待执行，历史失败不回填。它使用普通kernel OSAL入口和原valloc/send/free；像素继续由原GPE/LZ/LCD消费，任何物理scanout/connected/ready保持未验。新数据源、原命名证据和原帧几何核对见 [DEVICE-INFO.md](DEVICE-INFO.md)；依同代panel资源的013a斜率和0148完整40B布局接受见 [LAYOUT.md](LAYOUT.md)；真正1500主线程事件及24×32B布局选项转换、校验、双bank缓存见 [BANKS.md](BANKS.md)。

构建与测试从项目根执行：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/display-control/build.py
PYTHONDONTWRITEBYTECODE=1 python3 -m pytest tests/test_display_control.py -q
```

输出限于 `runtime/research/display-control-impl/`。入口包括 `build-receipt.json`、`host-receipt.json`、`capability-matrix.json`、`export-audit.json`、`actor-abi.json`、`original-contract.json` 和带原字节的 `original-windows.asm`。构建不改共享 kernel prepared tree；使用独立副本，不重跑 prepare。失败日志保留为 `logs/` 与 `failure-*.json`。

## 精确 wire 矩阵

以下偏移从 **OSAL body** 起，均 little endian。服务 qid 只接受原 M5 `92840747`；共同 header 为 `{u16 200d, u16 command, u16 exact_length, u16 8001}`。

| 命令 | 原 M5 caller | 长度 | 接受的 payload（+8 起） | 回复 |
| --- | --- | --- | --- | --- |
| `0118` | `app+3a7d8a8` | 22 | `3,b,b,0,0,0,0,0,0,m,0,b,m,b`；b=0/1，m=0..2；panel字段另写完整u32/readback | 无；原异步 send |
| `041d` | `app+3a7b808` | 10 | 原payload byte零扩展为ownedu32，tail0；CP `b112492`实际存+4f4/readback | 原 `141d` 完成12B；不写ready |
| `0145` | `app+3a72ca4` | 10 | 原 `u16` mode，仅准入0/1；CP `ae42fc8` 转换同值，owned virtual 配置写入并读回 | 原 `b11583c` 构造 `1145` 12B result；物理 apply 未验证 |
| `0301` | `app+3a7eea8` | 12 | 仅原已见path/mode/format全零tuple，四byte原样owned写入/readback；原CP按byte转换 | 原 `b115a3c` 构造 `1301` 12B result；物理pipeline未验证 |
| `0170` | `app+3a778e4` | 10 | 原bool0/1；CP `b11274e/75c` byte→ownedu32，写入并读回 | 原 `b115ccc` 构造 `1170` 12B result；不写ready |
| `0110` | `app+3a73618` | 10 | 原bool0/1；CP `b110e62/70` byte→独立ownedu32（原+60），写入并读回 | 原 `b1133f8` 构造 `1110` 12B result；物理apply未验证 |
| `014e` | `app+3a73ab0` | 16 | 仅原已见8B `0300010000eb8080`，mask3/mode1及原color tuple写入/readback；原CP同tuple转换 | 原 `b11560c` 构造 `114e` 12B result；物理color/plane apply未验证 |
| `015d` | `app+3a74a24` | 10 | 仅原已见mode0/tail0，独立写入/readback；CP `b1179cc`转换到原typed mode0 | 原 `b1156de`构造 `115d` 12B result；物理apply未验证 |
| `013e` | `app+3a73844` | 8 | 原异步YUV读启动，功能后端明确不可用，owned scalar `ffffffff` 写/readback；本接口单独接原作用域来源 `80946xxx` | 原 `b114d98`构造 `113e` 12B失败result；不声称read/ready/物理成功 |

013e来源已从原v37保存RAM的 `app+9de3768` 对象读到80946114，并核原send helper先load该word再set_msg_src；该namespace只准013e，不扩其它写入/通知的来源。原lower0309 transaction错误确实返回ffffffff，结果builder搬运完整u32。功能模型只投递这个失败result，要求队列空且异步consumer最多一个，duplicate/broadcast/sync仍拒。原始输入、owner/actor/generation、同代panel、真实alloc/send/free及rollback仍核；没有启动YUV读取、没有数据buffer或ready伪造。
| `0119` | `app+3a75a74` | 28 | 前三字节仅 `000/011/110/010/101/001`，其余17字节0 | 12B，command `1119` |
| `011a` | `app+3a73cd8/3a73e98` | 14 | `1,14,0,14,v,0`，v仅2/4/6/8/10/14 | 12B，`111a` |
| `015c` | `app+3a75888` | 10 | wire值0..5，尾byte0；API selector0..5映射 **1,2,4,3,5,0** | 12B，`115c` |
| `0160` | `app+3a75518` | 10 | 精确 `2,0`，独立 boot 设置 | 12B，`1160` |
| `013f` | `app+3a7524c` | 10 | 有限 byte0/1，尾byte0；本轮 boot 实际 builder输入1 | 无 |
| `0155` | `app+3a752c4` | 10 | 有限 byte0/1，尾byte0；本轮 boot输入1 | 无 |
| `0142` | `app+3a7533c` | 24 | `0,0,0,1,1,0,0,0,<原main_qid:u32>,0,0,0,0` | 无；只保存策略和队列值，不合成通知 |
| `011b` | `app+3a75464` | 10 | selector3，size1..16；原 builder 在此范围外不发送 | 无 |
| `015b` | `app+3a755ac` | 10 | 有限 byte0/1，尾byte0；本轮 boot输入0 | 无 |
| `0422` | `app+3a7d0e4` / `tc_stepping_spec:Cons` | 10 | 精确 `1,0`，原当前cold constructor常量1 | 无 |
| `0302` | `app+3a78ce8` | 10 | 精确 `1,0`，原当前constructor常量1 | 无 |
| `0421` | `app+3a7cf10` | 10 | 原u8与尾byte0；功能profile保留opaque原值 | 无 |
| `041f` | `app+3a7b9a0` | 10 | 原输入低byte与尾byte0；功能profile保留opaque原值 | 无 |
| `0165` | `app+3a75c74` | 8 | 空请求payload；源未配置拒绝 | 18B `1165`，真实panel/EVF尺寸与aspect，不是空ACK |
| `0154` | `app+3a74e7c` | 10 | 当前实际mask7、尾byte0；有效mask写入完整u32并读回 | 无1154回复；原request free，物理OSD apply未验 |
| `013a` | `app+3a7434c` | 10 | 当前实际slope0 / selector1；依已配置panel，完整u32读回 | 12B `113a`，配置完成结果 |
| `0148` | `app+3a51bf4` | 40 | 精确v52原32B布局payload，640×480源资源匹配 | 12B `1148`，validated acceptance；后级physical apply未知 |
| `0500` | `app+3a7ba18` | 10 | 已观察的gate1/尾0，原main source一致，真实u32/source读回 | 真正12B `1500`事件；AP当前函数不等待 |
| `0144` | `SendVDF_SetYuvLayoutOption` | 776 | 全24×32B逐字段转换/原validator、同代panel资源、768B双bank读回 | 12B `1144`，配置接受；不称frame/scanout |

四项TC原CP处理都将消息+8的u8零扩展写完整u32，分别到原对象+388/+548/+544/+4f0；handler和receiver均不造completion，receiver释放同一输入一次。当前模型只恢复对应owned配置状态：实际u32赋值、独立读回、原request free后commit，不模拟未闭合的时码硬件推进/物理策略。`0421/041f` 的u8域是本功能profile的opaque存储域，不宣称256个值均是有效物理硬件政策；`0422/0302`只准入原已见常量1，别的值仍拒绝。四项都不绑定Panel/OSD的main_source，因为原source是每调用临时dynamic ID。原证据在 `runtime/research/appfw-v45-fault/fault-contract.json`，旧模块/源码保存于 `runtime/research/display-tc-control/baseline/`。

四条等待命令的 completion 为 `{u16 200d,u16(command|1000),u16 12,u16 8001,u32 result0}`。原 CP `b113bdc/b113e64/b115698/b11576a` 及 `b114782` 提供对应 header、valloc、source92840747、send 和 send失败free 的原字节依据。result0只在本模型确实保存/读回请求后产生。未知命令不产生错误包或空 ACK。

`011a` 在这里支持 LCD 和 dim 的共用 wire。EVF device2及自动亮度映射、其他原 sender、标量值2..255的额外含义、几何/plane/layout命令均未准入。虽然三个 byte builder会直接搬运一个byte，本实现只提供有限0/1策略；更大值真实拒绝，不能以 builder存在推定所有值合法。

## 原 sender 与 public ABI

原 `app+3a72188` 对此 qid 实际执行 **osal_snd_msg**，随后在独立动态 source 队列执行 rcv/free。故“业务同步等待”仍进入 public `.send`；不是借用输入buffer的 OSAL `.sync_send`。后者在native export入口**不读metadata、不取锁、不free借用body**，直接返回 `-1024`；交叉构建还核该入口只有常量错误返回两条指令，host组合用非message指针验证拒绝。两个 callback均为 `int(u32,void *kernel_body)`，非NULL，16B原表布局由匹配 kernel 编译 probe 核实。

临时 source 由原 `28a43f4` 经 `osal_dynamic_id(2|28,osal_subsystem_id()&ffff,&id)` 分配并在 `3a71110` 释放。主线程 source 在 `3a72958→3b18a94` 以同规则独立生成，原全局 `9de3758` 保存；`0142` 搬该实际值。接收域限定原 M5 im `81cf6000..81cf6fff`，不写死v38的slot `6147`。这个 namespace 的运行锚是已有 v38 同 transport 原包，不声称新的 native source 观测。临时 ID每笔重验，main ID仅在首笔成功事务绑定，后续 main-source setter及0142必须一致。

原 sender 的 `osal_snd_msg` 真实调用此 public receiver；该 provider在原callback内消费请求，不另造本地OSAL队列、接收线程或第二次send。**真异步成功来自实际保存/读回和原request free，不额外投递 completion。** “请求已进入 public”与“原本地队列 enqueue”分开；本轮不报告任何 native enqueue通过。四条setter等待命令才通过原 `osal_valloc_msg_wait(source,&reply,12,0)` 投递12B完成；`0165`另分配18B，带已核实际source10B；两者均通过原 `osal_snd_msg(source,reply)`，原AP rcv/free保留。无接收hook或替代pool。

## 统一集成边界

原 kernel只有一个 public owner。本模块默认 `public_owner=0`，只提供两个普通 exports：

```c
int a7m5_display_control_send(u32 qid, void *kernel_body);
int a7m5_display_control_sync_send(u32 qid, void *kernel_body);
```

主公共owner现已在 `source/services/cp-capid/` 的v5中组合：显式 `display_profile=display-control-ui-v1` 才将 **`qid==0x92840747`** 路由到对应export，其余服务保持原路径。路由发生在CP metadata/mutex/transaction标记之前，display使用自身trylock和reentry，互不借用last/phase或隔离状态；原高8回复不进入public。两个普通静态符号依赖使用本构建的 `module/Module.symvers`，没有 kallsyms 地址、GOT patch或第二次reg_public。本次授权只扩展CP公共owner和其测试，不修改probe、MWF、display像素、UI、input或stream2代码。

仅在独占display隔离环境中，未来加载者可显式选择 `public_owner=1`；原注册若已占用则真实返回失败，不unregister、不抢占、不重试。无论是否注册 public，模块都持永久self ref且没有exit/unregister，供受管实例生命周期使用。三个必要参数为 `ui_memory_only=1`、`profile=display-control-ui-v1`、非零 `generation`。没有默认物理尺寸或代次。

CP v5的静态依赖要求在原OSAL/stream2基础服务就绪后按 **dmm-audio → display-control → cp-capid** 加载，两个业务profile关闭时也相同。display参数固定为 `ui_memory_only=1 profile=display-control-ui-v1 generation=<主选择的同run显式非零代次> public_owner=0`。CP组合内容门始终核三个已部署ko文件、两supplier源码/build收据和普通导出；主传入 `--display-generation`，收据给出同一加载参数，之后统一guest验收须读回实际generation核同。独立display的下列门仍只验证自己的五原件和模块；它不替代CP组合门。

部署前主集成须使用本构建的内容门读取**实际 launch root与kernel文件**：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/display-control/build.py \
  --verify-launch-root runtime/prepared/root --kernel runtime/imports/dev/vmlinux.bin
```

该命令只有当这两个路径确为主集成实际launch输入且其中五个固定文件均匹配时才适用；本任务没有调用launcher或执行加载。guest启动文件不齐会真实拒绝，不自动补原件。模块加载前也会在guest通过kernel_read+SHA256复核固定五文件和原osrelease；文件hash不冒充运行kernel RAM或已加载DSO text证明。

## 状态、错误和生命周期

`dc_state`有20个独立槽，输入上限776B、日志前缀40B、每值payload上限32B，0144完整数据放独立2×768B配置bank；panel和TC配置保存完整u32 `scalar`。前14配置及新增OSD配置初态unknown；设备Info槽仅在显式profile和六项资源参数配置成功后known，保持同代只读源，不叫ready。`dc_readback`对unknown返回 `-1018`；不填默认ready、初始LUT或面板模式。每笔prepare仅改变对应owned槽，读回核同；public原send返回成功前才commit。诊断节点 `/dev/a7m5-display-control-state` 只读、0400，导出逐槽payload、generation、revision与最后/首失败所有权。

| 失败边界 | 请求所有权 | 回复所有权 | 状态 |
| --- | --- | --- | --- |
| 未知qid/command、坏长度/tag/value/source/actor、borrowed sync | caller保留，不free | 无 | 不变；不隔离其他服务 |
| reply队列busy、alloc失败、alloc成功但NULL、readback/reentry拒绝、send失败 | caller保留 | 已分配未发reply按source free；记录free失败 | 撤回owned槽前像，不commit |
| allocator返回request本身 | caller保留，不覆盖、不free该指针 | unresolved，记录非法alias | rollback，display uncertain |
| 真异步request free失败 | 归属无法确认，unresolved，不重试 | 无 | rollback，display uncertain |
| 真异步free成功后的重入故障 | 已freed，不能称caller retained | 无 | rollback，display uncertain |
| 等待命令reply已经enqueue，request free失败 | unresolved，不重试 | 原队列/receiver接管 | 已发布，保留commit，display uncertain |

uncertain仅阻止本display实例后续事务；未知qid不读metadata、不取state锁、不quarantine其他服务。每笔原失败码保留。原sender存在断言，返回错误可能使AP停止；不能把“拒绝正确”记成原启动已过。

native读取当前真实group leader的TGID/start_time/start_boottime/exec/leader/mm cookies，首提交后绑定同owner并永久retain实际leader（unresolved事务同样retain，最多1个），允许同TGID线程；fork/exec/mm改变或PID复用均拒。调用被mutex_trylock串行化，竞争立即 `-1018`，无无限等待；同任务重入在锁前捕获，并让外层未发布事务撤回。generation由显式实例参数固定，初始化一次，不提供reset。

**剩余合同限制**：原public/queue API没有qID owner-generation或live-allocation认证接口。queue stat只检查四个word的队列形状，不能当生命周期pin；实际leader pin也不等于queue pin。本实现只准入固定原AP/原valloc的受管调用，不声称能接受恶意伪header或任意kernel pointer。后续统一run须证明实际动态队列仍由原sender持有，原rcv/free和正常退出真实发生。若主线要求可抵御恶意同进程队列销毁/重用，当前仍blocked，不能以host测试替代。

## 验证与未完成项

`selfcheck.c` 覆盖每条命令正/负例、所有header字节、精确长度、LUT/LCD/font byte域、六reverse、panel策略组合、无异步ACK、原状态重读、已有值失败回滚、两次队列检查、分配NULL/错误/alias、投递失败及reply free、request free失败、不可逆已发布失败、重入、真实host fork和pthread竞争、counter/generation边界。`tests/test_display_control.py`另验原窗口和资产门拒绝。O2、ASan+UBSan与AArch64正常构建分开记账，普通导入/导出按实际ELF逐项审计。

动态source队列生命周期证明、实际launch工具接线、实际加载、原AP request/reply/free、页面推进与状态读回尚未VM执行；CP唯一owner的源码组合已在v5交付并单列host/cross证据。物理LCD/HDMI、connected/ready、scanout、帧与任何拍摄输出始终false。详见 [首版离线报告](../../../runtime/research/display-control-impl/2026-11-07_display-control-report.md)、[公共owner组合续报](../../../runtime/research/display-control-impl/2026-11-07_public-owner-integration-report.md) 与机器矩阵。
