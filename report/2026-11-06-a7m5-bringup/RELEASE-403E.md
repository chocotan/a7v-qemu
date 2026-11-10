# 403e 六项复位与原16B阶段回复

2026-11-10。前轮 `025712` 已真实消费40a5无通知查询，继续约5秒后，原AP发送12B `05003e4030000080010f0100` destination90040193/source80020002；后端尚未承接403e，原send失败并在 `infra_wrapper_imaging_argo_rs_branch.cpp:3288` 断言。原帧完成0，原失败RAM和正常QMP退出不回填。

## 原合同

固定CP SHA `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99`。

- 同一receiver `af73b00` 的TBH403e项落在 `af73c50→b6ed5a8`。原handler读取cookie+4，**不把payload当ready值**；source80020002时置owner+386的AP优先latch，其它source受latch控制，不在本次支持范围。
- 原handler依次构40de内部命令，把逻辑control **0/4/1/6/7/8** 的requested值置0。原 `b6ed696` 的mask15d分支承接0/4/6/8，以 `af734d4` 查原control并更新+4；1/7走owner+194的两组requested控制。requested已为0时直接返回，没有额外notify或伪ready。
- 原 `b6ed656` 调 `b6f0d8c`，真实分配 **16B**，type1/command403e/cookie/+8=f000/**+12=ffffffff常量**。`ffffffff`为原 `MOV #-1; STR +c`，不是本机资源表计算出的idle mask。
- **回复在后续仲裁tail之前**。原 `b6ed65c..666` 置owner+388，最后跳 `b6ed7b6`；当原owner+37c==1时构内部D013并清状态。没有足够原实际消费者证据时，不能把这个tail叫完成，更不能发猜测的D013/2026/2056通知。

原窗口保留在 `runtime/research/native-media-routing-20261110/CP403e-*.asm`；builder再核receiver/handler/16B构造machine pins。

## 本机实现与边界

沿用相同 `virtual-ui-release-lock-accept-v1` owner，新增六个实际volatile u32 requested控制，逐一初始化0/读回、known3f。它们是新虚拟资源的明确初态，**不是原CP构造或历史已恢复**。只承接本轮精确12B/type5/403e/source80020002/payload010f0100，任意其它形状仍拒绝。

原actor/lease、MP/音频/显示identity、CAP双读、无producer/borrower、15槽known7fff且全部inactive、六项known/初始化证据齐才允许事务。事务先逐项写0并读回，再记录AP priority/reset issued/cookie，构原16B阶段reply入真实原AP队列，最后真实free外部request。沿用共享checkpoint/metadata/alias/中断/queue/rollback逻辑；发布前错误恢复全state，已经入原AP队列后失败则保留真实状态和quarantine，不能伪撤回回复。

`reset_tail_pending=1`与已保存cookie、六项controls归同owner。**resource_completed=0、原CP/RTOS执行=false、旧cold deferred403e消费=false**。这是六项requested复位和原协议阶段通知，不是无工作ACK，不把后续仲裁或旧cold队列标完成。真实15槽活动或未知仍拒绝；需要活动control/尾部事件时必须接到这份资源状态，不另造影子idle。

## 验证

host正例用真实分配request/16B reply，预先把六项改为非零，调用后六项实际归零；两次cookie/计数递增，原队列的reply逐字核同并实际接收free，mask/resource完成不变。负例覆盖六个unknown、active/unknown15槽、初始化污染、overflow、wrong payload/actor、send/allocate/alias/size、requestfree失败。该轮O2/ASanUBSan/MP组合及C90内核构建均通过，artifact `0d01366f58a46cfcc6ad154f76a72a557ab7f1650942a4189a38277b574b50ac`。原 `ap-batch-v79-20261110-030733`（generation1794251192432449463）实际seq119 `403e/rc0/published1/request_owner4/reqfree0`，同TID548紧接发seq120 `4147` 和seq121 `403d on0`，证明已越过原403e同步wrapper；原console无assert/exception monitor。首帧仍90秒超时，不能把原协议阶段通过提升LCD/主页/MENU；owner2808184正常QMP quit/rc0/无VM信号且主核消失，原4GiB RAM SHA `15dd4fd1241d0f1dfe4e37f21861e0713cf26d93f2bae7d7be1b640ed5773db9`保留。机器分账 `403e-native-consumption.json`。

最新离线RAM唯一页表root20b31e000，Common单调FP链已回37f753c队列等待；App/MP正常等待消息。由原1955a84保存的X24读回draw-call counter4172，原1955bac每次1954e50后才递增，**已实际进入原重绘体，不能继续说未走绘制循环**。WidgetSystem有8个原Layer、启用树61节点；原GraphicsEngine dirty-valid0，GPE提交/完成仍0、VDT callback0。下一沿原notifyDraw树/可见性/dirty形成追查，不补flag或更改timer/原assert。初次尝试解释stack+88为GOT page遇unmapped拒绝已明确保存；只采信原prologue验证的savedX24及另一实际GOT+268→6ccf438，不把未初始化local当指针。

