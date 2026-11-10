# 候选 boot-factor 只读数据服务

实现隔离本机 UI 的显式、不可变 40B 启动记录服务，版本为 `boot-factor-ui-memory-v1`，模块实现v2。v35已实际注册原队列、向原 AP 返回完整记录，并看到原model32从fallback变为本轮投影的两次真实读回；见 [boot-factor-consumed.json](../../../validation/boot-factor-consumed.json)。没有默认记录；九字由 `source/bootstrap/cold-ui-boot.json` 明确配置并绑定实际run。`GUI/power_hw/physical_record=false`，原free返回尚未直接观测。

## 构建与测试

在仓库根目录运行：

```bash
PYTHONDONTWRITEBYTECODE=1 python3 source/services/boot-factor/build.py
```

只写 `runtime/research/boot-factor-build/`，复用并复制已有 3.5MiB prepared 小树，不运行 prepare/完整 kernel build。执行本目录核心的 O2 与 O2+ASan/UBSan 两种 host 测试，并构建 `module/a7m5_boot_factor.ko`。校验原 `osal_uipc.ko` SHA、现有 actor/native ABI、全部 UND 的 ordinary export 属性和空 namespace、module init/exit 布局、vermagic，以及共享 prepared 和两条历史证据目录的全文件/符号链接摘要。不加载原 `upm.ko`，不修改 Bank/CP/固件原件。

`tests/boot-factor/test_service.c` 的九字只是合成域测试向量，刻意不是 cold 部署配置；不得把它拿去启动 AP。测试执行实际 pthread/fork；exec/mm 替换、leader 替换及 pid 重用的身份变化是标量模型，原内核回调与 unregister 未执行。旧 91 cases/全部原窗口不重跑。

## 接入前置与参数

模块仅接受原 DT model 的完整含 NUL 字节串 `A7M5 isolated QEMU bring-up`。必须同时显式提供：

| 参数 | 合同 |
|---|---|
| `ui_memory_only=1` | 其他值或缺失均拒绝 |
| `model_tag=boot-factor-ui-memory-v1` | 明确版本；缺失/其他版本拒绝 |
| `record_words` | **恰好九个**逗号分隔 u32；缺失/少于/多于九个拒绝 |

这里不提供 insmod 配方或 cold 数组，以免替主会话选择未获证的业务值。`record_words` 用原 kernel `uint` 参数解析器 `kstrtouint` 验证溢出，不将大整数先截断；全部参数权限 0400，成功初始化后无改记录接口，核心重复初始化也拒绝。记录 SHA-256 覆盖九字的 **36B 小端 wire bytes**，不是文本、不是带 command 的 40B。

每字与实际转换域如下。域内只表示原转换可接受，不能证明物理枚举名称/实际启动事实：

| body offset / 参数序号 | 名称与域 |
|---|---|
| +4 / 0 | boot key：0..13、16..28、ffffffff；raw2 原名 PowerButton |
| +8 / 1 | boot type：1、2、4、8、ffffffff；cold 数字归属尚未物理验证 |
| +12 / 2 | eecap：1..4；原 model 减一 |
| +16 / 3 | key_level：完整 u32 透传；原诊断名已证，物理位/极性未知 |
| +20 / 4 | BIS：1 或 2；原 model 减一 |
| +24 / 5 | attr：0 或 1；原数值名称未知 |
| +28 / 6 | NTSC/PAL selector：0 或 1；原 item4532 为 1-raw，数字名称未知 |
| +32 / 7 | boot_after_apo：0 或 1 |
| +36 / 8 | ext_mode：0..2；完整原名称未知 |

## 查询、owner 与错误

init 真实 `osal_stat_msgq(0x80924127)`；queued、async/sync consumer须为0，broadcast配置允许原布尔0/1，才调用原四参 `osal_reg_sync_msg_queue_cb(qid,&handle,consume,&boot_record)`。不抢占已有服务。原注册 API 自身的占用检查仍保留，先 stat 不是跨调用的原生 lease。

二参 `void consume(body,context)` 只接受当前 active 实例、实际 size=40、source=`a5a5a5a5`、command=`00920111` 和有效用户 actor。余 36B 只做原样诊断保存，不解析成参数；早期 LibInfraAccessLog/LibJiritsu/libObj/Avbbc 与后期 AppFw 均不按库名、线程名或“AppFw 已启动”白名单区分。第一个真实合法 GET 绑定当前 TGID + live group-leader 的 start_time/start_boottime + leader/mm 整数 cookie，允许 im 同 TGID/mm 内不同线程。不同进程、fork、exec/mm 或 leader/起始时间替换拒绝；过期 cookie 永不解引用。首请求前只有 DT/profile/source 守卫，不声称具备尚未建立的 caller 身份认证。

合法请求完整拷回 `command + 九字`，同一实例前后所有合法 caller 得到相同记录。同步 body 始终借用，原 caller 随原流程 free；服务不存 body 指针、不 alloc/free messagebuffer、不发消息或通知，因此不依赖异步 qid pin。`native_qid_pin_verified=0` 保留。

错误明确返回 core errno 并记录原 raw；错误 body 一字节也不改。`920113` 涉及原副作用，返回 `-EOPNOTSUPP`。**body+4 是 boot key，绝不能用作 error。** native callback 是 void，拒绝时不能向 `osal_snd_sync_msg` 传 transport error，所以会增加 `transport_unable_to_reject`，日志标 `business_accepted=0`；不称正常 reply 或业务成功，也不造 sentinel/poison/假合法回复。这意味着违规原 caller 在 transport 返回0后仍可能消费其未改的 poison 并触发原 assert；该风险只能由接入前的真实调用合同核对控制，不能伪造业务 error 槽隐藏。

## 诊断与正常停止

只读 `/dev/a7m5-boot-factor`（0400）包含九字 hex/SHA-256、完整40B hex、key_level、请求/GET/拒绝计数、绑定 owner 的全部标量身份、最后 source/qid/command/size/raw/rc、注册及 live callback 状态、transport 无法拒绝计数，以及 GUI/power_hw/physical_record/物理枚举/位语义未验证标签。无 write/ioctl 动态改值 API。

验证原业务已不再发请求后，管理侧向 `/sys/module/a7m5_boot_factor/parameters/stop` 写 `1`。已有 live callback 时返回 `-EBUSY`，不清 owner 或状态。先阻止新业务接受，再用自己的 handle 真实 unregister；原 native unregister 等待借用回调归还（本轮仅补核两个有界窗口，见 build 目录 `unregister-evidence.json`），之后还要模块自己的 callback 计数归零。全部成功才清 handle 并释放额外 module ref，随后才可正常 rmmod。unregister 失败则 quarantine、保留 handle/ref/诊断，拒绝强行重试或假装释放。服务本身没有 send/allocated/retained 资源。

## v34 加载拒绝及配置修正

v34 的原候选模块在AP启动前返回 `-EBUSY`，原run与候选构建保留于 `runtime/research/boot-factor-build-v1-history/`。后续原指令证明 status第三字是broadcast配置：低16位4000..5fff创建时为1，不代表consumer。v2只修正配置/占用混淆：继续拒绝任意 queued/async/sync、broadcast>1及原注册失败，不清配置、不抢consumer。五个init出口及原始16B status日志用于下一运行核实；v34具体出口未动态采到，不回填。

## 来源与交付边界

- [sequence-first-fatal/recovered.md](../../../runtime/research/sequence-first-fatal/recovered.md)：原 `3b1cf58` alloc40/command/sync/free，失败19对应 OSAL -1020；原920111 callback无业务 rc 槽。
- [boot-record-contract/recovered.md](../../../runtime/research/boot-record-contract/recovered.md)：九字域、原 setup/cache 复制与未知数值含义。
- [boot-record-contract/next/recovered.md](../../../runtime/research/boot-record-contract/next/recovered.md)：key_level 诊断名与有限原 UI 消费边界。
- domain projection 从固定 SHA `0c238ff3…790e33c` 的历史小 C 有界移交至 `core.c`，不再在历史目录维护另一份服务；本次不改原调查文件。
- native ABI 直接复用 `../kikilog/native_abi.h`；actor 用原 live group-leader 标量模式，交叉 probe 与既有 offsets 比对。

v35实际queue status=`{0,0,1,0}`、注册成功、同im多线程GET被接受，原AppFw同步返回0。原model双读从`{27,4,0,...}`变为`{2,0,1,0,...}`；随后在原MPR初始化出现独立断言，未产生LCD完成提交。v34真实-EBUSY出口未采到，不以v35回填旧run。
