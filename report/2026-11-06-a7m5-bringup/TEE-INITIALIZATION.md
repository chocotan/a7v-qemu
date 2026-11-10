# 原Crypt初始化失败持锁与虚拟TEE传输

2026-11-09。本问题在原 `20a3` 消费通过后暴露，不把前一等待点或本轮无首帧失败回填为成功。

## 现象与原证据

`ap-batch-v79-20261109-225345` 的原Common栈为 `std::condition_variable::wait←appFw+3335984←365d380←365db4c`。原 `33358d4` 的源码字符串是 `model_mutex.cpp` / `model::model_lock::model_lock()`；保全RAM里全局 `appFw+9d40f88` 的owner `0x7fb6a39190` 对应TID549 `SeqQueueNetwork` 的线程区域。Network原栈 `libosal_uipc+4d84←libInfraCryptCore+6b2a8←6bfb8←6ca24←SKD_CipherInit+1d0←appFw+3b13b70`，原启动日志先报 `TEEC_InitializeContext=ffff0008`。

原固定库身份：`libInfraCryptCore.so` 3,390,584 B / SHA `afa8458a63955b7b5fc2d66069c53b1a8dd365a7984abe0a26507484ea72d5ac`；`libInfraCrypt.so` 22,912 B / SHA `18288a59b4a75daca0055bc7c29647eeadc6126c4f5d3453561ef018d2d39082`。

原 `icc_initCore@68434` 调 `6bb00(6)`：

1. 创建POSIX并行度信号量与OSAL dynamic semaphore `dat351508`。
2. `6b290` 真实调用 `osal_wai_sem_tmo(sem,-1)`取得锁。
3. 循环六次，调用原 `TEEC_InitializeContext@72390`，再各分配两块1MiB共享内存。
4. 仅全部成功才到 `6b260→osal_sig_sem`。
5. context或shared-memory失败的原日志路径直接return `80000002`，不释放步骤2的锁。

`icc_initCore` 记录该错误仍继续返回；后继 `SKD_CipherInit` 进入同一OSAL锁无限等待，同时外层Network持有原model lock，Common随之阻塞。这里没有通过修改原错误分支、清锁或伪回复修复原库。

## 最小虚拟传输

新增独立 `source/services/tee-transport/`，只在显式 `ui_memory_only=1 profile=virtual-tee-unavailable-v1` 和项目DT模型下加载。

- 使用原内核标准TEE subsystem注册真实设备及context，由内核负责FD、ioctl参数检查、mmap、shared-memory引用计数与释放。
- 用户侧仅允许实际 `im` owner，绑定tgid/mm/start_time/exec代次；每次context动态分配真实状态。
- `TEE_IOC_SHM_ALLOC` 使用真实归零物理页；每块≤1MiB、总计≤32MiB，实际mmap给原client后仍按原kernel生命周期释放，清零后回收。
- ABI使用OP-TEE兼容transport编号，physical TrustZone capability=0；不假称物理secure world、Sony TA或密钥存在。
- 所有TA OpenSession明确返回 `TEE_ERROR_ITEM_NOT_FOUND=ffff0008` / originTEE，session=0。没有cipher成功、没有输出复制、没有空ACK、没有session伪造。
- 后续原SKD仍须处理真实业务错误并正常退锁。若原AP对此错误要求成功，则另立阻塞，不能改条件跳过。

该模型只补context/shared-memory传输缺口，并不恢复任何Sony加密业务。shared-memory只是本机内核RAM，不持久写盘，不接真实设备。

## 验证状态

集中构建18条命令通过，pytest **429 passed / 30 subtests passed**；普通和ASan/UBSan尺寸/对齐检查通过，原kernel模块prepared ABI、vermagic、GPL导出及实际程序摘要通过。实际模块SHA `9ebc27e0f87dca05e08c5d6e5c5a8ca09bcf54320be6eca7d5d6df0a4759ee7d`，见 `runtime/research/ee-cap-notify/tee-build-validation.json`。GPL imports精确限定为标准三个TEE API及读取owner名字所需的 `__get_task_comm`，没有依赖专有OSAL或混同其符号来源。

第一次 `ap-batch-v79-20261109-231403` 在启动AP前拒绝：模块已经在实际newc并有独立读回摘要，但旧hardware isolation白名单漏了该模块，先把它移入modules-off，随后insmod报ENOENT。原owner520347 QMP quit/rc0/无VMsignals，原日志/拒绝保留。仅补这一个白名单路径，并添加跨组件检查：所有batch MODULES都必须被隔离步骤保留，原uipcpub-if仍必须隔离。18项相关host检查通过；未重建未变模块，第二轮原AP在运行。

原 `6c204` 源码已确认TA OpenSession失败后也会释放本库slot并sem_post；不伪造session成功。

第二轮 `ap-batch-v79-20261109-231551` 实际完成原Crypt六个context和十二块1MiB共享内存、另外两个服务context和四块64KiB共享内存。日志共9次open/1次close：首次version probe为临时context，不能误要求全轮只8次open。首次主核固定计数断言拒绝后已核原始open/close序列，另记 `TEE-native-review.json`，未改变原run。没有再出现TEEC_InitializeContext失败。原TA UUID `bd33b923995f4238abc1c4a1d80d85b0` 及另一服务UUID均真实到达标准内核TEE ioctl回调，得到 `ffff0008` / origin2；cipher_executed仍false。

原Network已越过先前SKD死锁，Common后继实际出现seq89 CP403d、seq90 CP4022和seq91 DMM32/unit062a。这证明原初始化锁不再卡在旧位置；不把后继业务错误冒称成加密完成。

新原断言位于 `3a72318←3a7c8d8←3a52ba0←39da7f0`，精确原函数为 `vdf_set_finder_hdr_display` / `sequence_set_finder_hdr_display`，是未接 `200d:0172` 的同步控制回复；前面的 `912503d0` 探针日志不能凭相邻顺序认作根因。另有unit062a未实现使DMM transport拒绝，下一批集中处理两项。

原owner535729 QMP quit/rc0/无VMsignals，失败RAM和原断言均保留。真实上下文/共享内存原消费通过；Sony TA/密码业务、主页/MENU/LCD首帧仍false。

调查资料在 `runtime/research/ee-cap-notify/next-wait/`：原始窗口、原bytes/hash、unwind函数边界、四批有界Kuna输出与stderr；大函数512MiB拒绝保留，不把无结果当反编译成功。未新开VM做重复定位，沿唯一保全RAM与原模块定位。
