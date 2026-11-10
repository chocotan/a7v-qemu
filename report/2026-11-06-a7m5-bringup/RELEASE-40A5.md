# 40a5 的十五槽通知查询

2026-11-10。原 `024012` 已完成VDF041d真实u32写读与12B回复，0118原byte20=2实际保存/释放；原页面日志 `scr0039_boot→rep_boot→rep_shooting→scr7240_0001→scr0076_0001` 已出现。**仍无原LCD完成帧，不能把页面日志当成主页像素通过。** 新首阻塞为12B `0500a5402800008000000000`，destination90040193/source80020002；原栈 `3ab1818←3ab6cec←3a5dd50←39f3f10`，原send失败在imaging wrapper3288断言。原失败、RAM、QMP退出保留。

## 原函数实际做什么

固定原CP SHA `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99`。

- 原receiver `af73b00` 的 `af73c6a` 把同一owner `c634b24`、原body/source传给 `b6ee056`。该函数不读body或其中的payload0，不回ACK。
- `b6ee070` 传owner+194，`b6ee074` 调 `b6ecdfa`；后者真实遍历 **15** 项，每项stride14、首活动byte在传入对象+20。不是26项4037表，不是CAP表或MP active_capture。
- reducer初始化index0/priority0；只有实际active byte非0才调用owner提供的priority getter，严格大于旧priority才替换结果。全15项确知inactive时返回0，不调用任何priority getter。
- 原 `b6ee078..086` 检查selected<=12并与mask130c相交，即只选中2/3/8/9/12时才构12B内部通知调用 `af739a4`。selected0时直接返回，不写release mask、不发f000/完成消息。

因此不能用未知槽、单个活动计数为0、原constructor未写字段或任意fallback0证明此分支成立。

## 本机有限库存

现有 `virtual-ui-release-lock-accept-v1` 已声明新的虚拟request manager而非原物理CP对象。新增 **同一owner自持的15个活动byte、完整known mask7fff、15次实际初始化写/15次读回及查询计数**。该限定profile没有承接任何release槽激活API：虚拟未创建活动release槽是显式资源政策，不是从原机数据猜idle。库存与原音频/显示/MP/CAP identity、lease与原im actor共用现有guard；不是另建可随意清空的影子mask。

`40a5`只接受当前实际完整12B/type5/source80020002/payload0，读真实metadata、锁住pending、检查中断与actor/全部15槽两读。任一unknown/active/计数污染/身份或metadata错误都拒绝，不能落到默认index0。全inactive才按原reducer执行无通知分支，真实free外部原请求；不分配/发送reply、不修改request/suppress/effective、MP state/fullsync flag或resource_completed。

这不是物理Sony15槽或实际CP历史已恢复，也不提供完整idle/仲裁完成证明。未来接入任意激活API时，必须把它接到这份同一库存并恢复对应priority/notification分支；在此之前active一律拒绝。没有将未建成资源描述成已完成的CP资源。

## 检查

原receiver/handler/reducer的7个machine pins由正式CP builder在原全SHA后逐字核定。现有O2及ASan/UBSan新增真实malloc原request：成功只free一次、无alloc/queue/send/ACK、两读与counter、原mask/MP control保持；遍历15个active污染和15个unknown mask拒绝，补actor/source/unusedpayload/metadata/中断/overflow/借用者/重入/free失败及释放后中断。所有拒绝不伪造完成或解除quarantine。

完整变更通过O2/ASanUBSan/C90内核模块交叉构建（artifact `a4979b42aab541b16cfc5cede4ef88976a4362b87f66c6e2855a3d9079361ef9`），三项强内容preflight及两worker112项pytest/2subtests。v1/v2新测试把重入quarantine误期待为成功，原失败保留后修测试，不松guard；v3又发现selector完整release fresh-state快照未同步新字段，已补精确known/writes/readbacks且保持全struct对比，v4全过。

原 `ap-batch-v79-20261110-025712`（generation1794250578107748870）实际40a5 `seq97/rc0/request_owner4/reqfree0/published0/release_stage40`，原AP继续约5秒，下一新403e实际拒绝后原wrapper3288断言。没有ACK或原LCD首帧，主页/MENU仍false。owner2745868正常QMP quit/rc0/无VM信号且主核pid消失，原4GiB失败RAM及日志保留。机器分账 `runtime/research/native-media-routing-20261110/40a5-native-consumption.json`，下一合同见 [RELEASE-403E.md](RELEASE-403E.md)。已有 `024012` 原结果仍保持LCD完成0与原断言，不回填。
