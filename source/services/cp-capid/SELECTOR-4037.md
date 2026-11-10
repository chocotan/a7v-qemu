# 4037 selector 0x12：有限本地参数事务

v60实际请求：`90040193 / type5 / cmd4037 / 16B`，source80020002，完整原包 `050037400a00008012000000ffffffff`。原AP producer `3ab72a8`，x4/x5回复输出均0；kernel保存包与EM producer栈完整核同。不要把它当403d的mask命令，也不生成f000 reply。

原M5 receiver af73b00的TBH项index1转到handler b6eda02。请求+4是完整u32 token；本次为8000000a。+8是selector12，+c的ffffffff未被leaf读取，保持opaque，不能替换0。正常原receiver在handler/tail后释放request，无4037业务reply。

## 原字段与辅助操作

原三个直接helper没有分配、free、遍历或其它调用：

- `b6eccc0(owner,selector)`：读 `owner+58+12*i` 的一个flag byte。
- `b6eccce(owner,selector,0)`：只清该byte，不改token或其它字节。
- `b6ecd08(owner,selector,token)`：完整写 `owner+5c+12*i` 的u32 token。

相邻扫描器覆盖26槽0..25，步长12；index26会越到独立字段，不能在本地槽模型中准入。`selector12`的原flag/token/secondary byte分别为owner+130/+134/+138；secondary byte及hole含义未知。直接constructor不初始化槽区，不能用rawBSS推live初值。

主已核helper 9原窗／70指令及原CP SHA，tail 834B／319指令／83锚点和独立objdump；见 `runtime/research/cp-4037-helpers/` 与 `cp-4037/`。

## 事件和后继边界

原selector12旧flag非零时还会检查原global byte `c78fcd2==1`；两者成立才分配并提交独立320B消息到832c0a0d，source90040193，仅首u32明确为0002000d，其它316B没有本窗初始化保证。这不是4037 reply，也不是AP等待的回复。

后继原调用含still arbitration、maintenance和lifecycle；它们读取已绑定owner、flags、priority callbacks、已选AE/AF/BW、共享release masks、release slots及pending descriptor。物理状态和下游consumer尚未恢复。原tail无业务reply不等于这些阶段全部完成。

## 有限功能实现边界

候选CPv15默认 `selector_profile=disabled`；显式 `virtual-ui-selector4037-v1` 要求现有release/no-frame MP和display功能profile。它是**新本机逻辑selector资源**，只描述selector12的flag和token，不复制原owner、26槽或物理历史。

新资源绑定同owner、instance/lease generation和自指resource，明确origin55535337。本地flag0是显式新功能初值，实际写读；token初始unknown、raw0不称Sony初值。本次旧flag0，所以不读取未证明的原global event-enable，不发条件通知；不为将来通知造默认0。

每次请求核真实source、完整16B、opaque cookie、selector12、reserved bytes及word+c=ffffffff。实际读取本地flag0，分别写flag0和请求+4 token，volatile读回；记录slot revision。复用release同一串行owner下的真实库存守卫：全16KiB CAP records双读、实际MP no-frame source/identity/control和producer/borrower检查，不能只靠空环推全资源idle。

记录 `tail_pending=1`，表示原仲裁／maintenance／lifecycle未建模待后继；`event_sent=0`、`resource_completed=0`。不分配/发送业务reply，不改release masks、imaging/HDMI/CEC/MP/CAP或原LCD。原request由实际native API释放一次；caller/uncertain/freed与回滚错误保留。后续token应用、真实事件consumer、资源完成、拍照、WBI、fullboot均未验证。

该功能只闭合原命令的本地字段事务。必须由下一原AP实际消费、状态读回、原LCD像素与正常QMP退出分账；源码和host检查不提升原主页/MENU。
