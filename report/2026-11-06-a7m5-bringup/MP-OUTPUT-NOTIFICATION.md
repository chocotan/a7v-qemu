# 原 MP GUI 帧更新与输出信息

原 GUI Bitmap 已由软件 GPE 真实处理并读回内容变化，但当前 `A7M5_DISPLAY_COMPLETED=0`，主页／MENU 尚未验收。后续发现原固件正在消费另一段完整的帧更新链：FBRM → ExternalOSDIF → libMpApp → MP FinalFrameBuffer。旧 VDT 适配器尚未实际消费，不能把其 host 通过提升为当前原 LCD 已接通。

本记录基于固定原 ELF、被动硬件断点和保存 RAM 的只读解码。没有写 MP 状态／ready／掩码，没有发送 LIRO type1，也没有补 CP 成功消息。实际输出信息 producer 的源／协议闭合后才进入实现。

## 当前实际运行

| Run | 实际观察 | 原结果／收尾 |
| --- | --- | --- |
| `052409` | 新 GPE 消费 Fill／Flush 2 笔；先784B MP更新导致已绑定但未fullsync，随后403d库存误要求flag1 | 原wrapper3288断言；双RAM保全；owner477833 QMP0／无host信号 |
| `053535` | 原6笔 Fill／Flush，均free0／rc0；GPE bank读回307200非零B；无原assert | 首帧超时，LCD0；owner833254 QMP0／无host信号 |
| `053809` | 原6键边沿，ENTER令scr0076→dlg_med016；原10笔GPE任务free0／rc0；bank读回614400非零B | 输入owner正常close／held0；LCD0；owner834512 QMP0／无host信号 |
| `054945` | 原libMpApp 32个断点命中，逐次原16B机器码核同；真实GUI消息／状态／虚表链 | 调试器detach、0剩余断点、无trace error；诊断主动OriginalFrameTimeout；owner840292 QMP0／无host信号 |

`053535` 和 `053809` 的 GPE bank 全SHA分别为 `564f12be8ebed9e1ec309d165e33e94a7fd11e0a4db2eed1c55345d6ff57e947` 和 `cf9433be963f681cc1b4974620b03f5bd4a7affddc926e228d858127c3f59163`。非零字节证明 Bitmap 内容变化，尚不等于可读页面或最终 scanout。

403d修复与先前失败分别见 [GPE-QUEUE-AND-MEMORY.md](GPE-QUEUE-AND-MEMORY.md)。新合法flag0/INIT分支已有真实784B-update→release→fullsync的host红绿验证；后继run越过旧断言，不把新的调度顺序自动当作该特定分支的native命中。

## 固定身份与原帧路径

- libObj SHA256 `80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768`。
- libMpApp 528056 B，SHA256 `7842f8f20e837bd3ac3cb8bac10b0ce20678b74dcff60c828a6e2f98c1f39ea1`。
- 原页表root由固定appFw机器码指纹与PTE独立恢复，保存内存只读；内核root另用原停止PC机器码核对。没有把只读校验mmap当作可执行bias。

实际链如下：

1. 原 `GraphicsEngine::drawFramebuffer+183e90` 执行真实Screen／Sprite／GRM绘制；Window结束调用原GRM renderer虚表slot30，目标 `120080 GraphicsContextGRM::swap`。
2. `120080 → 100588 → ff8b8` 在原 FBRM 内交换 Bitmap，真实分配16B InternalMsgUpdateRequest，source／destination均 `8288076c`。原 framebuffer配置信息和owner没有改写。
3. 原 `ExternalOSDIF` 线程 `ff3a0` 经 DataflowInfraReceiver 消费该队列。`ff274` 按原source分派，`ff168 → ff0a4` 实际分配16B `NotifyGuiUpdateToMpApp`，source `8288076c`，destination `831f09d1`；header u16=1，更新序号／layout／三个flag由原request复制。
4. 原 `libMpApp::190c4` 收包，`18788` 将这个原source+u16=1分为kind0，`19054` 经当前状态的真实handler处理，原loop随后free消息。被动原wire已保存，不能用新造相同字节替代这次消费。
5. 原状态机实际经历 `MpStateInit`（vptr8bca0）→`MpStateWaitingCompleteModelSync`（8bf28）→`MpStateNormal`（8bd78）。标签来自固定ELF RTTI；控制行为另由原虚表和函数核定。没有按类名推断它已拍摄／显示成功。
6. Normal的kind0 handler是实有member-function wrapper196c4；保存对象里的 `{fn=0x48,adjust=1}` 经原Itanium ABI落到Normal虚表slot48，即 `1a970`。该函数保存GUI更新并触发原finalizer。`18724 → manager slot30(18310) → bound slot40(171e4)`，仅在原pending bit1时回调 `17b4c → 173cc`。
7. `173cc` 只有在当前输出mask与原layout目标相交时才调用原 `GRM_screenGetOnBitmap → ConvertGuiBitmapIntoFinalBitmap(19ec84)`；之后经原 FbmSetOutputDevices／FbmSetLayoutInfoOffScreen／FbmGetOffscreen／FbmUpdateScreenForMP。它不是直接走旧GUI Proxy→VDT ticket入口。

原输出初始化也已复核：`19708` 读取原只读datum605a8的 **u16=0x000b**，由原16658映为7再传 `FbmInitializeOutput`。最初“可能初始化掩码为0”的候选已被原数据与指令否定，没有据此修改配置。`605a8` 后紧邻字符串，不能把相邻4B混读成参数。

## 输出设备表的真实来源

原 `173cc` 调 `4b958(..., sub1821c(render_info),5,...)`。`1821c` 返回 `render_info+0x260`，该处是5×28B条目。`4b958` 每项必须同时满足 byte0／byte1，才把该设备bit并入当前输出mask。初始化构造18094会清这个数组，但构造零不是后续输出状态的证据。

机器码定位出的真实writer为 **181e8**（有设备index上界检查，精确复制28B）；唯一直接调用者 **19328**。19328 调 `mpgrm::FbmGetNotifiedOutputInfo(19b528)` 获取 **5×20B** 原输出信息，然后按设备映射组装28B条目、比较旧值、写回并设置变化标志。因此这份表不由MP model2直接生产；本轮没有扩model2或修改其库存。

`FbmGetNotifiedOutputInfo → 19b210` 从原 FinalFrameBufferManager读取实际通知cache。原CP事件线程 `MP_GRM_CPEVT_RC` 的真实FP链为 `libObj+19df48`，函数19def0在 `828809be` 收包、复制256B至owner+70、读取原source、free原请求后才调用19ddf4。19ddf4严格区分 source **9080003b** 的CP事件与同828809be的内部事件，分别落到 **19d878／19dc7c**。19d878要求body首u16=1，置owner+190标志并调原callback；不是仅看这个标志就能恢复输出。

后续原机器码闭合了数据归属：`19ee10 → 19f144 → 19d864` 返回同一个接收owner的 **+74**，恰为已复制消息body+4的100B数据；getter同时清“有新通知”标志。`19b2a0` 在原锁下把这100B实际复制到FbManager+49b0，再调用已注册callback。`19b328` 注册callback时若已有通知也会消费原数据。因此数据与dirty通知在同一原OSAL body内，不能用一个空u16=1事件代替几何内容。内部1001路径的19d4f4实际是EventFlag::Wait，不是CP几何查询；这个候选已由原代码排除。

## 验证与未完成项

已完成源码／原ELF身份／真实GUI消息消费／原状态机推进／实际GPE Bitmap变化。原LCD scanout、拍摄主页、MENU和物理ASIC／LIRO仍false。

新增显式 `software-owned-queue-panel640-v2` 实现上述输出数据的有限虚拟模型：固定output0两使能标志1、raster640×480，其余设备不启用，未知／保留字段按明确虚拟策略0；不称为Sony物理CP格式恢复。它先要求原非flush任务及flush实际成功、display资源pin有效、同pid原receiver单async／无broadcast／无sync；未注册接收者则延后。通过原OSAL分配256B buffer、复制模型数据、source/size/全字节读回、再次核receiver后发送，只有send0才记一次enqueued。分配异常带pointer时保留；send失败只在仍自持时真实free，free失败保留不确定指针。没有写原cache／状态／掩码／GPE或LIROready，也没有先报LCD完成。

宿主端仅允许同轮owned VDF source精确640×480／aspect1／无EVF。首次集中 gate generation1794262992364690928已通过原19328／4b958五例、真实heap bridge的O2／ASanUBSan各2115断言、原3ELF身份、交叉构建、三preflight与两线程131 tests／21 subtests。首有界执行漏常规ELF RELATIVE数据重定位导致原19480读未映射常量，失败/寄存器日志保留，补标准loader重定位后通过；没有改模型包或原代码。

原v5 `062413`暴露路由错误：实现把 **source9080003b** 当作destination，原队列状态连续为0/0/0/0，因此严格admission一直延后，**没有发送输出事件**，仍首帧超时。原owner1582292 QMP quit0／无host信号／双RAM保全，原结果不回填。已修为分配／admission／send／未发送free均使用原 **destination828809be**，只有metadata source用9080003b。原host运输fixture也曾沿用了错误等值假设，因此新增独立有界检查：执行原19def0至真实receive入口比对编译常量的destination，并执行原19ddf4／19d864验证source、type和100B payload；旧source-as-destination必须在receive前拒绝。新路由集中复验和后继native另记。只有实际数据被原路径消费并完成原Bitmap scanout后才报告接通。

研究代码和原输出在 `runtime/research/native-media-routing-20261110/` 的 `native-MP-*`／`post-GPE-*`，原run文件保持原值。`key-lifecycle-probe.py` 的 `original-mp-frame-v1` 复用30s／32event／原code16核对／强制detach前置；五render profile host自检通过。控制socket清理补齐已有GDB调用方，先核QMP+GDB两已知socket均无listener再删除；两线程47 tests／21 subtests通过，未重建未变UI／QEMU。

## 路由修复后的原消费与最终帧阻塞

新generation1794263442711480180先过五几何例与四原路由例，含原19def0实际receive目标、19ddf4 source/type、19d864 payload偏移。原v6 `063145` 单个真实接收者queue0/1/0/0，source9080003b→destination828809be发送256B。保存RAM的原receiver复制区和FbManager+49b0 **100B全量逐字节核同模型**，原newinfo flag已清；原MP Normal态设备表output0两标志1／640×480、其他四项0，均经原页表与实际manager/action指针核读。不是只有send0。

原MP继而进入 `173cc → FbmUpdateScreenForMP → 19aa74 → 19f160 → SemLock::Lock`，实际等待id80609c。不能直接补信号量。原固定代码把lock0绑定global335ed8+18；对应completion callback为原19f300，正常来自原OSDtransfer1101事件，完成owner保持原归属。

被动v7 `065228` 在挂断点前的startup串口maps查询超时，无trace成立；按serial latch不再发新guest命令，双RAM保全／QMP0。改用既有经过身份校验的display padding owner日志导出libObj bias，命中时仍每次核原code16；不改普通RX-map解析。v8 `065651` 已核lock→unlock→lock，但采集大参数时被共享单读512B上限拒绝；原失败、实际detach/0breakpoints/QMP0保留。v9 `065839` 改为暂停时多次≤512B有界读取，实际得到lock→unlock→lock→submit→before-send→lock，共6命中／无trace error／实际detach／QMP0。

原v9真实request **source828809bd→destination828009b6、2176B、u16命令1100**，原before-send分配仍自持时捕获完整wire；observer没有消费／free／reply／signal。first-vector有效长度0x834，后面的运输buffer余量仍为原opaque字节，不能把旧stack样字节当有效layout。原wire unit字段406；原FinalFrameBuffer实际memoryspace也为handle406与407，物理base241e431a0／241f6f1a0，size12c000、两Bitmap各96000 B。通过原mpma分配与mpbmp getter说明其是真实资源句柄，不将零地址字段改成任意GUI地址。

两个最终Bitmap 614400B均全零，独立SHA同34c69899504b36f13e8b22120cf0fd894e61fcd6b046fb8535b79cc491fa3b3f；原GUI bank有非零变化，二者不能混报。原libMpApp renderer `GraphicsDraw` 的真实两个u32读回 **engine1/core0**，原libObj1a09b0/1a0c50/1a1008确实把其作为Gperm参数透传。当前receiver仅80820884/GPE0，原GPE1 queue80820885仍无人消费，是实际最终像素缺口。

新增显式 `software-dual-gpe-panel640-v3` 以同一严格decoder／原OSAL收包free／已验栅格mutex处理GPE1，记录engine而不冒称物理ASIC双engine调度；v1/v2默认仍拒engine1。共享计数用原子操作、真实两个pthread互斥像素测试与队列消息／freefault例集中核验。panel信息仍只由GPE0实际draw+flush发一次；本阶段没有接scanout1101回复或解锁，先核最终Bitmap真正被原GPE1数据写入，再实现实际像素消费后的传输完成。

## GPE1实际消费与有限MP scanout实现

双engine集中gate1794265995628887207通过后，原v10 `071357` 的GPE1 Fill实际成功，后继160B／144B参数Blit因byte73ff被旧guard拒绝，失败保持。未把它当作GPE1完整通过。固定原libgpe的mode1 normalblend路径只用field70的00ff00ff；byte73属于mode2 darker分支。对该真实144B输入运行原BitBlit控制转换，byte730／ff的全部CME控制字相同，logger／控制bufferclear／硬件提交为显式cut；原硬件像素仍false。软件单独用透明／半透明／不透明源alpha核定RGBA4444源覆盖实际像素，并拒mode2与其它byte73非零值。

新gate1794266397513056070通过后，原v11 `072032` 真实GPE1三笔 **Fill seq0 → Blit seq1 → Flush seq2/source80826152**，均free0／rc0，GPE0也继续。原LCD仍0且首帧超时，这轮只提升原GPE1有限栅格消费；QMP正常0／无host信号／双RAM完整保全。

新显式 `A7M5_ACCEPT_MP_SCANOUT=software-mp-scanout640-v1` 与dualGPE一起才可安装。源码 `source/display/mp-frame.c` 严格解原实际2176Brequest／source828809bd／destination828009b6／1100／payload长度834，当前只允许output0、640×480、无未知完成flag。它按request unit406／407匹配原sameowner memoryspace的handle、physicalbase、capacity与原Bitmap的owner／actual地址／size／stride／format，不把wire的零地址改成任意GUI地址。原资源未知／歧义／活跃flag／错format／尺寸一律拒。

`source/display/mp-native.inc` 在原资源双快照相同、**GPE1自己的**实际任务≥2与flush≥1、实际GPE1队列空且一个receiver时，持已有栅格mutex双映射读取actual物理Bitmap并逐字节比较。原request真实free成功后，用已有LCD atomic双slot／fullSHA读回发布，再核原completion队列的单receiver并分配16B1101、写source828009b6、metadata／wire读回，最后发送给828809bd。原19e1e0消费4／8字段及两个flag并调用已注册19f300，让原代码释放其OSD资源；本实现不直接signal信号量。不确定分配／free／send等失败保留pointer并停止。线程／库handle为进程期常驻，uninstall拒绝；未知port／格式／尺寸／capture或expectflag不支持。

当前正在集中核验实际捕获request＋原resourcebytes→编译decoder→原1101handler callback ABI，真实nativeconsumer host所有权／pixel→LCD读回／free→reply顺序及20项parser反例、两engine progress与O2／ASanUBSan／AArch64／bootstrap／preflight。原scanout及主页／MENU仍待实际native验收，不能将这些源码或host证明报成通过。

## 本轮失败保全清理

052409双RAM经合成文件自检、完整进程／mount／loop引用检查与前后全SHA，原地稀疏化实际回收 **3113562112 B**。053535／053809／054945六份RAM同合同实际回收 **9340325888 B**；路径、inode、完整内容、长度和mtime不变，ctime与分配块变化单独记账。两组分别不重叠，收据为 `software-GPE-failure-cleanup-20261110/summary.json` 与 `software-GPE-probe-cleanup-20261110/summary.json`。后者文件系统可用空间172556111872→181896425472 B，不把净变化与逐inode回收混算。

原始固件／完整dump／失败日志／原错误／全部RAM内容、原QEMU对照和当前launch均保留。临时patch dry-run最小原树仍在项目内，待本轮最终patch/源码合同核收后按归档原件逐文件核同回收；不整目录盲删。
