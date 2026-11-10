# MP 模型同步与有限 control

本目录为 CP7 **同一模块静态链接**的权威源码：`core.c` registry/编码，`no_frame.c` model7源，`control.c` op3有限consumer，`native_adapter.c` 旧metadata-only拒绝入口。真实public事务在 [CP mp.c](../cp-capid/mp.c)，没有本目录的EXPORT_SYMBOL、模块入口或第二public table。研究 `runtime/research/mp-control-op3/control.c/.h` 保留历史，后续控制改动只维护本目录。

显式 `mp_profile=virtual-ui-sparse-models-v1 mp_boot_byte=0` 现在实际发布 **55B**：model7无样本与10/11/12三个scalar。默认MP disabled；未启用时不注册MP业务。**本轮无VM、原OSAL/AP消费、Normal timer或物理成片验收。** 参数/所有权详见 [API.md](API.md)，实际收据见 [CP7交接](../../../runtime/research/mp-cp7-impl/README.md)。

## 两个库存

| 构造方法 | 注册内容 | 未实现/缺字段 | 编码与准入 |
|---|---|---|---|
| `mps_initialize` / `MPS_SOURCE_INVENTORY` | 固定源清单2–5、7–14共12项 | 9项opaque producer保持缺失；源census的0/1/6 absent不是现场观察 | 完整1231B必须所有source闭合，不能靠稀疏策略越过guard |
| `mps_initialize_profile(..., MPS_VIRTUAL_UI_SPARSE)` | 7、10、11、12 | 其它8项UNREGISTERED，表示功能profile未实现，不是physical absent | model7必须由真实source双读导入；三scalar有显式原ctor初态；总55B |

原scalar ctor `b9131d6`、`b9136e8`、`b913c30`调用真实ARM bzero，提供2/4/1B初态。`mps_scalar_write`是受identity/revision约束的owned字节模型，不宣称真实gain/AE/flash硬件producer。

model7不是原ctor的全零记录。原AP `3de44` 和 `1fe58/1fe88` 比较 `FFFFFFFF`，该值跳过draw和handle retirement；handle0会进入resource查询。`mps_no_frame`在显式虚拟profile中持有实际owned identity/resource/revision及无frame/无held-buffer状态，生产 **`FFFFFFFF 0000 0000`** 全8B，known bitmap精确为`FF`且尾位全0。CP每次事务重核源与registry绑定；有frame、held buffer、owner或resource变化均拒绝，不能拿此producer编码有效图像handle。

## 数据与控制 API

调用方持同一实例锁与真实lease，registry/workspace使用heap/BSS，output与源/workspace独立。

1. `mps_update_from_source`双读同model来源、核identity/resource/revision、精确尺寸及逐byte known，原子写同registry。资源替换、重复/倒退revision、短读/变化、未知/未注册项和溢出均拒绝。
2. `mps_read_twice`与`mps_encode_snapshot`从真实registry双读，核库存及payload，再编码升序records。失败不写output、written=0；只产生数据，不发布、不改ready、不触发AP event。
3. `mps_validate_records`只验framing与已知ID精确长度；fragment通过不代表完整库存或AP消费。
4. `mpc_initialize`要求显式MPC profile与boot byte0..255，建立实际state1/requested=-1/空动作。`mpc_consume_op3`对确切private op3执行原取消/绑定/空sweep；boot0时1/3→4，2/4保持。剩余action executor未实现，残余工作修改前拒绝。
5. CP7用同owner副本预消费后，在原55B reply发布后对**实际同对象**执行consumer，双读核与预检逐字节同，再按三个native对象各自qid处理释放。

`mps_fullsync_admit`、`mps_receive`和`a7m5_mp_model_sync_send`是保留的**数据/metadata-only边界**：没有native控制/transport事务参数，仍返回`MPS_STOP_CONTROL`并保留request。它们不提供可以写ready来绕过的准入；CP7真实public入口使用`cp_mp_dispatch`，把数据编码、同owner控制预检/实际消费及真实OSAL所有权组成完整事务。不能把旧拒绝shim当作新publisher，也不能直接拿data-only编码成功当发布成功。

## 验证

项目根运行：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m pytest -q tests/test_mp_model_sync.py
PYTHONDONTWRITEBYTECODE=1 python3 source/services/cp-capid/build.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/cp-capid/test_build.py
```

独立registry测试实际memfd/mmap/pread/pwrite与SOCK_SEQPACKET，保留完整synthetic1231B与真实55B源的分账；full-source复杂synthetic字节不算功能producer。CP7 O2/ASanUBSan测试实际heap三对象/独立socket consumer、scalar字节/控制readback、alias/failed-nonNULL allocation、rollback、发布后故障、reentry、完整actor/fork/多线程；8192组control矩阵另记。AArch64核同module链接、普通exports、原资产SHA、source freeze和内容门正负测试。旧原pins、失败与CP6/buddy输出均保留；本轮guest/native/原AP验收仍false。
