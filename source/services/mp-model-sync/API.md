# CP7 MP API与运行合同

当前接口是隔离虚拟功能模型：**7/10/11/12、55B**，无CMOS帧或held focus-map buffer。原OSAL/AP实际消费须主综合VM另验，本轮未启动VM。

## 启用

| 层 | 参数 | 缺省 | 启用约束 |
|---|---|---|---|
| CP module | `mp_profile` | `disabled` | 只接受`virtual-ui-sparse-models-v1` |
| CP module | `mp_boot_byte` | `-1` invalid | enabled时显式0..255，本轮0 |
| host内容门 | `--mp-profile` | `disabled` | 与module同义 |
| host内容门 | `--mp-boot-byte` | `-1` | 与module同义 |

同时启用 `hdmi_profile=disconnected-control-v1`、`dmm_audio_profile=functional-audio-unit063a-v1`、`display_profile=display-control-ui-v1`。先按实际supplier收据加载 DMM→display→CP；display使用本run明确非零generation且`public_owner=0`。主保留原OSAL/stream2、input与已加载原utimer资源，不新建timer。host门还要求原实际DTB与`--display-generation`。运行时固定核原八资产及MP专有`/usr/lib/libMpApp.so` 528056B/SHA `7842f8f20e837bd3ac3cb8bac10b0ce20678b74dcff60c828a6e2f98c1f39ea1`，并核两个supplier ko摘要。

从项目根进行只读内容检查，传入真实guest根/kernel/DTB及本run代次：

```sh
python3 source/services/cp-capid/build.py \
  --verify-launch-root "$A7M5_GUEST_ROOT" --kernel "$A7M5_KERNEL" --dtb "$A7M5_DTB" \
  --display-generation "$A7M5_DISPLAY_GENERATION" \
  --dmm-audio-profile functional-audio-unit063a-v1 \
  --display-profile display-control-ui-v1 \
  --mp-profile virtual-ui-sparse-models-v1 --mp-boot-byte 0
```

该命令不启动VM。`launch-content.json`记录`mp_parameters`及必需的HDMI profile，不能用host预检代替已加载module/guest参数证明。CP7输出独立位于 `runtime/research/mp-cp7-impl/cp-capid-build/`；CP6/buddy输出不覆盖。

## 消息和锁

唯一native public表仍由CP注册。async入口仅收qid `929009cf`、source `831f09d1`、exact8B小端 `{0,8}`；sync、其它source/size/op拒绝且caller保留输入。raw前缀最多8B，短包只读实际长度。`cp_mp_dispatch`使用同CP mutex；同task递归在native拿锁前拒绝，MP有独立fault/first ledger，普通其它线程按同锁串行。

身份包括CP完整actor的TGID、start_time、start_boottime、self_exec_id、leader_cookie、mm_cookie及im资格。MPS/MPC identity是实际音频随机instance、stream2 lease generation与同actor leader cookie；每笔重新核lease、音频identity与原HDMI owned对象绑定。queue stat只验形状，不能代替generation pin。MP disabled/未知qid不触碰MP控制；MP失败不隔离CAP/HDMI/DMM/display。

## 数据源

| ID | bytes | 来源与合法初态 |
|---|---|---|
| 7 | 8 | `mps_no_frame_initialize/read`真实owned producer；无frames/held buffers；handleFFFFFFFF、width/height0 |
| 10 | 2 | 原gain scalar ctor显式bzero；受同identity字节写入/读回 |
| 11 | 4 | 原AE out-of-range scalar ctor显式bzero；受同identity字节写入/读回 |
| 12 | 1 | 原auto-strobe scalar ctor显式bzero；受同identity字节写入/读回 |

mask=`0x1c80`；未注册mask=`0x633c`（2/3/4/5/8/9/13/14），不是physical absent。2026-11-10补充：该显式virtual profile的完整64-ID参与者清单只注册7/10/11/12，其他ID均未注册，known mask为 `ffffffffffffffff`、registered mask为 `1c80`，由同owner初始化并与真实primary registry反复核同；这不等同原CP的28项注册或物理初态。精确784B AP更新可先于fullsync到达：按原 `afeb304/308` 的NULL participant分支仍逐record真实copy/metadata读回/有界932009d2消费/free，不造reply、不提升fullsync flag或state。只有原后继8B fullsync事务才能执行实际op3并推进1→4。源inventory/未知清单/误注册该7个AP模型/其它flag-state组合仍拒绝。source-only census0/1/6 absent仍独立。reply布局为type1/length55 + `[id7,size8,payload8]` + `[id10,size2,payload2]` + `[id11,size4,payload4]` + `[id12,size1,payload1]`。无padding，无完整mask强加给原AP。

registry、workspace、两份4KiB编码/读回缓冲区与model7 source放heap；不得在kernel栈构造`cp_mp_state`。model7来源有same identity、实际object resource cookie、revision和8B known bitmap。CP每笔双读源、重核registry同resource/revision/payload。支持有效图像buffer的后续profile必须另实现资源生命周期，不能改当前no-frame对象的count来发布虚假handle。

## 发布与control

1. 绑定实际owned registry/MPC，初态state1、pending0、requested=-1，boot byte明确0。
2. 原native allocator分配独立4B `929009cd` internal message，source setter写`929009cf`；从**同allocated body**读metadata核4B/source，不直接猜body-header偏移。
3. control双读，在同owner副本预消费op3，确保取消后无残余action。只有预检通过才写原fullsync分流flag1并双读真实registry/编码55B。
4. 原allocator另分配独立55B reply，写/设source后独立读回；两次原queue shape检查之间及发送前重核actor/lease/source revision/control/reply字节。原send发`831f09d0/source929009cf/type1`。
5. publish不可撤销。立即在实际同一MPC对象调用`mpc_consume_op3`，双读与预检结果完全相同。boot0初态1→4、取消action1、空sweep清每slot actor并保留argument；3→4另取消action2；未实现残余action修改前拒绝。
6. 原free释放4B internal一次，成功后才原free释放8B external request一次。55B reply移交原AP队列，由原receiver负责释放。

这是有限**direct receiver**：`internal_enqueued=0`，实际调用时`direct_consumer=1`，native alloc/free rc逐笔记录。没有内部OSAL enqueue、RTOS控制线程、新异步sequence或递归public high9 send。core借用4B body，不在core free。

## 失败所有权

| 时点 | request8B | internal4B | reply55B | flag/control |
|---|---|---|---|---|
| publish前正常失败 | caller，不free | 只释放可信owned分配 | 只释放可信未发分配 | flag恢复前像并双读；control未变 |
| failed allocation返回non-NULL/alias | caller，不写不free外部输入 | 涉及未知归属则UNCERTAIN保留 | 涉及未知归属则UNCERTAIN保留 | MP quarantine、保留错误 |
| publish后control失败 | caller，非零rc | owned保留供错误账本 | AP队列，不回收/重发 | 不回滚flag/control或lease |
| publish后internal-free失败 | caller，非零rc | owned/failed native rc保留 | AP队列 | 实际control结果保留 |
| 最后request-free失败 | UNCERTAIN，记录native rc | 已free | AP队列 | 无假清理，无重发 |
| 完全成功 | receiver free一次 | receiver free一次 | AP队列 | 实际state/revision与flag读回 |

native allocator成功但NULL、坏size或任何对象重叠均拒绝；failed非NULL allocation不写、不free其未知指针。`CP_NOT_CALLED=1`区分未调用和native成功0。MP last和first_failure各自保留完整三对象ptr/owner、native rc、控制前后state/revision、flag、mask及来源尺寸。诊断`mp_staged_raw`只是本次编码副本，不能冒充原AP实际消费。

原sender对非零receive返回会释放其输入，因此control/internal-free失败发生时CP绝不先free外部输入。最后外部free自身失败维持既有uncertain模型，不能根据返回码猜测实际释放或二次清理。

## 完成边界

原AP收到type1后自行产生local event4并进入AP state3，不由本模块手发。`MpStateNormal` enter立即需要原`00910040`两次timer create/bind和start；同批post-callback需要`00910042` selector0/op0x20真实clock。原utimer已加载不等于这批请求已消费，相关完成标志仍false。

CP state4仍等待真实final-screen/后继资源，不能称Normal2、拍摄ready或frame已消费。完整12模型、CMOS/AF、物理ASIC格式、成片与完整SDK不由此切片证明。
