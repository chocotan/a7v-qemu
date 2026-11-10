# UPM ui-only 虚拟电池服务

本目录是运行代码的唯一维护位置。`runtime/research/upm-bootstrap/battery_contract.c/.h` 保留为历史，不再同步维护；原26窗口与合同直接引用该目录，本轮不重做。这里只提供显式 **stable external-mains 功能模型的逻辑电池**，使原 AP 可按原 OSAL 合同构造订阅、GET、REMOVE、READ-NOTIFY。无物理电池/供电检测、Backup/NVRAM、CP、APO、关机或拍摄能力。

`GUI=false`、`power_hw=false`。v32及后继实际加载模块，原AP的16B ADD订阅被保存、rc0且无伪首通知；这只闭合订阅构造。原GET/通知/接收者free尚未完整验收，host与构建不提升这些项目。当前主线见 [UI-BOOTSTRAP.md](../../../report/2026-11-06-a7m5-bringup/UI-BOOTSTRAP.md)。

## 构建及主会话接线

从项目根执行：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/upm/build.py
```

输出唯一落在 `runtime/research/upm-build/`。脚本复制现有3.5MiB prepared树到该目录，再只构建外部模块；不执行 prepare/config/完整 kernel build，不写共享 bootstrap prepared树。所有原件固定SHA、全部UND的 ordinary/GPL export类别和namespace、vermagic、module/actor字段ABI均检查；引用原 Proprietary `osal_uipc` 后预期继承taint，因此 **全部 UND 必须是普通export**，不修改license/export/loader。

模块是 `runtime/research/upm-build/module/a7m5_upm_memory.ko`。原 `upm.ko` 仍不加载。以下仅为父会话的 guest 接线示例，本轮没有执行；电量和阈值须由主会话明确选择：

```sh
insmod /tmp/a7m5_upm_memory.ko ui_memory_only=1 level=100 lower=20 upper=30
cat /dev/a7m5-upm-state
```

例中的100、20、30是显式功能输入，没有 Sony 默认或实测物理值含义。四个参数均为只读；`level/lower/upper` 默认-1使未配置的加载拒绝。必须满足 `0<=lower<=upper<=100`、`0<=level<=100`。DT model须以原长度/终止字节精确匹配 `A7M5 isolated QEMU bring-up`，仅prefix相同也拒绝。

模块 init真实查询原queue `0x80924222`；已有 queued消息或sync consumer则拒绝，随后真实调用 `osal_reg_sync_msg_queue_cb(qid,&handle,consume,&battery)`。这里是**四参注册API、二参void callback(body,context)**；同步输入由原 AP send16最终free，模块不free借用输入。内核原字节确认高tag8可走本机路径、bit15=0、低16位查queue；仍向所有原API传完整 `0x80924222`。

诊断节点独立、只读、允许多个读者，不抢单fd，也不参与owner绑定。它显示实际records/capacity、level/上下阈值、当前计算status/迟滞status、owner tgid、请求/GET/拒绝/通知计数、pending/in_flight/native_retained、注册/隔离状态和最后原queue状态。`queued_notifications`只表示发送API接受，不提升为原 AP/原LCD接收。

## 支持的原消息

均为 **16B little-endian** body，source必须是header中的 `0x80920021`，selector仅支持本次已证0、bkid仅支持 `0x00920013`。原 `upm_c3p_msg_async` 在 `.text+0x13428` 明确长度16；**Kikilog的12B不适用于UPM**。

| command | 输入四个u32 | 实际效果 |
|---|---|---|
| ADD `920118` | command,0,920013,80920021 | 保存一个真实订阅、actor scalar身份，初始迟滞status=1；无伪首通知 |
| GET `920111` | command,0,920013,0 | 同一owner/同一state的电量与阈值计算；+4业务rc、+12判定status；不发送 |
| REMOVE `920119` | command,0,920013,80920021 | 同一owner真实移除订阅；无native buffer时允许显式取消尚未发送的pending；in-flight或native buffer未释放时拒绝 |
| READ-NOTIFY `920112/113` | command,0,920013,0 | 计算与GET相同的status，仅相对订阅迟滞状态改变时生成16B通知，或在同command有效窗口重试原pending |

成功有状态操作才写业务rc0。重复ADD按原module行为返回 `-1018`，订阅数量/owner/generation不变（重复请求不重复插入）；容量1，未证bkid/selector拒绝。GET须先有本slice的ADD及owner，未绑定GET拒绝；此限制比原完整服务的临时GET更窄。

status2/3使用原迟滞：前次1/2时 `level<lower ? 3 : 2`，前次3时 `level<upper ? 3 : 2`。GET不修改历史；有效READ-NOTIFY观察到变化时更新历史并保存pending。第一次显式READ-NOTIFY可把1变为2/3；ADD自己不做此事。重复READ-NOTIFY状态未变则仅返回实际状态，不再分配/发包。比原112/113无条件发包的行为更窄，这是本次用户要求的变化通知策略，不宣称字节一致重建。

`0x920114` **明确返回-EOPNOTSUPP**，诊断保留其原目的qid `0x80924224`；不转为4222、不占4224、不人工补112请求。其他未知command、尺寸/source/arg2/actor错误均拒绝，日志保留 `size/source/tgid/raw前16B/rc`（长body只记录前16B并注明真实size，不解析其余字节）。异常尺寸至少8B时只写已有+4业务错误字段，不读取完整16B；更短无法放业务错误，原size和拒绝rc留日志，不伪造可用回复。

## 通知、失败与owner窗口

发送仅在刚收到的同一actor有效READ-NOTIFY同步调用窗口中进行；没有后台线程、timer、缓存qid回放或自发电量变化。actor沿用Kikilog v2的live current/group_leader scalar策略：tgid、leader start_time/start_boottime、leader/mm整数cookie；从不解引用旧对象，不持有mm/task引用，不引入GPL-only依赖。

**native qid owner/generation pin仍未知**。本地 `generation` /通知 `token`只保护本服务事务，不是原queue lease。发送前真实stat要求 queued=0、async callback数=1、sync callback数=1；broadcast字段仅接受原布尔范围0/1，记录实际值。该检查也不构成owner pin；只允许当前验证请求窗口，所有更广异步能力未实现。非当前actor、fork/exec标识变化、kernel线程输入拒绝。读取诊断不获取发送权限。

实际通知为：

```text
qid=80924222 source=80920021
body={actual command 920112/113, selector=0, bkid=920013, computed status}
```

发送路径与host失败测试共用 `delivery.c`：

- 真正 `osal_valloc_msg_wait(qid,&body,16,0)`，copy16，真正 `osal_set_msg_src`，真正 `osal_snd_msg`。
- 成功把buffer所有权交原异步接收者；原 AP filter最后free16B。模块不得成功后再次free。
- alloc/send失败保留pending数据；send失败原free成功则无buffer遗留，原owner下一同command有效窗口可重试。
- free也失败则保存**实际buffer指针**和owner，禁止REMOVE/更新/停止，下一原owner同command窗口先释放该指针，成功后才再分配；没有丢指针、假free或第二份泄漏buffer。
- 无consumer/错误queue形态不分配，pending仍可读。没有自动重试到任意队列。
- native send前不持有state mutex：原 AP通知内同步GET能重新进入同一state。通知in-flight期间REMOVE/模型修改/另一通知拒绝，GET允许；完成后才清pending。host transport测试执行了这种嵌套GET。

内核参数在load后固定；`bc_change_level`仅是host核心的显式owner控制函数，不作为kernel sysfs/ioctl/114入口，也不自动发送。任何未来在线更新接口都须重新审查其owner窗口；本模块没有该接口。

## 停止与资源归属

本服务保存自己的sync注册handle，和原AP本地32B对象/其异步注册handle分开。注册期间持module ref。正常原AP REMOVE后，可用标准参数停止，再rmmod：

```sh
# Only after original AP REMOVE has actually completed:
echo 1 > /sys/module/a7m5_upm_memory/parameters/stop
rmmod a7m5_upm_memory
```

`stop`拒绝live订阅、pending/in-flight、实际retained buffer；未收到REMOVE不强制清owner。真实注销handle后等待活动callback归零才释放module ref。注销失败隔离并保留ref，不允许通过rmmod装作清理成功；诊断仍可读。AP异常退出后的管理清理/未知owner代次回收未实现，须保留失败状态交主会话处理。官方kernel `free_module` 先拆除parameter sysfs再释放module text，stop setter返回前其sysfs active生命周期阻止代码释放。

## 适用验证与未验收项

`tests/upm/test_service.c`覆盖ADD重复/容量、GET、迟滞边界、误长度/source/参数、未知114、REMOVE、actor标识、实际fork/thread、嵌套GET、无consumer、alloc/send/free失败和重试后 outstanding=0。O2和ASan/UBSan各运行一次，19,998迟滞组合/配置；测试receiver的free只是host所有权模型，不是原 AP已消费证据。

`build.py`输出包括：`host-receipt.json`、`native-abi.json`、`actor-abi.json`、`export-class-audit.json`、`shared-prepared-integrity.json`、`build-receipt.json`。原历史核心SHA和权威移交记录在 `handoff.json`。构建失败原日志按序号保留，不能回填为guest成功。

未运行VM、未加载模块、未验证原ADD/GET/callback/free/原LCD。原UPM硬件init、mains状态广播、在线电量更新、114路由、多电池、多订阅、原C接口参数顺序和完整Backup记录仍不实现。本轮交付供主会话单独实跑首slice。

## 追加的原 UPM 同步通道（2026-11-08，v70–v74）

原 `upm.ko` 还注册了多个同步队列。启动序列逐步用到，本机只在**显式虚拟**意义上补齐，全部由原 handler 字节定合同：

| qid | 原注册处 / handler | 本机模型 |
|---|---|---|
| `0x809243d8` | `k_upm_init_battery` → `.text+0x22250` | 72B 因子存储：`0x920111/112/113` GET/SET/SET_EX，按 `body[28]` 选槽，回写命令字；`0x92011c` 拒绝。记录内容只来自 AP 自身写入，初始全零。 |
| `0x80924223` | `k_upm_init_tsk_heat` → `.text+0x1e640` | 8B 热表通道：`0x920112` GET_ALL、`0x920111` 单项、`0x920113` 设置；表为虚拟零值。**原 handler 还会回发 9 条 16B 异步通知，本机不发**。 |
| `0x809245dc` | `k_upm_res_env_heat_check` → `.text+0xc480` | 12B `0x920112` 等：只回同步结果，**原 8B 异步数据通知不发**。 |
| `0x80924220` | `k_upm_init_mss` → `.text+0x22d8` | 16B `0x920202` 等：只回同步结果，原异步数据不发。 |

要点：这批同步请求对原 AP 的步骤**只消费 transport 结果**，业务 payload 在 body 里由调用者决定是否读；因此“注册队列 + 回 0”就能让步骤前进，但**不能**把本机虚拟值当成原厂值。未实现的通道继续拒绝，`stop=1` 按 电池→43d8→4223→45dc→4220 顺序摘除。
