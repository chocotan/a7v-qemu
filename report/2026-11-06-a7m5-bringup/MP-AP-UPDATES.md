# 原AP 784B模型更新的有界CP接收

2026-11-09。原 `233727` 完成29笔display控制、0拒绝、无新assert，但没有LCD首帧。第一笔8B MP fullsync实际成功；从第2笔开始，原AppFw持续发送qid929009cf/type0/total784，旧服务只收8B fullsync，首次BAD使独立MP状态quarantine，后继约50Hz持续拒绝并扰动串口。当前不能只凭刷屏就认定它是缺首帧的充分根因。

离线原线程已核：Common回到队列空闲，AppFw原 `19557bc←1955ad8←1955d20←1953800` 在OSAL接收，MpApplication原 `1918c←11008` 也在原接收。两个grm线程在等待软件任务。旧Crypt持锁未重现，原EE缓存仍1。

## 原包与生命周期证据

最新日志中的某个784B指针在RAM保全时已被原caller释放/复用，直接读失败已留 `MP784-pointer-read-refusal.json`，不能当作原包。按原OSAL长度元数据与header扫描RAM只得到三候选，其中两份为pool形状，只有一份完整逐record到784；另一份中途超extent，保留而不冒称完整。候选内容为以下顺序：

| model | payload bytes | 固定原CP尺寸gate |
| --- | ---: | --- |
| 16 | 628 | b91c77c |
| 20 | 20 | b924ed2 |
| 21 | 16 | b92027c |
| 22 | 24 | b927740 |
| 25 | 12 | b92a0b8 |
| 26 | 4 | b9289dc |
| 27 | 16 | b91f3e4 |

原header为 `{type0,declared776}`，真实OSAL allocation为 **784B**；776为七条record的总长度，不含本包8B头。先前按保全样本把header也当作784导致首版native严格拒绝，已由 `20261110-001658/first-MP-update.bin` 的原首包完整日志纠正。这个双长度不能合并。source元数据实际为allocator保留值a5a5a5a5；不把它命名成Sony业务队列。CP原handler对这个generic other-source分支不依赖具体source值；本有限模型仍只接受已观察的精确source、同完整im owner/代次、真实原metadata长度、精确7项顺序/尺寸、header776及native784，两种边界独立检查，拒绝其它消息。

原CP镜像SHA固定 `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99`。原handler沿用 `v42-boot-remaining/cp_full_sync_and_other_source_dispatch.asm`，不重做fullsync研究：

1. `afeb2d8..2de` 读type/total，type0从body+8递归逐record。
2. 每个非零ID<=63在 `afeb2e6..2fc` copy-send到 `932009d2`，source=`929009cf`，长度payload+8。
3. `afeb31e..32e` 仅在原fullsync分流flag为0时调用模型participant。当前同实例由首次fullsync真实写flag1，因此本分支明确跳过participant。
4. `b92d48a` 是真实932009d2 receiver。source核929009cf后，非0model走 `b92d52e(model,payload)`。
5. `b92d53c..584` 只对model19或24执行五输出处理，其它ID直接return。上述七项均不匹配，业务无额外动作；返回后原receiver free其消息。

完整新receiver、尺寸gate、原bytes/SHA在 `runtime/research/ee-cap-notify/mp-update/`。这是已闭合的具体无动作分支，不是“未知业务所以ACK”。不扩大到model19/24或flag0，不称物理CP/RTOS已执行。

## 实现与失败语义

沿用sole public owner、同CP/MP actor/lease、实际kernel state_lock与独立MP状态。收到精确包后复制到heap中的接收账本、再逐项分配真实OSAL消息、完整复制该record、set source/metadata长度/读回校验，交同锁下的显式内部receiver，按上面确切分支返回并真实free。七条全部处理才free外部request、记录committed；不发AP reply、不补ready/event、不改变CP Normal2/final-screen，也不更新未被原flag允许的participant。

每条内部allocation以真实qid932009d2释放。中途失败保留已经消费条数；未可靠取得的别名allocation不得free，记UNCERTAIN；实际free失败也记UNCERTAIN，不重试或回滚已经消费的消息。registry/control内容在整个成功过程中保持原值，不能把诊断接收副本当第二份可被业务读取的model authority。

host覆盖7项真heap分配/复制/来源/读回/释放，精确source/length/record域，三种完全不同的opaque payload，外部requestfree，registry/control逐字节不变，以及中途分配、释放、metadata、alias、owner、flag和interruption失败。范围只限原已证忽略分支；完整bidirectional MP业务和物理CP仍未实现。

首次真实MENU诊断 `235026` 在key owner ready前串口超时，没有发送按键，不算MENU结果；owner680159 QMP0/无VMsignals。原失败保留，不能只根据诊断名字称输入消费。新修复同时将成功的50Hz update日志限制为前两笔/每256笔和完整计数读回，所有初次错误仍保留。

集中host普通/ASanUBSan及原内核编译、18条batch命令和430pytest/30subtests通过；**第一轮 `235923` 原更新仍在前置拒绝，update_received=0，不能认领native更新消费**。原完整actor/lease/flag1/state4由主从RAM复核相同，见该run的 `CP-MP-state-location.json` / `MP-owned-state.bin`。module状态跨多个非连续物理页，首次把module状态当连续物理内存的读法被拒绝并保留；恢复kernel页表root `200a19000` 后逐页读取，原owner/代次完全匹配。heap MP对象按真实allocation读取，不将无效module读结果当产品状态。

为定位拒绝增加仅首包的784B原样保留及framing/guard/metadata阶段字段，未放宽判据。该诊断轮 `20261110-000932` 在到达更新前被另一原显示设置013a拒绝，没取得包不能冒称零包有证据。原 `3a7434c` 允许full slope byte并将device0/1/other编码为selector2/1/0，旧接收器只收slope0/selector1太窄；源和host已补齐768组合，其它header/length与超域selector仍拒绝。新轮正在运行。

离线显示运输stats全部0、attached1/mode2，原VDT callback/owner0；原GUI manager/framebuffer已实际存在，故缺口是原proxy初始化/绘制触发，并非运输已处理后漏完成。映射解析先误选同ELF的只读身份映射，原拒绝保留；最终按PT_LOAD executable/file-offset解出实际装载base，见233727的 `display-transport-offline.json`。不凭MP刷屏与缺帧的日志相邻断言因果。

最新 `20261110-001658` 已完整取得13段首包、按原metadata独立读回784B，7条记录恰好到784。guard/metadata尚未执行时preflight=-1024，精确定位为头字段的错误假设；未放宽actor/代次/flag/extent检查。已修header776/native784两种边界，并在既有MP host程序中增加实际原包回放入口，已分普通与ASan/UBSan实际回放原captured文件，两配置均 `CP_MP_CAPTURED_UPDATE_HOST_PASS`。新18条集中构建与430pytest/30subtests通过。`original-AP-sender-candidates.json` 的有界MOVK9290/邻近9cf搜索未命中，不把负搜索当成无原producer。

`ap-batch-v79-20261110-002317` 原生消费已过：保留的最后采样点received=committed=3840、copied_records=consumer_returns=26880、request/internal owner均FREED、metadata/readback0，七条内部消息/包的真实allocation与free均完成，不发AP reply。原CP state4、Normal2和final_screen仍false。首帧仍超时；owner1073569正常QMP quit/rc0/无VMsignals，`MP-update-native-slice.json` 独立核收。修复MP后仍缺LCD，故不得将先前刷屏称为缺帧的充分根因。原GUI manager及framebuffer已存在，原VDT callback/owner仍需初始化及实际proxy绘制；下一受限MENU输入诊断按同一未变构建独立记账。

原LCD/主页/MENU仍false。
