# 原媒体事件缺少输入路由

2026-11-10。原MENU已经走到原layer0 `rep_boot_controller`，其MENU ON回调 `1bba7e4` 只有 `mov w0,1; ret`；它接收事件但不切页。原控制器 `+304/+308/+30c` 实际为 `{35b,4fd,31f}`，说明原 `23679e8` 保存了尚未兑现的请求。`23676e8` 对当前产品配置读取原 `9359a18/9359a38`，两者均0便返回false。不能靠再按MENU、写flag或调用factory解决。

**当前找到的具体数据流缺口是原媒体软件事件未进入输入inventory。** 正式 `input-config.c` 旧blob只有六条type2按键行。原 `MediaDetect` 正常通知会通过原AP callback产 `0c000003/4`，原InfraInput按同一type2表lookup，缺行直接丢弃；原 `SetEventKeyList` 的callback注册也依赖该lookup。旧配置不能承载原媒体流，原槽位挂载流程无法仅凭两条虚拟媒体描述启动。本轮尚未独立采到旧实例某一实际通知的接收/丢弃边沿，因此这里证明的是缺失路由和原拒绝分支，不能把它称作缺帧的充分原因。

原型/产品边界：本次只补输入路由，不合成媒体状态或ready，不宣称NoCard、虚拟SD、成片、物理ASIC、主页/MENU已通过。

## 原字节与原执行

固定 `appFw.so` SHA256 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`；`libObj.so` SHA256 `80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768`。

- 原 `3acf060` 的inout分支在 `3acf210..21c` 由record+4索引原表 `5079850`，前两项精确为 `0c000003/4`；`3acf22c` 读取真实通知+18的s8，0/1保持，其它转原UNKNOWN。`3acf238..24c` 构20B，真实调用 `3b183d8` 到 `807a0020`。没有由新provider生产该消息。
- 旧 `004555` 原RAM已独立读回：按原 `libObj+32ffd0` singleton→owner+28/+34，真实表地址 `555559b260`、count6，只含六键，确无 `0c000003/4`。同轮原AP媒体注册表有两条 `7f4d0001/2`、category0/1、callback ID1/2及各自真实notify qid；不是媒体配置本身为空。完整数据见该run的 `native-input-missing-media-census.json`，不写原RAM。
- 原 `libObj+d15c0` 对48B/type2库存作unsigned二分；`d34c8..3500` 调该函数，负index直接回接收循环。`d2324/d27a8` 注册列表也调用同一lookup。完整原窗口复用 `input-event-v38/config-contract/consumer-evidence.json`，独立review逐字节核同。
- 原AP静态注册项 `3c9920c/218` 是两组 `{physical,logical,condition}`，分别 `0300000c0300000cfeffff7f` 与 `0400000c0400000cfeffff7f`；按原字节保留物理/逻辑一致和condition `7ffffffe`。
- 原 `29b9bd4/29ba00c` 设置对应原 `1b3/1b4` 及真实时间，并提交原 `sequence_media_mount_slot1/slot2`；RTTI由原constructor的GOT→vptr→typeinfo解得。不能只因这里提交media sequence就把该API所有条件定义为“mount已经完成”。
- `012204` 的一组原MENU按下/释放实际产生 `0201000f/10`，原后继在释放时向layer0派发ON，原member目标 `1bba7e4` 返回1；上层派发返回0、原LCD仍未完成。硬件断点全部移除、debugger detached、owner1438106 QMP quit/rc0/无VM信号/已退出。原run失败结论不改。

## 最小修改

共享不可变blob扩为416B：16B type2头、8×48B行、16B结束。原六行完全逐字相同，仍路由同一个真实虚拟六键状态服务；最后两行只加keyCode `0c000003/4`，所有其它字为0，包括 `osalId=0`。

媒体行没有虚拟状态service。原 `GetPhyKeyStatus` 在无源时返回 `7fffffff`，只在原MediaDetect真实通知后由原Recv/Main/cache/registered callback更新。虚拟writer/224B snapshot仍六键，无法发媒体事件，不新增广播或异步ready。

调用覆盖：`input-config.c/.h` 的size/read/copy；input builder的精确blob/原注册项/receipt检查；bootstrap builder的416B前置；C host canary/全行/短capacity/重复读回；Python原绑定与错误queue污染拒绝；实际LD_PRELOAD的Backup size/read fixture。历史320B研究收据保留原值。新配置只有当前build实际接管后才用于原VM。

前一未变有效batch及input模块/blob/receipt先保全到 `runtime/research/native-media-routing-20261110/prechange/` 并逐文件SHA读回。原完整cpio保留，可复现旧六键VM，不把新receipt套给旧run。

## 验证分账

集中构建：`TMPDIR="$PWD/runtime/tmp" python3 -B tools/a7m5_batch.py build`。同一轮host、ASan/UBSan、AArch64/原kernel导出、newc逐载荷读回和整组pytest分别记录；没有因静态路由证明提升原AP状态。

独立复核：`runtime/research/native-media-routing-20261110/review.py` 使用两个worker，分别核原件/原表/八个生产指令pin/三个libObj窗口，以及编译后416B真实blob/原六行逐字相同/两媒体行无状态源/结束边界。不是第二份host配置生成器。

本批已完成普通O2与ASan/UBSan各34,765条断言，六键正常3,072次/额外5次消费、6,155个24B状态消息释放；两worker独立源/编译blob检查通过，blob SHA `487e8f2ad34311a601052c63784505be05ee97ed7f67339a5e34933db708ddd4`。构建中首17项均通过，随后外层600秒host时限中断了整组pytest，该失败另存 `batch-build-v1-timeout.json`，未记通过。`resume-tests.py` 复用这17项真实记录，重新核源/receipt/当前image及逐载荷newc摘要，把全部pytest模块分成两个无重叠worker组；结束后再次核身份才可发布最终batch收据。不重做未变编译，也不在原失败记录回填。脚本同步检查rc0。

原AP后续一次综合验收仍以真实LCD完成、原像素、主页/MENU输入与QMP正常关闭为准。原页面请求必须由正常原条件兑现。

## 首轮原AP消费与后继失败

新 `ap-batch-v79-20261110-020458` 原Backup reader实际返回416，保全RAM恢复唯一root `27e227000` 后读到原input singleton count8/完整两媒体路由；原媒体流程两标志1/1、两槽原状态word1/1。旧004555这些标志是0/0。此处可提升为新路由/原流程已消费，不能提升为完整mount、NoCard或LCD。

本轮新失败为原AppFw的784B更新先于MpApp fullsync，有限MP后端尚未bind便拒收并隔离，原caller在 `infra_wrapper_imaging_argo_rs_branch.cpp:3288` 断言。没有修改或跳过原错误；后继实现见 [MP-EARLY-UPDATE.md](MP-EARLY-UPDATE.md)。原owner2003437 QMP quit/rc0/无VM信号/已退出，原RAM SHA `a7f100a9c3b350e979c7c2b560a3df414705d188ddab1a252d1ee6be406582aa` 保留。

## 已撤回的推断和失败

`rep_boot` 类名本身不能认定当前启动完成与否；本次是原请求字段、callee门槛与实际消费共同定位。原 `6c1b8f0=5` 由 `feature_manager::update_product_model()` 写入，是产品型号索引；先前把它当模式拨盘的研究方向已撤回。没有改这个索引或把某个拨盘数值当ready。

被动probe v1握手失败，未发键且无断点；v2被动消费已观测但首帧失败；v3原串口标记丢字节，未到debugger；v4限定UART发送后记录完整原路径。共享 `Guest.run` 已在发送/超时失效后锁住不确定边界、拒下一命令，41项相关host/21subtests通过，旧失效run不回填。

## 清理

四份已结束probe `011126/011419/011740/012204` 的4GiB原RAM以原收据完整SHA核后原地稀疏化，实际回收 **11.543621GiB**。路径/设备/inode/长度/mtime/完整SHA保持，ctime变化明确留账；两worker的特权只读活引用检查和合成selfcheck均通过。见 `runtime/research/menu-probe-cleanup-20261110/summary.json`。没有删除RAM或日志，当前原资产、launch与其余机型不动。
