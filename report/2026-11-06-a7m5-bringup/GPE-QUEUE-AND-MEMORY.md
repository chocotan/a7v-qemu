# 原 GPE 绘制队列与独立虚拟绘制内存

当前新增 `software-owned-queue-v1` 与 `virtual-gpe-ram-v1` 已通过集中 host／AArch64 构建和资源前置检查。原 AP 实测单独进行；在核到原 Bitmap 实际像素、原 LCD 和主页／MENU 前，显示完成保持 false。两项都是隔离 QEMU 的显式功能模型，不证明 Sony LIRO、物理 SRAM 或 ASIC 格式已经恢复。

## 现象与原始证据

`ap-batch-v79-20261110-043546` 已观察到原 `GRM_gpermFillrect → CmdFillrect::execute → libgpe::GpermFillRect → SendDraw`。6 笔原分配／发送均返回 0，72B 绘制和 40B flush 消息进入 `0x80820884`，但没有原 `ReceiveDraw` 消费。MPGRM_GPE0/1/COMP 原线程实际停在 `libgpe+0xff74`，等待 `0x80820a63/64` 的 LIRO type1 启动消息，未进入 `Gperm::Main`。原等待逻辑没有修改，也没有发送人工 LIRO 启动／GPE ready 通知。

另一个独立问题由原 `040400` 页表与 `/dev/mem` 映射证实：

| 原 CPU 映射 | 实际物理地址 | 长度 | 是否处于原 4GiB 捕获范围 |
| --- | --- | --- | --- |
| `0x7fe13a6000` | `0x3fe557000` | 614400 B | 否 |
| `0x7fe1569000` | `0x3fe4c1000` | 614400 B | 否 |

证据为该 run 的 `original-GRM-noncache-mapping-PTE.json`。这些地址不是低 DDR 的别名。既有 DTB 的 `sony-sram2` 已声明 `0x3fe000000`／`0x1000000` iomap，但旧 QEMU board 没有对应 RAM backing。只放宽软件地址检查不能修复这个问题。原 P1 `DmmConfig.bin` 仍为 62544 B、SHA256 `2a3159623ea246ec62caeb10f1b0786f3a7b40ee5291390e81bc7876bf6dc798`，未改原 Bitmap 分配地址或配置。

调查窗口均在 `runtime/research/native-media-routing-20261110/`：`original-GPE-worker-Main-and-receive.c`、`original-GPE-thread-start-gate.asm`、`original-GPE-send-ownership.asm`、`original-osal-queue-stat*.asm`。原 `SendDraw` 的 `f710/f714` 将目标 queue 写入 OSAL message source；原 `ReceiveDraw` 的 `f77c` helper 复制后调用 `osal_free_msg(queue,message)`，然后才返回给 worker。

## 实现与边界

- `source/ui/worker-queue.c/.h` 严格解析原 16B header 与各 opcode 的精确长度，只支持 0/1/2/3/4/7。queue、原 OSAL source、保留字、回调 source 与长度不符均拒绝。
- `source/ui/native.c` 的显式接收线程消费原 `0x80820884` 消息，双读元数据／wire，复制并真实 free 原消息，再调用已有软件栅格。只有实际成功的同队列任务才能使后续 flush 发送原 `SendDrawComp` 的 4B 完成。free 失败保留原 pointer，不执行像素写；失败记录原返回码和有界 wire。它不是原 LIRO 或原 `Gperm::Main` 已启动。
- 原 `libgpe`／`libObj`／`libosal_uipc` 均经完整 ELF 和映射 RX 身份检查。新 OSAL 固定原件 SHA256 `a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d`，52000 B；receive `0x6998`、size `0x8558`、source `0x8578`、free `0x6f00`、stat `0x73f0`。空 queue 的四项状态与 LIRO 模块不存在是启动前置；该 profile 不支持再加载真实 LIRO／第二个 receiver。
- `source/qemu-a7m5.patch` 新增默认关闭的 `a7m5-gpe-ram` machine 属性。开启时分配独立 16MiB RAM，物理区间精确为 `[0x3fe000000,0x3ff000000)`；主 DDR 仍为 `[0x200000000,0x300000000)`。要求 a7m5 profile，且主 DDR 不得重叠该 bank。此资源是 **virtual / not Sony data**。
- 现有 functional DMM 启动显式开启该属性、记录 launch identity、添加精确虚拟 bank token 和 DTB `a7m5,virtual-backing` 标记。bootstrap 将同一区间加入 RAM／DMM 白名单，并要求 token。没有把整个地址洞加入允许范围。
- 软件接收线程和库 handle 为 AP 进程期常驻；启用后 uninstall 拒绝。正常 QMP quit 结束独立 VM。unsupported opcode5/6、GPE1、AP restart、物理 LIRO／ASIC 仍不支持。
- 故障保全继续保留原 4GiB `failure-ram.bin` 合同，并单独捕获完整 16MiB `failure-gpe-ram.bin`，分别核长度和完整 SHA。第二 bank 未成功时，主 RAM 收据明确保持 `all_declared_regions_preserved=false`。写前计入两个 bank 并保留 64GiB 余量。
- 新板级检查与 Guest 的短 QMP／qtest sockets 位于专属 `/run/user/<uid>/` 子目录；原 owner 退出、连接关闭后才清理，仍注册的 socket 拒绝删除。实验／构建／日志仍在项目内。

## 集中验证

当前候选 generation `1794259313837037707`，QEMU SHA256 `c807950379642557f8392a52f477ec7c0217e102059d41462868a080acba5de9`，patch SHA256 `395e893c7f15561fb02a40006e2013eda27223360aaa20d608fd68bf2eaf8bdb`。固定 QEMU 源码包 SHA 与全部未改 patched files 的 SHA 保留，完整 patch 对最小原树 `--fuzz=0 --dry-run` 通过。

| 检查 | 实际结果 | 不能提升为 |
| --- | --- | --- |
| Board 默认 off／显式 on | 两 owner QMP quit0、return0、无 host signals、socket 已清理；on 模式四位置独立写读回及 DDR 非别名通过 | 原 AP／Sony SRAM 通过 |
| Display／queue host 和交叉构建 | 28 命令通过，O2 与 ASan/UBSan；真实 heap 消息释放、实际栅格像素、flush 完成与错误路径 | 原 AP 已消费 |
| UI 原 ELF guard | 3 正例／12 反例通过，AArch64 DSO 通过 | Sony LIRO／GPE worker 已启动 |
| 两线程独立 host 检查 | 44 tests +21 subtests；87 tests，分别记账 | 原 LCD／主页／MENU 通过 |
| 实际 launch preflight | 三项通过，root/newc/DTB/模块 source 与 hash 绑定 | VM 运行通过 |

集中候选收据为 `validation/ui-batch-build.json` 和 `runtime/research/native-media-routing-20261110/software-GPE-build-result.json`，原命令与输出在独立 `software-GPE-gate-*` 目录。新增 QEMU／UI test receipt 进入原 acceptance 已消费的 primary receipts map；初始额外 pins 的结果也保留于 `software-GPE-receipt-admission/original-gate-result.json`。旧 generation 和旧失败均不回填。

## 失败记录

首版新 bank 用 `OBJECT(machine)` 注册 RAM，违反 QEMU 的 RAM owner 契约；新 bank 板级 owner 内部 SIGABRT，原 returncode **-6**、QMP quit false，记录 `runtime/qemu/board-smoke-dzsneq34/`。这不是正常退出。已改用 upstream virt 已有的 NULL／global RAM owner 方式，完整修订 patch 后 v2 的两个配置实际正常通过。首版 stdout／stderr／原收据保留，未改写失败结论。相同 QEMU owner 约定的历史教训仍在 `source/README.md`。

## 原 AP／LCD 状态

首轮 `ap-batch-v79-20261110-052409` 已在原 AP pid439 创建显式 receiver，并消费原 72B Fill（op0/seq0/source0）和原 40B Flush（op4/seq1/source80826150）：received2/freed2/applied2/rc0。原 LIRO 未启动。独立读回 16MiB GPE bank **全为零**；该轮可能是黑色填充，单靠成功返回和零内容不能证明可见像素，更不能提升为原 LCD／主页／MENU 通过，`A7M5_DISPLAY_COMPLETED` 实际 0。

这轮在 CP seq92 的 403d on1（`05003d40230000800080000001000000`）得到 stage1／inventory_rc=-1024，触发未修改的原 `infra_wrapper_imaging_argo_rs_branch.cpp:3288`。先前 seq91 on0 已正常完成。时序中原784B MP更新先成功 bind：独立用原 `swapper_pg_dir`、原停止PC机器码和日志 state-owner 指针核页表读回，证明 registry.fullsync_flag=0、registry/control state=1（MPC_INIT）、update.committed=1、active0、pending0；随后错误使 quarantined1，不能拿晚态 quarantine 倒推第一成功更新失败。证据为 run 的 `release-before-first-fullsync.json`。

根因是虚拟 release inventory 把“已绑定 registry”误当作“原 fullsync 已发生”，无条件要求 flag1；原784B更新已有合法的 flag0/INIT 分支。新增真实 incoming-update→release→后续 fullsync 的回归，在未修 release 代码上真实失败；修复仅允许 flag0 且 current_state=INIT 这一对状态，保留全部 identity／资源／双读／CAP-table 检查，不写 flag、不标 resource_completed。新增 corrupt flag／错误 state／持有 buffer／pending action 反例。新修复集中复验与后继原 run 另记；第一轮 fixture 未清 setup send counter 的失败也保留，修正计数窗口后重验。

原 owner477833 已正常 QMP quit／return0／无 host signals，PID 和 QMP socket均消失。4GiB主RAM SHA `103d102847df6be8d424950be10fa5007193856ee00e6a0a28c211935da371dd` 与独立16MiB GPE RAM SHA `080acf35a507ac9849cfcba47dc2ad83e01b75663a516279c8b9d243b719643e` 已逐文件全量重算核同，`all_declared_regions_preserved=true`。原失败保持原值，主核账本为 `software-GPE-main-review-v1.json`。

CMOS、拍摄／录像、物理 GPE／LIRO／SRAM 与完整冷启动不属于这次结果。

## 保留与清理

`pre-GPE-virtual-RAM/` 保留原 patch／manifest／board source／build receipt 和旧 QEMU control binary，逐文件 SHA 已读回；用途是本次修改前的精确对照。当前新 binary／launch 及正在运行的 VM 资产保护。最小 dry-run 原树、可重建测试样本和被替代的 staging 在相应 owner 退出、活引用检查通过后回收；原始固件、完整 dump、原失败／RAM／原图不在删除范围。清理结果单独记账，不把逻辑长度计作已回收量。
