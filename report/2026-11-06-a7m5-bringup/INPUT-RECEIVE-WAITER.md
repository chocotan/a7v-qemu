# 原输入接收waiter与writer激活

2026-11-10。本问题来自原受限MENU诊断，不改原AP输入/断言代码，不以host入队或按键程序rc0当原UI消费。

## 原失败

`ap-batch-v79-20261110-002552` 在原AppFw/MP输入reader存活时，key daemon激活失败，原log为 `virtual-input activate: Device or resource busy`，未发出任何ON/OFF edge。原监督一直等 `M5_VKEY_READY `，最终marker超时；没有MENU图片、没有按键消费，原结果仍false。

原 `receiver_live()` 先核绑定的真实im group leader/mm/exec和退出状态；若失败会返回ENODEV。其后真实 `osal_stat_msgq(807a0020)`，旧代码拒绝非0的word1/2/3。与已核MP队列合同相同，原uipc word1也包含原 `rcv_msg_tmo` resident waiter，不能把单个原waiting receiver当成冲突async业务。原I-InputRecv在真实OSAL接收中，writer激活声明由主监督核该线程，不能仅凭提示符或任意非空queue就激活。

## 有界修复

共享 `vp_receiver_shape_valid()` 只允许waiters0或1、broadcast0、sync0，且有backlog时不能同时有waiting receiver。真实queued backlog仍由原队列持有，provider不改队列或清pending。原reader身份/常驻task pin/lease/generation/键值状态/写入与释放读回继续保持。

native记录真实四个queue words供后继原验，不把host case当动态证据。早期MENU诊断在声明 `VP_MAIN_RECV_READY` 前实际枚举本轮im的thread并确认 `I-InputRecv`，普通完整验收已有四原输入thread检查。

key daemon的open/activate错误现在也发明确 `M5_VKEY_READY_REFUSED rc=-errno stage=...`，关闭自己的fd后退出；监督遇该终态立即保存原log并拒绝，不再反复等READY。不是将busy改为0，新的busy/未知queue仍失败。

host覆盖idle、一个native waiter、backlog、过多waiter、broadcast、sync和矛盾backlog+waiter；既有real-FIFO daemon套件继续覆盖ON/OFF、50ms中断、释放/owner等失败。新增监督检查要求终态一次读回立即失败且保留原字节。

18条集中构建通过，431pytest/30subtests通过。`ap-batch-v79-20261110-003447` 原native记录实际四word为queued0/waiters1/broadcast0/sync0，writer成功激活，MENU `1ab` 的ON/OFF原入队0且原App32真实接收两边沿；原收尾log为DONE rc0/interrupted0/held0/failed0。

该轮host监督却误拒绝：C `%#x` 输出零为 `held=0`，原监督/合成fixture只认 `held=0x0`；首次串口cat还被kernel打印插入。已改为严格完整行匹配后数值解析；不完整行重读原log，真实nonzero/failed/held仍拒绝。23项相关host及真实FIFO套件通过，没有重建未变模块。原003447失败收据保留。

`ap-batch-v79-20261110-003819` 两边沿原App32再次实际接收，daemon按源协议正常关闭，held0与lease读回通过，单次MENU仍没有首帧。第一ON的原prev是7fffffff UNKNOWN，OFF的prev1，后续调查原过滤/路由。actualactivation/原消息接收/释放闭环通过不等于MENU页面像素通过，LCD仍false；第二拍前态0的有界诊断另立，不改原AP状态。
