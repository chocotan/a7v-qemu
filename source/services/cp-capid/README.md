# CP capid 原生 kernel 服务候选

当前后继补充：显式 `virtual-ui-imaging-config-v1` 对原24B/type0 `302c` 零参数准备和原12B/type5 `4073` 零参数配置返回**真实失败业务结果**：type1、原command/cookie、12B/status `f001`。原302c后端尚无完整准备sequence，4073有未实现的异步应用/后继通知，均不能回f000或ready。回复经真实OSAL分配、source/尺寸/内容读回、queue/actor/generation复核、投递与原request释放；分别计unavailable_prepares/controls，不计成功配置/成片，不修改原AP/断言/UI字段。v30已实际消费302c失败并继续到4073；4073当前源码及原失败解码proof已补，host/cross与下一原验另记。固定原代码和边界见产品报告 `BLACK-NATIVE-UI-CONTENT.md` 及 `original-unavailable302c-native-validation.json`。以下早期LCD/MP未恢复描述是历史切片，当前原可读触摸引导和双metadata帧已通过，完整主页/MENU仍未验收。

模型：`cp-capid-native-empty-ring-v1`，当前源码及最近原run v61模块 **v15**，唯一原public owner。MP sparse库存 **7/10/11/12、55B**（含owned no-frame source）已由原AP消费；v52的40b8/402a/40af有限单向参数受理也已实际写读/释放，dirty保持待处理，见 [IMAGING.md](IMAGING.md)。v55新增独立虚拟CEC控制对象，原SET_POWER已实际写控制器、两次GET读回及16B回复，见 [CEC.md](CEC.md)。新增原HDMI `2500:0109` 静态TC输出参数的完整u32写读与8109回复见 [TC-OUTPUT.md](TC-OUTPUT.md)，v56已实际known1／完整u32值0／写入及独立读回各1次。新403d资源锁请求受理、全记录与no-frame源守卫见 [RELEASE-LOCK.md](RELEASE-LOCK.md)，v57已实际完成两次库存检查、requested/effective8000写读、12B原回复投递与输入释放，并进入下一401c请求；仲裁／资源完成保持pending。v58已实际消费同成像authority的401c原zero16切片：六word均known1／u320／rev1，未知累加器保持，原AP进入新404e8B命令；后继event与APPLY仍待处理。404e合同现已核为FC::CancelTracking工作投递，v13已建立独立虚拟mode资源与12B pending槽并核真实无帧库存；v59已实际写读/原request free并进入4043。原mode、FC消费和取消完成仍未验。v14候选加入4043逻辑字节、409c本地模256计数、4070有界回调描述符、4028本地模式刷新及403d on0，v60已实际消费上述切片；v15的4037 selector12本地flag/token事务已在v61由原AP消费，原合同和pending边界见 [SELECTOR-4037.md](SELECTOR-4037.md)，下一4022正在核。仍不生成1010或硬件ready，完整AP/FC/LCD未完成。单槽满时拒绝，不能把排队当取消完成，详见IMAGING.md。这些成功不等于底层ASIC APPLY、物理CEC/HDMI或原LCD已恢复；主页/MENU与成片仍未通过。

音频继续v3/ABI3 buddy provider；显示20操作由独立v6 provider消费。产物仍仅在 `runtime/research/mp-cp7-impl/cp-capid-build/`，历史实际ko/源码/receipt按原run保全，不改旧失败。源码、host/cross和原消费分别以各receipt及 `validation/batch-v58-original-ap.json` 记账。MP数据合同见 [MP API](../mp-model-sync/API.md)，其Normal timers/final-screen保持未验。

以下为历史沿革：模块v5；新增缺省关闭的 `display_profile=display-control-ui-v1`，仅路由原 `92840747` 到独立显示控制provider。v4的CAP/HDMI/DMM业务、40B截取及tid日志保留，v4源码/测试/模块/收据已保全于 `runtime/research/cp-capid-build/history/v4-3decf46c7462-pre-display/`。本次组合没有VM，native/AP验收保持false。原模块v4说明与证据如下：保留v3的 `hdmi_profile=disconnected-control-v1`，新增缺省关闭的 `dmm_audio_profile=functional-audio-unit063a-v1` 真实音频分配/句柄查询桥。HDMI缺省仍为 `capid-only`。主交接的v3 `26a8e946…d67`、完整40B截取和tid日志已保留至 `runtime/research/dmm-audio-impl/history/pre-native-0020-002a/`；本次没有VM，v4新增业务尚未原AP验收。v2 模块与源码、测试、顶层证据已非递归保存至 `runtime/research/cp-capid-build/history/v2-6c8f26afe364/`（原模块SHA `6c8f26afe36463dbb5ebe11a515cd24c3d485e99f60d738d1a695b879140f776`），不复制 kernel-build 或 history 本身。仅供本机隔离 QEMU 的有限 metadata 表功能模型。v36已实际注册正常public接口，原MPR四笔请求均经原队列回送且输入free返回0，真实DDR表头从 `{1024,0,0,0,0}` 变为 `{1024,1023,1023,1023,0}`、records仍全0；主独核见 [cp-capid-native.json](../../../validation/cp-capid-native.json)。这不等于完整CP、拍摄或原AP teardown通过。

使用原 kernel `osal_reg_public` 普通导出注册两个非NULL函数。默认async只消费 `9004015e/1000/1001/1002` 和 `92850750/type1`；显式HDMI profile再支持下面两种严格控制包，显式audio profile再支持 `9061003c/0020/002a`。sync始终真实报错。原应用 allocator、`/dev/uipc`、send/rcv/free 全部保持原样。没有应用导入槽/指令修改、原PUB模块加载、bootstrap/tools改动或固定地址ioremap。

## 构建与复核

在项目根执行：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/dmm-audio/build.py
PYTHONDONTWRITEBYTECODE=1 python3 source/services/display-control/build.py
PYTHONDONTWRITEBYTECODE=1 python3 source/services/cp-capid/build.py
PYTHONDONTWRITEBYTECODE=1 python3 source/services/cp-capid/build.py --verify-launch-root runtime/prepared/root --kernel runtime/imports/dev/vmlinux.bin --display-generation "${A7M5_RUN_GENERATION:?set the actual explicit run generation}"
PYTHONDONTWRITEBYTECODE=1 python3 tests/cp-capid/test_build.py
```

输出只在 `runtime/research/mp-cp7-impl/cp-capid-build/`；audio继续在 `runtime/research/dmm-buddy-impl/`，CP6/buddy输出保留历史，主batch须使用本轮CP7artifact来源。构建使用独立 prepared 小树，不执行 `modules_prepare`，不改共享树；读取实际 stream2 v2 header/Module.symvers/模块并固定其 SHA `81248dd036673bee86dfc1db9cc9f9f2ff7437da059c70832f895c3cc52da91a`。模块链接输入及actor probe必须匹配supplier receipt；主并行更新的非链接selfcheck/build helper差异单列为未核通过，`stream2_full_source_receipt_current`独立记账，等主统一刷新。所有 UND 及 stream2 的 UND 都必须是普通、无namespace导出；不靠本模块GPL声明绕过原OSAL继承的proprietary taint。

源码分工：`core.c/.h`是native与host共用的业务及单一交付代码；`hdmi.c/.h`是可读本机对象图及setter/getter；`dmm_audio.c/.h`按独立profile核实实际音频provider身份并路由事务，不另建allocator；`device.c`接原OSAL、实际stream2五API与音频两个普通API、当前actor和只读诊断；`assets.py`保留八项runtime摘要及两项host ABI摘要；启用audio额外核精确音频ko文件；`actor_abi_probe.c`不链接入模块。

## 必填参数与生命周期

| 参数 | 要求 |
|---|---|
| `ui_memory_only` | 必须显式为1 |
| `model_tag` | 必须为`cp-capid-native-empty-ring-v1` |
| `table_offset` | 主监督器明确分配的stream2窗口内整页offset；默认`~0ULL`拒绝，不提供guest地址默认值 |
| `hdmi_profile` | 缺省 `capid-only`；主v38需显式 `disconnected-control-v1`，其他值init拒绝 |
| `dmm_audio_profile` | 缺省 `disabled`；显式 `functional-audio-unit063a-v1` 才启用真实0020分配/002a查询，其他值init拒绝 |
| `display_profile` | 缺省 `disabled`；显式 `display-control-ui-v1` 才路由92840747，其他值init拒绝 |
| `mp_profile` | 缺省 `disabled`；仅显式 `virtual-ui-sparse-models-v1` 注册MP路由 |
| `mp_boot_byte` | 默认 `-1` invalid；只在MP启用时要求显式0..255，本轮使用0 |
| `imaging_profile` | 默认 `disabled`；仅显式 `virtual-ui-imaging-config-v1` 接三项有限参数，dirty待处理不清除 |
| `cec_profile` / `cec_initial_power` | 默认 `disabled/-1`；`virtual-ui-cec-power-v1` 要求显式初态0，独立控制对象/desired/applied/GET读回，不表示物理CEC通讯 |
| `release_profile` | 默认 `disabled`；`virtual-ui-release-lock-accept-v1` 必须绑定MP稀疏／display，实际库存守卫后仅受理403d/mask8000/on1；原15槽及仲裁／资源完成未验证 |
| `selector_profile` | 默认 `disabled`；`virtual-ui-selector4037-v1` 另需release/MP/display，仅受理selector12的16B本地flag/token事务；tail、事件consumer与下游token应用未验证 |

DT model必须精确为`A7M5 isolated QEMU bring-up`。kernel release/vermagic、八项原资产和stream2真实reservation/page/lease守卫均必须满足。模块init实际用`kernel_read`和普通`sha256_update/final`哈希八个文件；不存在fixturehash参数替代内容。v2的guest八文件hash已在v36执行；v3新增对象/业务尚未guest验收。build与host launch同时固定appFw SHA `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`、Dataflow SHA `c6bff2706de1ddf9217139c75e229902deb1279220baa1b9e96432addf30b616`，共10项host内容门；runtime仍保留原8项；v4启用audio时另外核绑定的 `/usr/kmod/a7m5_dmm_audio.ko`，与DMM自身8项原资产守卫分开记账。文件摘要不证明运行中Image/已加载模块text一致；上面的host内容门只核读实际kernel/root及候选文件，尚未接入任何launcher，后续真正启动前必须再由受管launch消费该门。

注册前`__module_get`自己；成功后永久驻留，无exit/unreg/卸载控制。注册失败只release未publish lease、归还自己ref，不清其他provider。首次CAP回复enqueue前`cap_publish`，之后即使send失败也不release lease；HDMI交付不publish或占用该表。生命周期结束限定为整个隔离VM正常QMP退出，原AP teardown未验证。

## 业务与所有权

- 单一`0x4014`真实stream2 table；init实际全零写入并写header `{1024,0,0,0,0}`，真实读回确认records为0。
- 首合法CAP1000、显式HDMI控制请求或成功audio分配/查询绑定当前im/im.elf线程组的TGID、mm/leader scalar cookie、两start time、self_exec_id；其他actor拒绝，同线程组线程允许。名字与scalar是受控原AP合同，不能当作恶意caller认证。
- phase：BOUND→ADDRESS_SENT→STOPPED→HEADER_SYNCED→ENABLED。1001仅在本有限模型producer/borrower refs均0时成立；没有producer或图像buffer API。
- HeaderSync只检查有效前36B，4096B尾部不要求0；真实写20B `{1024,1023,1023,1023,0}`，双读比对后形成24B回复。1002再双读确认空环；RP==WP，首次“有记录”判定保持false。
- CAP回复按真实source qid原valloc分配16/8/24B，HDMI分别12/36B，wait=0；原setsource、high8 send。两次stat必须显示空队列且无async/broadcast/sync callback。stat可能创建队列，不是owner pin；仅在当前请求窗口发，不保存未来任意队列。
- enqueue成功才commit并按request qid原free一次。未enqueue失败释放未发reply并rollback真实20B前像；enqueue后不撤回、不重发、不rollback。free失败或读回不确定进入quarantine。
- 所有错误保留输入内容，返回真实错误，无空ACK、无不存在的PUB fallback。域外目的地址仅拒绝当前调用、不绑定owner、不修改表/phase，不隔离本表，首域外拒绝单列保存；同一建模目的地的协议/顺序/owner及事务完整性失败仍fail-stop。原MPR错误分支不free输入，不能声称清洁退出。

首事务失败ledger永不被后来拒绝覆盖，保存实际ptr/qid/source/actor/owner、原始截取按known shape限制为12/24/36B，只有 `9061003c,size40` 读完整40B（保留主40B/HDMI坏长度修复），allocate/send/free/rollback/publish rc和published状态；后来拒绝仍属caller、逐笔写kernel log，同时诊断保留last。pointer是证据地址，未冒称拒绝后仍有livepool pin。native atomic/reentry首拒绝另存不可覆盖记录。无需、也不提供重试释放这些指针的API。

## 显式本机 HDMI 控制对象模型（v3）

源依据为 [stage-015a完整报告](../../../runtime/research/cp-mpr-stage-015a/2026-11-07_CP-MPR-stage-015a-report.md) 与 [v37报告](../../../runtime/research/cold-sequence-v37/2026-11-07_cold-sequence-v37-report.md)。11张真实实体state的+4c共享premium handler是实现标量语义的依据；不复制CP虚表、不调用Thumb。`0x1000c`是inner len12/tag1合成word，不是unitID。

显式profile在kernel静态`cp_state` BSS中实际创建7个有范围/owner/generation的对象：manager、Disconnected current-state、shared、parameter wrapper、parameter、ADF format、route inventory。4条对象指针实际绑定，逐条先比较owned地址/大小/owner/本CP代次，再解引用。控制对象不使用stream2 cap lease；generation=1限定于该不可卸载CP实例，owner是实例地址，不能跨实例复制或重建复用。actor绑定与CAP共用，但控制业务不要求CAP某phase，也不要求ADF先于premium。

| 端点 | 严格输入 | 实际效果及回复 |
|---|---|---|
| `909a015a` | raw12B：2500/0102/len12/tag1，完整u32参数0..2；native source在81cf6000..81cf6fff | 写shared.rawPremium及parameter.premium_selector（raw1→1/raw2→2/else0），独立getter再读；raw12B 2500/8102/12/1/result0 |
| `9058003f` | wrapper36B：embedded reply-id==native source，magicA0、count1/total36/cursor24/end36；+14四字节任意；inner2004/0304/12/1/u32格式0或1 | 完整4B format写及getter读；回复36B wrapper，reply-id0、保留0、inner2004/8304/12/1/result0 |

路由inventory来源是显式profile创建的 `CP_ROUTES_EXPLICIT_EMPTY_EXTERNAL_V1`：本代known=1、count/capacity=0、entries=NULL、connector=Disconnected。读回从实际count和connector计算scratch.active；只准inactive且guard244/246、mask、aggregate、notifications及cached路由字节均未改的分支。active、未知、绑定损坏、非空inventory一律fail-stop。没有调用或假执行b0d3e2e，也没有跳过条件硬写ready。premium与ADF独立重复设置都实际写读。

两个新业务与CAP共用唯一native交付函数：真实queue shape两查、valloc/setsrc/send；成功enqueue才commit且request target原free一次；发送前失败恢复真实标量前像并按reply queue free未发reply。失败输入仍属caller，首失败ledger不覆盖；对象损坏导致无法核实rollback时记control_uncertain。enqueue后free失败保留新值/commit、隔离并永久pin，不能假称回滚或clean。控制诊断显示对象绑定/owner/gen/范围、state、route来源/count/active/mask/notify、写读计数和交付ledger。

native CP ctor/binder未执行，物理HDMI state未验证，不产生connected、ready、frame事件；不生成CaptureID、buffer、handle或新producer。v3仅source/host/cross候选；需主v38显式profile实际消费后另记guest结果，不回填v2/v37。

## 显式原生音频分配与查询（v6，ABI3）

先加载并验证 `a7m5_dmm_audio.ko`，再加载CP capid；v6使用两个普通音频静态依赖，不调用GPL-only `__symbol_get`，即使profile关闭也保留该模块加载顺序。关闭时9061仍走原域外拒绝，不触碰音频allocator。唯一public注册仍在本CP模块；DMM不reg/unreg，不占CAP表，不改HDMI对象。

音频ko须放在 `/usr/kmod/a7m5_dmm_audio.ko`。CP init核该文件尺寸/固定SHA，再通过普通 `a7m5_dmm_audio_identity` 核ABI3、80B identity、非零本实例代次、精确owned-pages/assets/resident flags `0x0e`、实际DDR base页对齐且全`0x402000` span位于`[200000000,300000000)`、slot2、wire200300/owned201000和精确model。每笔事务重新核同一identity，ABI2、旧reserved bit、坏range/span/alignment/代次或bind后base变化均拒绝。页由`alloc_pages_exact`真正持有；不claim System RAM资源树、不受原root21常量限制。module文件SHA不是loaded-text attestation。

| 请求 | 严格source及正文 | 真正效果 |
|---|---|---|
| `9061003c/0020` | AppFw动态 `81cf6000..81cf6fff`，完整40B；unit+4=63a、wait+0c=-1、options+16:u16=1、其余原builder字段含末4B为0 | 实际分配/映射/清零/全范围读回自己的lease；真实handle/代次及N1/40B8020，unit+10/handle+c/address+18/size+20 |
| `9061003c/002a` | ICDT动态 `82826000..82826fff`，完整40B；handle+8，其余字段按原ICDT builder为0 | 查同owner已发布handle的真实slot/generation/instance/serial/view，返回802a/N1/40B；不分配、不改buffer、不发DMA |

两类source门独立；无效、stale、未发布handle及0021/0022返回真实错误并保留caller ownership，不发负reply或空ACK。已发布lease常驻到实例结束。40B尾零只是原builder格式约束，不将v38缺尾日志补成现场观测。

CP原actor、quarantine、pending和同步拒绝均在桥之前；DMM再次核当前live actor和原OSAL metadata。`a7m5_dmm_audio_transport`返回本笔完整record，CP映射其实际allocate/send/request-free/reply-free/unmap及published状态，不另读last。CP重入guard借用到同一同步调用，enqueue前发现parent故障则真实释放未发reply并rollback新lease；query失败从不释放已有lease。enqueue后request-free失败保留published reply/lease，不撤回，不重发。

host综合用例在同一fixture完成CAP四步、HDMI两设置、两次真实audio分配和三个metadata查询，并核原CAP header、HDMI值、全40B reply、真实消息receiver-free及音频双映射字节。失败集覆盖两类source、完整尾字、identity变化、stale/未发布handle、每一交付错误与跨桥重入。DMA/codec/播放/原AP消费保持false；未来真正搬运才验AP源span、DMA alias及CP声音终端。

启用audio的host启动内容门在原命令后加 `--dmm-audio-profile functional-audio-unit063a-v1 --dtb` 及本次实际DTB路径；同时核精确audio v3模块、DMM原件、原kernel配置/普通allocator导出、隔离model、实际4GiB DDR与initrd边界，并校验现有reservation语法/不重叠。无需新增固定audio memrsv或预设PFN；实际base只由guest buddy分配并通过identity/日志读回。`tests/cp-capid/test_build.py`在本机fixture执行四种profile组合与正负内容门，不启动VM。本任务不改tools/probe。

原P1 API063a→0700正常首片为`0x200300`；十条`0x10000`属于API04bd→063a，旧“AP短源”推断已更正，见[原AP span证据](../../../runtime/research/ap-audio-span-batch/README.md)。实际PCM16 L仍未知，codec/DMA/声音终端消费保持未验，不阻塞当前scratch allocation/query。

## 显式display组合（v6保留v5业务）

v6普通静态导入DMM两API和display两个API；**即使两个profile均disabled，也必须先加载两个provider**。原OSAL及stream2等基础依赖就绪后，顺序固定为 **dmm-audio → display-control → cp-capid**。真实ko分别部署到 `/usr/kmod/a7m5_dmm_audio.ko`、`/usr/kmod/a7m5_display_control.ko`、`/usr/kmod/a7m5_cp_capid.ko`；host gate始终核三者实际文件摘要/尺寸，CP init始终核两个supplier ko文件。原八文件runtime门和十原件host门不变；三个候选module是额外独立内容门。

DMM用 `isolated_only=1 model_tag=functional-audio-unit063a-v1`；普通exact-pages分配真实连续`0x402000`，无需audio固定reservation。原pool21 base `222000000` / bytes `10d00000`只保留为原证据，不限制正常buddy物理placement。旧模型与失败保持在pre-buddy历史。display用 `ui_memory_only=1 profile=display-control-ui-v1 generation=<本run显式代次> public_owner=0`。代次由主选择，没有默认值；host gate用 `--display-generation` 核uint64非零范围，并把同一参数元组写入收据。实际加载后原diagnostic的generation必须等于该收据；host收据不声称已经核到guest参数。display不得注册第二个public表。

启用CP `display_profile=display-control-ui-v1` 后，`receive()` 在读取CP metadata、拿CP mutex或设置CP transaction_task之前，仅将 `92840747` 交 `cp_display_route`，后者按transport selector调用 `a7m5_display_control_send/sync_send`。纯C `cp_dispatch`亦复用同一首路由。display负责自己的native body/source/actor和trylock/reentry，CP不预free、不复制、也不更改display消息；display返回码原样返回。display事务不修改CP last/phase/owner/counters，详情看其独立 `/dev/a7m5-display-control-state` 与日志。关闭时92840747按既有域外拒绝，截取最多28B，不quarantine其它服务；9061完整40B门和HDMI坏长度边界保留。

原十命令中四条业务同步等待仍经public.send，display按原valloc/high8 send回12B；public.sync_send为borrowed ABI，display真实拒绝而不free输入。其余六条真async没有额外ACK、ready、connected或frame。未知source/命令只按display自身合同拒绝，不隔离CAP/HDMI/DMM。已发布reply后的失败归属仍由display完整ledger保存，不映射成CP表损坏。

锁顺序：这条入口不同时持有CP/display锁，故普通CP序列与display自身trylock互不误报；display同任务递归由其先于trylock的检测终止，其他线程竞争只返回busy，不置同任务fault。CP或DMM自己递归原CP事务仍按原规则fail-stop，未放松。高8回复由原OSAL本地队列处理，不重入public。host用同一fixture实际链接display C核心、模拟两个native exports，覆盖十命令/四回复/六无回复、坏source/actor/sync、既有值回滚、已发布free失败、display→display递归、有界pthread竞争以及CAP/HDMI/DMM交错；它不证明guest锁或原AP运行。

内容门新增 `--display-profile disabled|display-control-ui-v1`，并始终要求 `--display-generation`；启用audio仍须实际 `--dtb`。门同时重核三个模块源码收据、两个supplier build receipt摘要、实际模块SHA及ordinary exports，并要求三个已部署文件与候选逐字节摘要匹配。正例覆盖四种profile组合；负例覆盖三模块篡改、原件篡改、缺/零/溢出代次、display supplier源码变更及非空export namespace、DMM DDR/原kernel配置/普通exports与identity失败。主launcher尚需接此门和记录实际load参数，本任务不改tools/probe，也不启动AP。

## MP sparse publication（v7）

模块参数与host内容门分别是 `mp_profile=virtual-ui-sparse-models-v1 mp_boot_byte=0`、`--mp-profile virtual-ui-sparse-models-v1 --mp-boot-byte 0`。启用还要求已绑定 `hdmi_profile=disconnected-control-v1`、audio与display profile、同实例真实音频identity、七个原HDMI控制对象和stream2 lease；host门继续要求实际DTB及显式display代次。没有第二module/EXPORT_SYMBOL/public注册。

原八件runtime门保留；MP启用时额外核 `/usr/lib/libMpApp.so` 528056B / `7842f8f20e837bd3ac3cb8bac10b0ce20678b74dcff60c828a6e2f98c1f39ea1`。build固定十一件原件，host launch默认核十件、MP开启核十一件。registry/workspace、两个4KiB缓冲区和no-frame source均在heap；新增唯一kernel import `kmalloc_order_trace` 亦须普通无namespace导出。

仅 async `929009cf`、source `831f09d1`、exact8B `{0,8}`。同CP mutex内，核完整actor的TGID/start/boottime/exec/leader/mm；MPS/MPC identity绑定音频随机instance、stream2 lease generation与同owner leader cookie，不能只比较TGID。model7源每次检查无frame/held buffer，双读导入 `MPS_FUNCTIONAL_SOURCE`、实际owned resource、revision与全8B known bitmap。其它八项保持UNREGISTERED；full12原九opaque守卫不变。

独立分配4B internal op3并由同body metadata核size/source，先在control副本上预消费；置fullsync flag后双读registry并编码独立55B缓冲区，原valloc另分配55B reply，原source setter、独立读回、两次实际queue shape检查与完整资源重核后，原send发 `831f09d0/source929009cf/type1`。成功发布后，在**实际同一control对象**直接调用有限 `mpc_consume_op3`，执行初态1→4、取消、空sweep和双读比较，真实free internal，最后才free外部8B request。

v43队列修正只用于MP：原RAM的last/first-failure均为 `queue={0,1,0,0}` / effective rc=-1018，原send未调用。原 `libMpApp:11278` 长期receive `831f09d0`；原kernel `osal_rcv_msg_tmo` 的单次flag4 waiter也计入status第二字，不要求CAP临时replyqueue的四零形态。MP只准 `broadcast=sync=0`，且 `async=0`（空窗或真实queued backlog）或 `queued=0 && async=1`（单waiter形态）；多async、queued+async、广播和同步槽均拒绝。status首字是链节点数，无容量/可用slot语义；真实native send仍决定投递结果，不清旧消息、不限制或伪造容量。两次stat可随原receiver自然变化，不把相同四字当owner/generation pin。该形态检查不能区分单个任意callback和原waiter，安全边界仍是本机隔离profile、固定目标和原actor/资源守卫；无恶意callback认证保证。原stat rc、guard rc、valid、raw16和四字同时写native log及last/first只读诊断，未调用/失败不把零buffer当已采样。离线证据、集中host/cross/content结果及source freeze见 [v43队列交接](../../../runtime/research/mp-v43-queue/README.md)；旧v43失败和CP7旧module/收据保留，本次新guard尚未原AP验收。CAP/HDMI/DMM/display的guard与默认MP disabled不变。

4B internal、8B request和55B reply是三个不同native对象；`internal_enqueued=0`、`direct_consumer=1`，不声称内部OSAL enqueue或原RTOS线程执行。未publish失败释放自己可信的未发对象，并通过registry双读核flag回滚；失败non-NULL分配/alias保留uncertain且不写不free外部input。publish后不回滚、不重发；control/internal-free失败保留外部caller所有权及非零rc，原sender可自行free。只有全部control/internal-free成功才尝试外部request free；该free失败保留UNCERTAIN，不假称已释放。

MP故障只隔离MP，不污染CAP/HDMI/DMM/display；disabled和未知qid仍按域外拒绝。诊断保留last/first-failure所有权、native alloc/send/free rc、control前后state/revision、flag、model mask和staged字节；staged不是AP消费证明。独立host receiver用实际SOCK_SEQPACKET消费55B并free，另测32种故障、source/完整actor、短body、fork与同进程多线程。原CAP四步/HDMI/DMM/display保持同批回归。

2026-11-10：同一 `virtual-ui-release-lock-accept-v1` 新增原40a5通知查询的有限分支。该新虚拟owner实际分配15个自持活动槽，逐一写0并读回15次、known mask7fff；本profile没有槽激活API，所有非零/unknown槽继续拒绝。只在同actor/lease、MP/显示/音频身份、无producer/borrower、精确12B type5/40a5/source80020002及原实际payload0齐备时读取这15槽，按原b6ecdfa的全不活动分支选index0，不在130c通知mask内，因此只真实free原request，不分配/发reply、不清release mask、不提升resource_completed。不是从原CP constructor、26项4037、CAP表空或MP无帧推定物理idle；其它激活/优先级/通知分支尚未实现。

原 `025712` 已实际消费40a5：rc0/free0、无reply，后继新12B403e在原send处拒绝。现按原 `b6ed5a8` 的顺序，为相同虚拟owner分配六个u32 requested control（logical IDs0/4/1/6/7/8），全部有known和初始化读回。仅显式profile、实际AP/source80020002、原12B/type5/403e和本次payload010f0100、实际15槽inactive库存齐时，先逐项写0并读回，再记录AP priority/reset request/cookie，发送原 `b6f0d8c` 定义的16B/type1/403e/cookie/f000/ffffffff阶段回复，真实释放原request。`ffffffff`来自原固定指令，不是本机库存求得的idle掩码；f000不是资源完成。仲裁tail以同owner待处理记录保留，`resource_completed`和旧cold deferred403e完成仍false；不发D013或其它ready通知。失败前发布则回滚，已入AP队列则保留状态与quarantine，不能装作撤回回复。

op3完成只表示CP有限control消费；CP state4不是Normal2、final-screen或拍摄ready。原AP收到type1后自行local event4→AP state3；其enter的两份 `00910040` timer create/bind/start和 `00910042/selector0/op0x20` 真实clock必须由已加载原utimer消费，本模块不加timer、不补event4。本轮尚无原AP消费证据。

## 只读诊断与验收边界

`/dev/a7m5-cp-capid-state`权限0400，每次open生成独立快照；只读真实table双读、lease/generation、phase/counters、最后请求、首失败和context拒绝。reader不参与actor绑定；普通请求串行等待mutex，诊断争锁不会被误当reentry。设备没有write/ioctl接口。

host测试直接链接实际stream2 lease core，用同一memfd的两份MAP_SHARED映射，执行共用交付路径、真实owned消息分配/排队/receiver free、失败注入与前像rollback、published故障、四种队列形状、fork/thread/exec代次拒绝以及publish后release拒绝。host消息header模型不是原kernel执行。跨构建还核两个callback relocation、actor/lease布局、vermagic、普通exports和八项SHA；另有实际变更CP文件的负对照。

v36已执行guest八文件hash、实际lease/vmap写读及原OSAL四步回送，当轮后继SIDB六字节身份读取失败；主v37又已实际SIDB返回6、原媒体96B native0/空列表与CAP四步pass，唯一fatal为909a015a发送失败。v3本轮不重跑未变CAP VM，也不把host新端点通过写作v37成功。原AP末次reply free返回、完整CP/主页/MENU、物理ASIC、拍摄及AP teardown保持未验。host构建收据自身仍不包含VM结果，实际验收另见validation。

## v121：帧族边界（2026-11-09）

原 AP 实测（`ap-batch-v79-20261109-154304/154645/155004/160046`）证明本模型的三个"已证契约"比真实设备窄，且**任何一条 `cp_record_fail` 都会把整个 CP 状态置为 quarantine**，其后全变 `-1020`。因此把"未建模但结构自洽"的帧改为**回显**（同尺寸、命令字位置 1 的响应位），只保留有实测语义的分支：

| 帧族 | 已证/建模 | 其余 |
|---|---|---|
| HDMI `0x909a015a` | 12B inner 帧（0x0100..0x01ff，0x0102/0x0109 有值域） | 更大尺寸（实测 16B `0x0101`）原样回显，不做 business 写读 |
| ADF `0x9058003f` | 24B 头 + tag `0x2004`/cmd `0x0304`（format 写读） | 其它 tag（实测 `0x1000`）整帧回显；`inner+4 == size-24` 仍强制 |
| CP app 族 `0x90580000..0x905affff` | `0x9059000e` 的 tag `0x2001`/idx 1 | 其它端点（实测 `0x905a0048`、`0x90590818`，tag `0x1000`/idx 2）由同一 `cp_app_dispatch` 回包 |

回显不写入任何 business 状态（`control_after` 保持原读回前像），因此 `physical_*`、`downstream_applied`、`resource_completed` 等标志全部保持 0。host 用例：`tests/cp-capid/hdmi_cases.h` 的 `adf_echo_cases`、`hdmi_echo_cases`、`app_channel_cases`。

同轮 `release_lock.c` 允许 AP 在注册 MP 模型**之前**持有/释放 CAP 记录：`!mp->bound` 时 `guard()` 只做 `state_read`，`inventory()` 只做两遍真实 CAP 表读取并记入 `inventory_unbound`；`cp_release_inventory_guard` 的不变式改为 `no_frame_reads == inventory_checks*2`、`table_bytes_checked == (inventory_checks+inventory_unbound)*(2*(CP_TABLE_BYTES-20))`。host 用例 `release_before_mp_bind` 覆盖"先无 MP 释放、后绑定再释放"的共存。诊断行新增 `unbound_inventories=`（`M5_RELEASE_LOCK`）与 `release_unbound_inventories=`（`/dev/a7m5-cp-capid-state`）。
