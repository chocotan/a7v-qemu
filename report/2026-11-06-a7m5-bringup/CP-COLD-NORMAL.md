# 有界 cold-normal 通知生产模型

2026-11-09。目标是让原AP恢复执行并生成真实LCD帧；本模型本身不证明主页、MENU或显示完成。

## 原故障及来源

原 `ap-batch-v79-20261109-205059` 已无启动断言，但 `SeqQueueCommon` 停在 `read_notify_ee_cap_val` 的20a3 future，缓存仍0。唯一AP页表root与原FP链已保存在 `NO-FRAME-20A3.md`。

固定CP镜像SHA `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99` 的 cold stage0 `b0eda32→b69368c`，经原 `b69359a` 写两个 `0xfffffffe` sentinel，使本组合走normal/raw0。原sender先投内部403e，再发20a3，不等待403e完成。原包、来源元数据与完整原窗口见 `runtime/research/ee-cap-notify/README.md` / `verification.json`。

| 包 | source元数据 | destination | 12B body |
| --- | --- | --- | --- |
| 内部normal工作 | `90bf0274` | `90040193` | `05003e400000000000000000` |
| AP通知 | `90bf0274` | `80020002` | `0600a3200000000000000000` |

原AP `3ac5ebc` 在 `3ac5efc..3ac5f04` 先读缓存，非0直接走 `3ac5fc0`；仅空缓存才注册future并等待。因此合法的早期通知可由原callback缓存供后续读取，不能把未创建的future标为已完成。

## 显式功能模型

源码在 `source/services/cp-capid/cold_normal.c/.h`，默认 `disabled`。仅隔离验收实例启用 `virtual-cold-stage0-normal-v1`，要求与当前boot-factor相同的九个显式word `[2,1,2,0,1,0,0,0,0]`、已初始化的虚拟control实例、当前CAP lease代次与同一im owner。

**模型时点是首次实际CAP1002成功提交后的虚拟初始化事件；不是原物理CP stage0调度或原RTOS执行的证明。** 它不以时间、AP等待、promise/cache/gate为触发，也不读写AP业务内存。boot words是当前虚拟冷启动profile的初始条件，not Sony data。

生产者真实调用既有OSAL allocate/source/message-info/send/free适配。先分配并校验内部403e，入模型自持单槽并保留真实pointer与owner；`reset_completed`始终false。再分配20a3、核源/长度/完整body，经原OSAL投递给AP。成功投递仅记 `notification_enqueued` / AP_QUEUE，不冒称AP已处理或free。

CAP回复已提交，额外生产失败不能伪装成原CAP失败或让调用者重复free；冷生产者保留独立错误账本。内部403e已入队后若通知失败，403e仍真实持有，不回滚为未发生；待释放的通知必须走实际pool free，失败记UNCERTAIN。每代仅尝试一次，不重发，不实现raw1/f000。

原AP的消息解析、缓存更新、future分支、错误检查及断言均未修改。内部403e真实下游执行与物理CP初始化保持未验证。

## 集中构建与验收

触及共享core/state、native参数与诊断、Makefile、CP builder的源码/模块摘要及launch guard、batch/accept参数、host packet fixture与cold fault cases。

host覆盖精确word与两个包、source元数据、同owner/代次、CAP提交前拒绝、单次生产、先内部入队后通知、通知接收者free、分配/metadata/send/cleanup失败的所有权保留。真实原AP消费和host fixture接收者是不同账目。

首次host检查因新fixture使用 `capid-only` 而没有control实例代次被拒；原fixture、编译二进制与断言保留在 `runtime/research/ee-cap-notify/host-failure-v1`。修为使用与native相同的 `disconnected-control-v1`，同时将此条件补入native前置及launch guard；原失败不回填。

第二次普通与ASan/UBSan host、MP host及内核模块编译均通过，精确import guard拒绝新数组参数引入的 `param_array_ops` / `param_ops_uint`。原拒绝、完整编译导入与模块摘要保存在 `runtime/research/ee-cap-notify/import-guard-v2`；只将这两个已归类ordinary的固定符号加到预期集合，原catalog、GPL和namespace检查保持。新增launch边界检查拒绝错长度、改值、字符串及bool混入的启动记录，native编译身份检查同时核两个新参数与生产函数。

第三次集中构建17条命令全部通过：host普通/ASanUBSan及MP分账通过，原内核模块编译与精确imports、启动内容守卫通过，pytest **428 passed / 30 subtests passed**。实际CP模块SHA `38d407d03ba14b34bc3483c26f14abfbd832b62481c0cba9b8262db392a3b93d`，收据 `runtime/research/ee-cap-notify/cold-build-validation.json`。同内容的已过host证据由原builder摘要守卫复用，没有重跑未变检查凑数。

## 首次原AP实际消费

`ap-batch-v79-20261109-225345` 原CAP1002后生产日志证明：owner tgid435、reset/notice两次原OSAL allocation返回0、source元数据与两个完整12B包同上、真实notice send0。内部reset仍由provider持有、`reset_completed=0`；没有投原RTOS或伪报完成。

原RAM `failure-ram.bin` SHA `c28aaaeca61f71f248538d38a0619d3c7c1853072defde82600ca1991d9c2197`，恢复唯一AP页表root `0x2061e2000`。原 `appFw+0x9de40e0` 缓存实际读回 **1**，Common已离开 `read_notify_ee_cap_val`，原单调FP链进入 `3335984←365d380←365db4c`。故本轮可认领原AP callback/cache消费及旧等待点越过；通知原pool槽已被后继16B包复用，静态slot复用只记retired/reused，不单独证明是哪位原caller free。

首帧仍在90秒超时，`original_lcd_completed=false`、主页/MENU仍false。原owner73090以QMP quit/rc0/无VMsignals退出，原RAM及thread snapshot已保全。

新Common栈原 `33358d4` 是 `model::model_lock::model_lock()`，不是新future。原全局 `appFw+0x9d40f88` owner实际为 `0x7fb6a39190`，与TID549 `SeqQueueNetwork` 的栈/线程区域匹配；该线程原链为 `libosal_uipc+4d84←libInfraCryptCore+6b2a8←6bfb8←6ca24←SKD_CipherInit+1d0←appFw+3b13b70`，停在osal semaphore。启动原日志另有 `TEEC_InitializeContext=ffff0008`；关系正在核原init及sem合同，不能把它直接写成已实现的TEE。

原窗口、函数边界、原字节与Kuna成功/内存拒绝分别保存在 `runtime/research/ee-cap-notify/next-wait/`；不得通过清锁/强制完成或改AP条件推进。后续TEE模型另立源/host/native账目。内部reset completion和physical stage timing保持false。
