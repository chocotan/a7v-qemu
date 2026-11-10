# 原 AP 更新先于 fullsync 到达

2026-11-10。新的原 `020458` 运行确认416B配置进入原Backup reader，原input singleton实际8行，含两条 `0c000003/4`；原媒体流程两标志从旧004555的0/0变为1/1、两槽+28/+98均1。**媒体路由已被原AP消费，但LCD仍未完成。** 读回来自原abort模块偏移推得load bias、原代码fingerprint与唯一页表root，不合成/proc maps，不写原RAM；见该run `abort-input-media-readback.json`。

本轮首个明确失败是原AppFw的784B更新先于原MpApp的8B fullsync。原回溯为 `3ab1818←3ab7760←3a5db50←39f3eec←37f75c4`，原 `infra_wrapper_imaging_argo_rs_branch.cpp:3288` 检查真实send非零后断言。日志31.242939的MP请求seq1为type0/header776/native784，source为实际allocator标记a5a5a5a5；旧服务此时尚未bind，`guard`拒绝并quarantine，随后原8B fullsync也被拒。不能把该失败解释成仍缺20a3或把晚到fullsync误记已完成。

原CP接受正常队列顺序的handler为 `afeb13c`。对非零model，先在 `afeb2e6..2fc` 复制消息到932009d2，随后 `afeb304/308` 读取原manager的participant；NULL直接返回。只有存在participant才到 `afeb31e` 检查fullsync flag，flag0才调用实际参与者。`b92d52e` 仅对19/24有动作。原CP完整源普查另有28个注册ID；**不能因本次显式稀疏profile没有注册它们，就宣称原物理CP也没有。**

## 有限模型的完整注册约定

沿已授权 `virtual-ui-sparse-models-v1` 的软件inventory：只注册原来就实际提供的7/10/11/12四个primary模型；完整64-ID known mask为 `ffffffffffffffff`，registered mask为 `1c80`。其它模型是本profile明确未注册的参与者，区别于物理absent和未解释的原CP初态。owned库存初始化后，guard每次从真实primary registry再计算mask并核同，同时核profile、owner、generation、实际资源与原资产；任一未知、漂移或伪注册高位均拒绝。

因此七条AP更新16/20/21/22/25/26/27在这个inventory中走已证NULL分支。更新仍逐条真实分配OSAL消息、复制完整payload/source/length、独立读回、有界932009d2消费者返回、真实free，最后真实释放外部request。不是忽略所有包或回成功。默认source inventory不使用该约定；19/24、字段域、尺寸、来源和actor等原严格拒绝保持。

第一笔合法原更新可以按同一完整actor绑定既有真实资源，初始化自持sparse库存及真实无帧source，control只初始化为已明确约定的INIT1/flag0。成功更新保持这两个值，**不设置fullsync flag、不改成WAIT_FINAL_SCREEN、不产生AP reply**。只有稍后原8B fullsync事务才执行真实op3和快照发布，把1/0推进4/1。host新增“先两笔更新且无reply/queue/send、状态保持1/0，再真实fullsync”闭环，以及known/registered/profile/state/flag污染拒绝；原后同步更新和所有分配/别名/free/中断失败测试继续执行。

## 原证据与状态

- 原 `020458`：原owner2003437正常QMP quit/rc0/无VM信号/已消失；原断言、原4GiB RAM(SHA `a7f100a9c3b350e979c7c2b560a3df414705d188ddab1a252d1ee6be406582aa`)及原LCD保留。
- 旧媒体修复集中构建前17项已过，原完整pytest外层600秒超时保持失败。对相同source/receipt/image/36份载荷前后重核，两个worker覆盖全部32模块，分别102/332测试、21/11subtests，合计434/32通过。该通过属于修改早期MP合同**之前**，不套给本次新源码。
- 新MP变更只触及 `cp-capid/mp.c/mp_state.h/device.c`、对应MP更新host测试和API说明；更改前原件、源码、ko及收据保存在 `native-media-routing-20261110/pre-early-mp/`。原AP、断言、fullsync生产者和原LCD完成判据不改。
- 新MP host/cross/native结果尚待后继收据，原主页/MENU/真实LCD保持false，不能把“路由消费”升级为相机UI恢复。
