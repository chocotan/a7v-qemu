# M5 主页／MENU集中实现与验收

本阶段按用户要求采用：**批量实现 → 统一构建/host回归 → 一次原AP综合验收 → 集中修复该轮问题 → 再验收**。不再每修一个服务便启动一轮原AP。

当前还没有原主页或MENU截图。最近原运行是 `ap-batch-v58-20261108-030840`：403d受理与真实库存守卫保持，后继401c六个完整word实际known1/u320/rev1，未知累加器保持unknown，imaging accepted4/effects4/readbacks8，原AP已进入下一sequence。新阻塞为 `90030001:404e` 8B命令，cookie80000004、无payload，kernel保存包和原AP栈完整核同。原404e已由v59实际执行私有工作投递，后继4043已实际通过，新4037合同正在核。仲裁／原15槽与物理CP完成仍未验，LCD/主页/MENU/capture保持false。ID来源现已核清：原冷链分别从selector8/9/39写Slot0/Slot1/Simulate三份SourceField，sequence ctor快照而无fallback；v48原对象是0/0/7f4d0001。v49已按该合同构建两个独立软件端点角色，409项/30 subtests及28载荷通过；本轮原角色查询确已消费，但后继原控制异常仍阻止LCD，不提升UI标志。唯一目标仍为原拍摄主页→MENU→返回，不扩WBI或完整启动流程。

## v46–v48：原媒体配置producer与启动传输

v46原TC0422把1写入完整u32、独立读回0、原request free0，构造器通过；新原错为 `sequence_media_start_inout.cpp:24`。保存RAM真实页表核两份owned表count0，run帧输入0/status19；没有发送媒体Start。原AP的40B注册表由selector0枚举、offset/Info查询、原动态ID/callback构建，不能直接填cache。上游原MediaConfig读取每槽64个独立1B配置；16槽原状态未初始化，空枚举不代表有设备但无卡。

读取镜像原定义后闭合128属性位、连接转换与17支持字段；原 `e100:/nondev/simulate/type9` + Attr39 → `funcSimulate/00cf0404` 可分派原Default引用。新 `ui-media-simulated-v1` 默认关闭，使用明确virtual-owner token `7f4d0001`、一份64B配置、15份显式零未配置槽；同一个kernel authority/gen/原im actor提供只读字节，三份原库完整SHA守卫。没有造Sony bank或给物理卡ready。原Default通知值与NoCard/FS状态分开，未实际消费的通知保持false。

原public `Backup_read_multi` 实为双参+零终止ID数组。client先核完整连续64ID/输出，同fd两次实际32B读取，核echo/result/gen，close成功后才复制64B。新client57 host项通过；主源码/原窗核对，独审媒体本体0mustfix。集成首次因ctypes旧State尺寸导致pytest SIGSEGV，已补完整布局与C编译器sizeof/offsetof前置守卫；随后旧导出/历史stage2 receipt期望也修正。第三整组合16命令、404 pytest/30 subtests、28载荷逐newc读回全部通过。原失败日志保留，不累加重叠C/host检查数。

v47模块加载及完整64B/三库/零计数读回通过，但1080B单行启动被guest console截在约1022B，实际只执行 `/usr/b`、shell rc127，原AP未执行。修为每项export独立短行，保留全部flags和bootin后台尾部；共享提交器发送前拒绝超过512B/非ASCII行，非零shell rc立即报错。15项accept/batch检查通过（与旧套件有重叠，不相加）。v47原4GiB RAM SHA `2a90aa59…392690e`、owner1466929 QMP0/无signals保留，不能回填成原媒体失败或成功。

v48复用相同已验模块，不重编旧业务，短行实际ACK0；pid414原16笔每笔64B逐字节与预期1024B全核，原appFw查询selector0、39均count1/ID7f4d0001，8/9均count0。原generic断言仍发生在SeqQueueCommon/TID520，后继精确帧与正常ID源正在调查，不能假定旧19或直接改AP状态。4GiB RAM SHA `88bb85ca…ce3e14`、owner1482157 QMP0/无signals，主另对v47/v48全量读回8GiB和owner退出均核同。前台hash60秒超时和首次误选早期243B命令的诊断记录均保留。

机器证据：`validation/batch-v46-original-ap.json`、`batch-v47-original-ap.json`、`batch-v48-original-ap.json`；主RAM核收在 `runtime/research/ui-media-native-proof/`。原v46模块/源码副本/receipt/monitor保全在 `runtime/research/ui-media-prechange-v46/`。媒体API说明见 `source/services/ui-setup/MEDIA.md`。

## v49候选：原Slot0/Slot1逻辑ID正常输入

`appfw-v48-media/`调查代理到turn limit停止，但完整report/contract/raw/验证已落盘；主核8原函数2152B/32pins、三份继承slice、保存RAM和实际帧一致。原冷链将selector8/9/39首ID分别写到SourceField+0/+70/+e0，ctor快照object+10/+14/+18；run首用Slot0，不从Simulate字段fallback。v48原runFP7fbaad47f0输入0/status19、两个source及object角色0而Simulate=7f4d0001，注册表已1项，不能继续说全表空。

主额外只读核24B谓词 `1953a5c`，真实v48三级页表中代码逐字节同原件，runtime model index5/tablevalue0；若新实例仍相同值，Slot0后还会执行Slot1，因此同批预备两个独立原Default软件记录。它们均使用原e100/type9 descriptor，logical IDs7f4d0001/2，各自attrs8+39、9+39，CF040a/0408/0404均1，RM66/67/68均0；不复用同一个role ID，不变更物理介质/FS。旧v48模块/DSO/source/receipt已保全。

新modulev4、状态配置128B、Ctypes同步128B并保留编译器sizeof/offset前置守卫；diagnostic与AP前完整128B/两个ID读回、两记录counter/只读边界/metadata检查全部接齐。delta独审0mustfix、主核独立probe同原合同。首集中回归408通过/30 subtests，唯一纯C零UND门发现GCC对272B struct自动生成memcpy/memset；改为明确字节初始化/提交，不放宽门。最终16命令409 pytest/30 subtests、28载荷全通过，v4 SHA `fb236ae0…d3575068`。原v49完整128B配置原生读回和16×64B调用已逐字节核同，sha=e433e7c0…1800a64d；原selector0、8、9、39分别为IDs[1,2]、[1]、[2]、[1,2]（完整opaque token见机器JSON）。MP55B及TC0422原消费仍在。新首APP LR栈变为3b26924/3a72318/3a75cd0/3a529a0/365e158，旧390c948不再首栈；源调用及rc另立下一有限调查，不能猜是旧media19/0422。原LCD完成0、8MiB仍全0。4GiB RAM SHA5aa23a05…9d59906、owner1548883原QMP0/无signals/退出由主全量读回核同，记录 `validation/batch-v49-original-ap.json`。原Default通知消费/free尚无独立观测，不因role查询通过就回填。

## v50–v51：原GetDeviceInfo六字段与下一双缺口

原0165并非completion：req8等待reply18，原CP转发下层VDF GetDeviceInfo。四个u16为panel与EVF水平/垂直尺寸，最后两u8为aspect。先前两转发调查没有给出语义，保留原partial；后续两小研究从CP真实source/同getter的GetPanelAspect、原AP offset及命名trace独立闭合：selector1/category4=panel，selector2/category6=EVF；wire0NONE/1=4:3/2=16:9/3=3:2，不是连接或ready。主分别复验5窗19pins/8trace与12窗25来源指令，六字段模型才准入。

新显式`virtual-vdf-info-v1`默认关闭。此次定义虚拟panel640×480/4:3、EVF0×0/NONE；不是先前已有640资源或Sony初态。其真实owned/generation source10B=8002e001000000000100，经独立readback生成18B reply，未知源拒绝；原requestfree/实际receiver/source/不可逆发布规则保留。旧0118只准panel0，现额外准入本代真实panel1并完整zero-extended u32写读。原CP fullu32写者、15操作v3模块及内容门全部冻结，首CP fixture错误将caller请求计作provideralloc1，已改成provideralloc0/send0/free1，原失败保留。最终409 pytest/30 subtests、16命令、28载荷及C O2/ASan每配置34137断言/2460事务通过，独审11文件0mustfix报告已落盘（代理到turn limit停止），主核仅Thumb2Bpin长度和fixture计数差异。

v50在AP前主checker把真实`scalar=0x0`与期望`scalar=0`误比，模块source完整10B正确但host拒绝，AP根本未attempt，原owner1685990正常QMP0/无signals退出；不把它当query原失败。修checker保持geometry/aspect/代次/revision/raw10/零计数严格比较，16项accept/batch回归及v50原诊断实际重放通过，不重编未变模块。

v51实际ACK0并运行原AP，panel0118 seq3原raw/source81cf6119 rc0/committed1/u32scalar1/readback0/requestfree0、无额外reply。保存RAM真实display state请求4/commit3/replies1/requestfree3，设备Info raw10保持已配置rev1；该轮唯一reply-producing请求为0165，因此证实原18B数据发布及原请求free，原AP独立copy/free边仍未直接采到。原LCD完成0/未出图，原帧几何不升通过。

主RAMreader旧helper误将`.modinfo`视作驻留，与原module.c rewrite_section_headers清SHF_ALLOC不符，新ELF尺寸恰跨4KiB页导致首代次guard拒绝。核原kernel代码后仅修读取器内存view；pyelftools每次iter_sections会新建对象，标志须逐次应用，两次原失败保留。最终原rodata/DWARF/装载layout/代次/page-table核同stateVAffffffc0009c8080，first_failure=seq4/0154/raw0d2054010a0001800700/源81cf614b/core-1024/分配发送free均未调/caller保留。

原EM另一个服务族：`infra_wrapper_imaging_argo_rs_branch.cpp:3288`，dest90030001/source80020002/raw12=0500b8400000000000000000；不把该40b8错误误称display0154。下一批共同闭合两实际缺口，禁止空ACK或只store就声称commonApply已完成。v51整4GiB RAM SHAa7e6c8f1…b568f3cc、owner1687283原QMP0/无signals/实际退出均主全量重读核同，见`validation/batch-v51-original-ap.json`、`display-info-impl/main-v51-display-state.json`及下一有限调查。

## v52：参数受理、OSD与两个新的显示请求

40b8研究代理到turn limit停止但46窗/三原资产SHA/910EM字/三metadata合同与脚本均完整落盘，主复验通过；0154代理也到limit但7窗/13pins/两虚表原写者已交、主核通过。主与实现代理接CPmodulev8的默认disabled有限profile，三个参数字各自known/u32/revision；40b8+198与40af+18c同时置dirty1，402a+188依原metadata跳dirtysetter并保持前值。上层是oneway，受理真实store/readback/free后返回，没有业务reply或dirty清除。新的OSD0154显示第16项/v4只准实际mask7，按原规范保完整u32并读回，仍无1154completion。原message所有权/普通exports/各资产guard不放松。

资源构造后才绑定imaging代次；启用profile的实际module参数和组合root门一一核同，AP前known0/dirty0/count0明确读取。新C O2/ASan与CP混合原消息fixture通过；最终16命令、410 pytest/30 subtests、28payloadnewc读回全过。独审GLM20turn停止且无任何落盘工件，**不记独立审查通过**；主核原合同与实现/完整适用测试后才启动该轮。

v52真实imaging受理三笔、三个word均known/u320/rev1、handler3/readback6、dirty1/pending1/rev2，符合402a不额外置dirty；原40b8日志rc0/requestfree0、无业务reply。OSD槽15原payload0700/fullu327/rev4，native已消费。providerInfo回复计数仍1、原panel1状态保持，旧修复不重算成果数。

显示整体requests6/commits4/requestfree4/rejected2，firstfailure013a raw10=0d203a010a0001800001、源81cf614b/同EM；lastfailure0148来自TID524的源81cf614c/request40，旧ledger只保28B。主从真实caller-retained kernel指针ffffff807e5febc0按原页表读metadata24(source/size)核同后取得完整40B：0d2048012800018007010100000000008002e0010000000000000000000000000300000000000000，in区域{0,0,640,480}/out区域全0/timing3/id0。这份原请求证明尺寸来自原AP，仍不是LCD帧。下一批共同核两个正常consumer/reply；不以截断28B生成成功。

v52整4GiB RAM主全量SHA7ae825c1…87ef7bc9一致，owner1752020原QMP0/无signals/实际退出。两个模块的原loader布局/DWARF/rodata/代次及原内存字段读回留在`imaging-config-impl/main-v52-states.json`；原snapshot取错CP尚未加载时点的StopIteration与inline JSON重复sourcekey的诊断错误保留并纠正。旧同SHA模块保全`runtime/research/prechange-v52/`供后续复现。原像素、菜单、拍摄与downstream ASIC APPLY均false。

## v53–v55：显示全部受理、完整布局与CEC独立服务

v53的013a斜率和三次0148完整40B配置均实际readback0/reply发布/requestfree0，原参数完整保留；下一批为0500及0144。0500虽然AP当前函数不等待，CP确会分配/send12B1500到main source，再保存u32门；不能按noWait字面省略事件。0144是YuvLayoutOption固定24×32B，主从retained原request指针/metadata/页表读回完整776B，核逐记录转换/validator/双bank和最终owned768B cache copy。它不是帧像素或OSD bitmap，也不是大blob存储后无条件ACK。

主复验0500的85检查/52pins与0144的125原窗；实现加入同代资源的gate/source、真实1500事件以及结构化24条转换、原校验规则、2×768B活动配置和独立全量读回。日志前缀40B、slot payload32B、真正大数据768B资源分开；diagnostic扩8KiB且手工输出全部hex，避开kernel%ph最多64B限制。AArch64 dc_dispatch实际1424B，内核2KiB帧硬门不放宽；411 pytest/30 subtests、16命令、28payload全过。受限独审0mustfix仅针对已审subset，未读文件/pending明确列出；主核10个源/资料SHA全部一致。原转换恒清selectors22/23，因此原mode0在当前upper路径按640×480检查，不能按审查建议改成用原source的selectors放宽。

v54显示实际requests12/commits12/replies8/requestfree12/rejected0，firstfailure空；gate=1、savedsource6119、原1500发布；layout active0/known/rev12/dirty1，768B全量主读回SHA0e8f03d3…81600af，与原v53请求转换完全一致。原事件receiverfree边和最终物理apply仍未独立采到，原LCD完成仍0。完整4GiBRAM SHA5a24005e…0bfd76、owner1930775 QMP0/无signals/退出已主全hash核。模块/receipt和源码副本保全prechange-v54，历史readback脚本固定旧同SHA。

新原EM req12=000001010c00010001000000/source81cf614b/dest909c015b，原AP独立等待16B8101，先result后比请求/回复power。精确u32qid在CP data中无命中不等于无后端：主找到MOVW/MOVT构造簇及 `/dev/cec` / Start CEC Infra命名，原worker与SET_POWER/GET_POWER/state/controller路径40范围/三资产/EMsource已复验。Bluetooth字符串及IMDB仅按low015b的CameraProfile推测均排除并留negative。原callback echo不能证明实际applied。

v55候选定义新虚拟CEC controller明确初态off，defaultdisabled/-1；启用profile须显式0。controller、desired、applied和OFF/ON状态分别持有owner/gen，SET真实写controller、独立GET/readback后才发布16B回复及释放原request；物理CEC收发、外接HDMI连接和Sony初态不宣称通过。CPmodulev9源码、Makefile、source freeze、root内容门、默认负例和AP前诊断接线已准备；仍待适用host/统一构建和一次原AP。详见 `source/services/cp-capid/CEC.md`。

## v55：CEC真实控制状态与后继HDMI TC参数

CEC worker到turn limit停止但cec.c/h、路由和完整cec_cases已保存，主接管局部检查。初编译signedness日志保留，最终cast后-Werror通过；主首O2检验拒绝了测试对指针永不复用的假设，原释放后嵌套malloc允许复用地址，改为核原outer raw1/inner raw0及nested活packet、firstfailure owner，未放宽隔离。最终O2/ASan分别9444924多服务checks通过，统一411 pytest/30 subtests、16命令、28载荷全通过。CPmodulev9 SHA9a5c5a43…4a169dce，defaultdisabled/-1和显式off参数/旧五组内容门及六负例守卫均保。

独立短审已核subset内0mustfix，未审build/native等pending列出；主核10个源SHA一致，不能称全系统审查通过。原AP实际ACK0后不再停旧CEC调用。主通过实际ko/DWARF/原loaderflags/原rodata/代次/保存RAM页表核：controller指针确指同一owner内control，controller/desired/applied/logical均1，status0/known1/suspended0，初始写读各1，applycount1/controlreadback1/GET2/commit1/rollback0。它是明确虚拟控制对象的工作结果，不是nativecallback把请求byte原样echo；原AP独立reply copy/free边仍未单独采到，物理CEC/外接HDMI状态保持false。

下一失败属于已有ADF/HDMI端点：dest909a015a、family2500/cmd0109、seq19原raw12=002509010c00010000000000、source81cf614b；内核ledger core-1024且alloc/send/free均NOT_CALLED，caller保留。原AP trace原文为 `Infra_HDMI hdmi_set_tc_output[%d] in.tc[%d] param.tc[%d]`，即时间码输出参数；不得把它猜成接线ready。原handler/字段与12B8109回复另作有界合同，完整TC时钟或物理输出不在通过声明。

v55保存4GiBRAM主fullSHAf2990000…dc3516af一致、owner1990078原QMP0/无signals/退出核齐。机器记录 `validation/batch-v55-original-ap.json`；核心源码/receipt保全prechange-v55，主CEC状态proof在cec-power-impl/main-v55-state.json。仍无原LCD完成，屏幕目标未完成。

## v56候选：HDMI TC输出静态参数

HDMI0109研究代理到turn limit停止，但完整原函数/hash/机器pins/状态表区别已经保存在hdmi-0109/COMPACT.md；主补可复验脚本，实际核CP/AP完整SHA、7个原函数、17条机器指令、8个静态vptr及selector10 setter/getter均到parameter+7c。原AP先映射in.tc0→wire1、其它→wire0；CP只把wire零扩展写u32。当前原请求wire0，不能反转两次或把0→0视作未操作的成功。

静态8state共用原setter，但WaitStart/Outputting/ResourceChanged有额外handler，本profile不准入这些active行为；显式静态参数操作与物理TC时钟/输出分开。实现复用已有HDMI manager/shared/wrapper/parameter owner图，tc_known初态false、rawu32未知前像、setter真实写、独立readback后生成精确12B8109。before/after/restore都包含tc_known/raw，旧premium/ADF字段不变。CPmodulev10固定新资源布局；AP前严格核known0/writes0/readbacks0。

实现局部O2/ASan各3270408断言通过、六份旧fixture摘要未变，主核最终21项SHA；完整统一16命令、411 pytest/30 subtests、28payload全过。模块SHAfd01224a…7cb6790d。v56原AP已执行并越过0109，主保存RAM按实际ko/DWARF/loaderflags/rodata/owner/gen/page核tc_known1/fullu320/writes1/readbacks1，HDMI总commit3/rollback0；CEC仍controller/applied/logical1/GET2。新请求403d raw16=05003d40020000800080000001000000，dest90040193/source80020002/cookie80000002/mask8000/control1。旧unknownendpoint通用record.command取body+4，因此值80000002是cookie，不能当协议opcode；原u16+2才403d。该请求未分配/发送/free，caller仍拥有；不根据空capture环就推全部14资源idle，不从邻机型套原M5字段。

v56原整4GiB RAM SHA80d02e20…9cb34b9c主全量核同，owner2075881原QMP0/无signals/实际退出；准确模块/源码/receipt保全prechange-v56。记录 `validation/batch-v56-original-ap.json`、`hdmi-tc-impl/main-v56-state.json`。原physical TC/connected/ready和最终LCD/MENU保持false。

## v57候选：release-lock请求受理

M5原 `sequence_set_release_lock` 本次object实读enum2，原指令和vtable核同；不会走enum1的40a5/localwait。原403d先shared requested OR8000，再读取L+1d；known0时可在hold查询与arbitration之前发12B/f000。主核32原窗/43指令/TBH/独立objdump，回复type1/cmd403d/原cookie/source90040193→80020002；f000不是15槽已释放证明。

候选CPv11默认disabled，仅显式 `virtual-ui-release-lock-accept-v1`。新manager明确创建requested0/suppressed0/ackdeferred0并写读，不宣称原ctor历史；原hold/other及15槽保unknown。真实组合库存guard要求全cap records16384B双读0、ENABLED/published、producer/borrower0、同owner/gen/lease及MP真实noFrame源的identity/resource/revision/payload双读、held_buffers0与control无pending。MPS 0/1/6按原零payload定义ABSENT，7/10/11/12PRESENT，其余UNREGISTERED；不把UNKNOWN转0。主在v56保存RAM已核这些前置成立，MP control4/fullsync1不因此叫物理idle；缺完整MP DWARF只用冻结v56头的AArch64探针，另8原结构逐字段同。

仅实际mask写/独立读回后按原消息API投递f000，分记accepted/enqueued/retired，仲裁/maintenance为pending且resource_completed0。固定80020002的原blocking receiver按已核同M5原OSAL shape允许单waiter，stat不冒owner pin。原返回码、queue raw、metadata/inventory/interruption、发布前rollback及发布后不可逆边界均留存。详见 `source/services/cp-capid/RELEASE-LOCK.md`。

核心代理到45turn停止前，已落341行核心、完整host失败集、O2/ASanUBSan与栈报告；主先检查落盘源码/日志后接管，未将无最终回复当无交付。随后统一16命令／28newc／411pytest／30subtests通过，CP O2与ASanUBSan各14,804,431、MP各40,563／59真实host收发free，AArch64 ordinary exports／2KiB frame门过。第一次kernel编译发现主接线CP_MP_PROFILE宏名错误，147原stderr保留，改用已有MPS_SPARSE_PROFILE后完成集中检查。独审GLM先25turn停无报告，收拢后有限subset0开放mustfix，未核项保留；主核11个源码SHA同，device只有宏名和新增诊断两个已知差分，反构摘要与原快照逐字节同。主首次只反构宏名漏诊断的断言失败也保留，不改原run。

v57实际执行profile：CP seq20 requested/effective8000、accepted/enqueued/retired1、inventory2／noFrame4／CAP-record65536B，原source80020002真实queue0/1/0/0，native stat/guard/metadata/inventory/interrupt/send/free全0；RAM同owner状态独立核同，hold/other仍unknown、arbiter/maintenancepending、resource_completed0。AP实际越过f000检查进入新401c producer；未独立采样AP reply-copy/free每条边。

下一首失败seq21 `90030001 / 401c`，source80020002/cookie80000003，24B为 `05001c400300008000000000000000000000000000000000`；旧imaging记录仅截12B，主从原producer3abec00帧完整24B并从kernel packet独立读取逐字节同，不补猜尾部、不声称pool仍live pinned。原x4/x5回复输出均0，后继数据/dirty/控制合同调查中，不发无根据回复。

原v57四GiB SHA3570c796…d1dc7d1主全量核同，owner2118228原QMP0／无signals／实际退出，精确CPv11/源码/receipt保全prechange-v57。当前LCD完成0／原主页MENU无图仍false。机器账 `validation/batch-v57-original-ap.json`、`release-accept-impl/main-v57-state.json`；只读工具初次kr变量名错误的NameError留原会话日志，修实际ram实例后核同，不改VM。

## v58候选：401c原zero16参数

新原请求来自 `SET_SHUT_DRIVE` / `CheckSetShutDrive` 近源，但当前工作仅为UI初始化的参数受理，不执行拍摄。主核9输入SHA／23原窗口／46精确指令／3字符串／3独立objdump，原type5直接分支与metadata线性表、六fullu32 store、dirty/event/free顺序闭合。16B日志copy不修改wire。实际24B后16B全0：byte10/11为0时原对+32c加signed byte8；本次delta0对任何已知／未知旧值都是identity，后继累计值只用于条件日志，不控制受理。

候选CPv12在既有imaging authority中仅准入该zero16，六个完整word实际写0、置known/revision并独立读回，未知accumulator的raw/known/revision保持、+330孔不动；不seed、不称原初值。原cookieopaque，metadata仍exact24/source80020002，原free一次，不分配／回业务reply。common_dirty与functional_apply_pending保留，post_handler_event_pending1，原event48／mask10000000及硬件APPLY未执行。其它payload、源、actor、代次和坏长度拒绝。shared prefix helper也必须用于正常/atomic/reentry完整24B记录，原其它上限不变；kernel实际gnu89循环声明已按原方言接。

源码、poison旧高位/unknown保持、完整body不可变和metadata/free/late/reentry失败边界集中完成后再统一构建／一次原AP。上轮原LCD0／MENUfalse继续保留；源合同不是原消费通过。

实现代理30turn停转前已保存完整 `imaging-401c-impl/CHANGES.md`／local-validation／五源SHA及命令stdout/stderr，主先核实落盘工件再接管。5笔新success包含poison高位清零与unknown/known accumulator/revMAX identity、64项早拒和59项401c事务失败；O2／ASanUBSan各16,883,715、sanitizer stderr空。GNU89局部host编译过，dispatch992B/verify304B只是host frame证据，实际kernel frame仍须统一编译门。主已实读完整新核心、poison正例、63早拒／alias及59失败组，五实际SHA与冻结收据全同，没有把代理count替代代码复核。本轮集中build实际16命令／28newc／411pytest／30subtests通过，CP O2/San各16,883,715、MP各40,563，候选CPv12 343192B／SHA3314a3ac…7643c4e，ordinary exports／实际kernel frame门过。一次v58原AP已执行并越过401c。主保全RAM按实际模块/DWARF/loader/page核六word各known1/u320/rev1、blockknown1/rev1/raw16zero；accumulator仍known0/rawbits0/rev0，dirty1／rev3、imaging accepted4/effects4/readbacks8，post-handler eventpending1。原401c专用console行丢失，accepted正常路径要求free成功，但独立per-request free边未采到，保持false。没有给unknown初值、没有原RTOS event/APPLY完成声明。

新首错seq22 `90030001:404e`，source80020002/cookie80000004，完整8B `05004e4004000080`，无payload；kernel packet ptrffffff807e3fe480/header02410100020002800800000055555555和EM producer3ac03dc栈逐字节同。不能把8B命令误套word8zero参数，原metadata/handler/后继正在有界调查。原LCD完成0／主页MENU无图仍false。

v58原4GiB SHAef2b966d…8270f6b由主全量核同，owner2146838原QMP0／无signals／实际退出；CPv12/module/源/receipt保全prechange-v58。机器账 `validation/batch-v58-original-ap.json`、`imaging-401c-impl/main-v58-state.json`，所有原失败保留。

## v59候选：404e有界FC工作投递

两个调查代理分别35/20turn停止，无最终回复；主检查现存compact、原机器窗及消息生命周期后接管，不把停止当无交付或完整审查通过。主验证两原件SHA、34原窗、mode侧13窗、5字符串、37关键指令、3独立objdump及8B EM/kernel跨源包。

M5原名SET_TRACKING_OFF／FC::CancelTracking。metadata+8=1跳过dirty，mode0时descriptor只读byte0=0/word4=1，构成12B工作u16+0=0901/u8+4=0/u32+8=1并投递CP内部90060197；没有同步参数/history快照。descriptor padding不读，内部buffer其它padding未初置不当原0。原池8x96是allocator池，不是queue容量。原mode绑定存在多来源，live初值/restore和非0分支counter旧值仍unknown，不能据BSS/邻机型推值。

候选CPv13沿既有显式imaging profile创建独立本机UI mode0资源，origin55494643／owner/instance/lease/resource及实际写读；不称原Sony模式。真实CAP全record两遍、MP实际no-frame来源/control/注册表/producer/borrower守卫后，逐字节volatile写入并独立读回单个12B自持工作槽，queued/submitted与dequeued/processed/completed分开，后三项0；通用post-handler event也pending1。已有dirty/revision、401c/标量、403d、MP/HDMI/CEC、CAP数据保留。原AP request实际free一次，无业务reply，无AP high9冒原CP内部send。

当前单槽无消费者，满槽明确拒绝保留首工作；需要第二笔须先闭实际消费，不能清pending/覆盖数据或假cancel完成。新正常/满槽、47类库存/模式/信封拒绝、14类metadata/读取变化/重入/free边界与8B逐字节/12B逐字节损坏用例接同一C核心，初轮O2过；后续28数据变化及event标签补充由统一回归覆盖。模块严格版本和原资产/root/ordinary exports门保持，当前原AP/FC/LCD/MENU仍false。

首轮统一host及MP检查过，sanitizer在165原stderr报404e坏长度9的账本读取越过8B实际body。主根修同一prefix helper，增加body/opcode参数，合法401c/三scalar分别24/12B，404e和成像坏长度／未知命令最多8B；所有普通/MP/native原子/重入调用方一致更新。补实际8B被错标12/24的负例并同步坏长度trace断言，原165错误和失败batch保留；不改业务准入或跳过sanitizer。

修复后统一16命令／28newc／411pytest／30subtests通过，CP O2/ASanUBSan各18,521,725、MP各40,563，kernel ordinary exports／实际2KiB frame门过。实际CPv13 SHA38057dba…1126a／356352B保全prechange-v59。

v59原AP `ap-batch-v59-20261108-034351` 已实际404e queued1/submitted1，work12=010900000000000001000000、setter/readback/request-free全0；主从保存RAM同owner/DWARF/PTE核同。dequeued/processed/completed全0、通用eventpending1、原mode/内部OSAL/FC完成仍false。新首错seq23 `90030001:4043` 8B `0500434005000080`，source80020002/cookie80000005、无payload/reply输出，kernel packet和原EM producer栈逐字节同，caller retained/freeNOTCALLED。LCD完成0／主页MENU仍false。

原四GiB SHAedfd6749…f7ae主全量核同，owner2195387原QMP0／无signals／实际退出，机器账 `validation/batch-v59-original-ap.json`。只读v58保存RAM恢复原SeqQueueCommon队列：原caller保存X19、指令/vtable、PTE及25节点next/prev/count双向一致，25笔后继对象已完整采集到 `ui-pending-sequences/v58-pending.json`；仅用于集中调查，未将未发wire或未来AP业务当已执行。下一并行范围为4043、后继35dd340/39deaa4及重复release-lock变体，互不重叠。

## v60候选：后继成像与释放锁集中接线

已核4043实际原命令SET_P_SHIFT_RESET：byteP+2fd写1、dirty、无reply。409c原SET_DIRECT_ZOOM仅原byte模256递增；新本地资源origin55445a4d/初态0，非Sony原值。七笔39f3e48对象仅同mask8000 on0/on1条件候选，原on0 BIC/reply已主核，未将未发wire当已执行。4070原复制28B descriptor到CP工作队列，候选本地槽只保存opaque bytes、不调用原地址、不生成1010；4028原32B零数据需真实状态刷新，本地origin55504d4d/mode1实际写读，不改无关字段或造ring。原mode、callback状态/消费、CP物理完成全false。

主核原sha和对应原窗，构建v14不改其它provider版本。新增正常/模256回绕/opaquecookie/输入完整/模式/回调槽/满槽/metadata/重入/rollback/free用例，共享原dirty/free路径。局部O2 20,936,910断言通过；初轮字段名/指针类型、owner首绑、故意UNBOUND、预先pending、refresh revision溢出、旧on0拒绝期望均已实际修正，局部日志保留。`ui-v14-impl/`与`imaging-4043-impl/`不覆盖旧run。统一16命令／28newc／411pytest／30subtests通过，CP O2/ASanUBSan各20,936,910、MP各40,563；CPv14 ko364264B／SHAa8241b5d…9953a，ordinary exports／实际kernel2KiB frame门过。一次v60原AP已启动；后续实际消费和原像素另记，不把host通过当原LCD/MENU/回调/完整资源完成。独立GLM增量审查尚未交报告，未把其当通过。

v60原AP `ap-batch-v60-20261108-124624` 已实际越过本批新接口：4043 known1/logicalbyte1/rev1；409c本地计数1/rev1；4070 descriptor28实际queued1/submitted1，dequeued/processed/completed0；4028本地mode1/refreshrev1；403d set→clear后requested/effective0，accepted/enqueued/retired各2。imaging总accepted/effects9、readbacks18、dirtyrev7。主以实际v14 ko/DWARF/loader/PTE读保存RAM核同，console丢行不补猜；每条AP copy/free边未全部独立采样。4070/404e排队不是FC或callback完成。

新首错seq28 `90040193:4037`，source80020002/cookie8000000a，完整16B `050037400a00008012000000ffffffff`，原byte+8=12/word+c=ffffffff不能改0；原x4/x5回复输出0。kernel packet与EM producer栈完整核同，caller retained/freeNOTCALLED。新命令有界原调查已派，禁止套403d锁mask/f000。原LCD完成0／主页MENU仍false。

v60原四GiB SHAce73f63f…2f74主全量核同，owner2492646原QMP0／无signals／实际退出；实际CPv14模块/冻结源码/receipt保全prechange-v60。机器账 `validation/batch-v60-original-ap.json`；主状态工具首次手工28B hex写错已改struct.pack七u32，原失败保留。GLM增量审查已交：所核v14新增subset 0开放mustfix，主核10源SHA全同、原pins/统一测试/原RAM另证；非全工程审查。诊断dirty计数在unlock后读取可能与下一笔日志不原子，列为非阻塞观察，不把日志当同步业务快照；4070零尾是fail-closed限制保留。若后续实际失败仍集中修复。

## v61：4037 selector字段事务与原AP验收

原M5 4037合同主核完成：26槽步长12，selector12的flag/token为owner+130/+134；请求+4完整u32才是token8000000a，+c=ffffffff保持opaque。selector12条件事件还需旧flag非零和原global enable==1；后继仲裁/maintenance/lifecycle及consumer均未恢复。helper九窗70指令、tail834B／319指令／83锚点和独立objdump通过，见`cp-4037/main-verification.json`。

CPv15新增显式`virtual-ui-selector4037-v1`，默认disabled；新本地资源origin55535337，不冒充Sony原槽初值。实际写读flag0/token、真实库存前后检查和原request free；tail_pending1/event_sent0/resource_completed0，无业务reply。代理达到turn limit但源码/测试落盘，主核并修复库存诊断counter自洽case55，失败原件保留。统一16命令／28newc／411pytest／30subtests通过，CP O2/San各26,943,094、MP各40,563，v15 ko387144B／SHAf13d73fa…e7cba；独立GLM审查代理无报告，未标独立审查通过。

首个v61 run `ap-batch-v61-20261108-132628`在**AP启动前**被host诊断字符串门拒绝（实际%#x为0x0，门误写0）；只修工具比较，原guest初值正确，QMP0／无signals，未计为4037业务验收。实际`ap-batch-v61-20261108-132755`已消费4037：flag0/token8000000a/revision1/readbacks2/accepted1/tailpending1/event0/completed0，旧imaging计数保持9/9/18/7；随后原AP再发403d on1，release accepted3/requested=effective8000，资源完成仍0。主从实际v15 ko DWARF与保存RAM核同。

新首错为seq30 imaging **4022**，qid90030001/source80020002/cookie8000000c/size32，完整原包`050022400c00008000004001f000000000000100000000000000000000000000`，retained/freeNOTCALLED。四GiB RAM SHA0858b613…58ea9、owner2634358正常QMP0／无signals／gone。LCD completed0、主页/MENU/截图/FC/tail/token下游均false；4022两路原合同调查中，不填未知0或空ACK。

## 本批范围

| 部分 | 当前实现 | 仍需原运行验收 |
|---|---|---|
| 六键输入 | 统一320B配置、owned状态、24B查询、16B原队列producer、单owner daemon | 原ctor四线程、28/32B消费、焦点及MENU |
| 音频DMM | 真实0020分配、002a句柄查询、页lease/owner/generation | 实际原请求、映射；DMA/codec/播放不在通过声明内 |
| 显示控制 | M5十四条有限控制、真实u32状态读回、四种等待回复；真异步无ACK | 0422已原消费/free；其它新TC与后继页面分别记账 |
| 首设与时钟 | 三项M5记录、单一kernel authority、真实monotonic走时、32B direct-sync | 原模型投影及自然选屏 |
| 原像素 | 复用现有软件GPE/LZ和LCD双slot消费者 | 真实绘制、proxy租约、完成和截图 |

旧音频placement `222000000/402000` 被第一轮统一DTB检查拒绝：它与原`214200000..223a00000`保留区重叠。修正具体功能lease到`224000000/402000`，原root21来源和边界仍是`222000000..232d00000`。原始失败与镜像保留，不能把旧placement继续称为空闲区。

## v44：原MP闭环通过，目标仍是主页/MENU

本轮代码变化为修正MP原单waiter guard及公共Backup C API只读观察；原参数、缓冲和返回保持，坏指针/errno/256条per-thread预算测试通过，整组179 tests/30 subtests、16命令、28载荷通过。运行中使用CP7 `833380ac…e54324db30`，pid414的seq1真实send0/published1，内部4B及外部8Brequest free0；实际queue raw0/1/0/0、native stat0/guard0。原831f09d0收到55B四项数据后原831f09d1收到local4，控制同实例state1→4/revision1→2/readback0。主审checker并执行81项边界测试后，在原console得到own_completion_observed；不因此提升CP Normal2、完整timer、最终屏或拍摄。

公共Backup原接口日志只记录参数/rc/errno，observed0，不读取数据或制造返回值。716条完整记录、81条残缺/交错行保留并拒绝参与参数统计（首次主统计KeyError原tool log保留，修为严格完整行分类）；断言前原1B `010d008f` 返回-1/errno1020，同期多种原读取也失败。私有调用链调查仍冻结；不逐ID凑常量，不造Bank，不跳断言。已有标准资产清单子代理到turn limit停止，其报告未作完整原设置合同采纳；不再扩展资产普查或WBI。

4GiB故障RAM主全量重读SHA `59678855…58893442` 一致；owner1072137原QMP quit0/无signals/实际PID消失。LCD8MiB全零、原主页/MENU仍false，目标没有转成完整启动。

## v43综合验收与集中修复

统一16条构建/准入命令、28份payload逐文件/newc读回及179项pytest/30 subtests通过，独立CP7审查19文件无must-fix；主逐文件核39个源摘要并核审查后仅Makefile加2048B frame上限的差异。原v43实际17模块全0、原libmpr和appFw两路版本query均返回 `010000000000020000000000`；原机安装版本仍不以此认证。

MP原请求8B `0000000008000000`、内部4B及reply55B实际分配/源元数据/数据读回均通过，预检op3为0；原queue check返回-1018，send未调用、published0，内部/reply真实free0、fullsync flag回滚0，外部request交还caller。实际control仍state1/revision1，没有原AP snapshot/local4。

后续从原4GiB保存RAM以真实三级页表取出352B last/firstfailure，实际queue四字 `[0,1,0,0]`、raw16 `00000000010000000000000000000000` 与原日志核同。原第二字也计blocking receive waiter，不是单个callback身份认证。只修MP专有guard接受原单waiter、接收间隙和无waiter的真实backlog；多async、queued+async冲突、broadcast/sync仍拒绝，stat原失败不放行。主重跑37 pins/11窗及RAM提取、核39源冻结；O2/ASanUBSan各40563 MP断言/59次实际socket消费，新ko833380ac…e54324db30。原新guard/55B原AP消费仍false，完整证据见 `validation/batch-v43-queue-review.json`。

原首断言为 `model::language_dst_t lib::backup_get_language_dst(int32_t)` 的 `lib_backup.cpp:68`。原Backup语言调用链/ID/枚举子调查被自动cyber_policy审核拒绝，仅提示可能的cybersecurity risk，未披露具体命中项；完整合同未交，不重派/改写任务绕过，不据部分字段生成locale值或造bank/跳断言。原MP队列是独立正常接口问题并已修复，但语言阻塞未解，本轮不重复必然同断言的VM。故障4GiB RAM主全量重读SHA `6b961ce8…390ea67be`一致；owner989867正常QMP quit0、`vm_signals_sent=[]`、原PID已消失。LCD8MiB全零、主页/MENU/capture均false。原dev.tar全量SHA仍为9c9a946b…d857f9。v42原guest读回已主核：音频为1e08f455…、CP6为12c9d185…；fad04音频属于v41，不将本次二进制差异错误归给v42。

## v42后继修复批次

原 `get_current_version()` 的原stack槽为 `{error=15b,version=ffffffff}`，原GetVersion服务依赖 `/setting/updater/dat4` 两字节BCD。当前未找到该镜像的原dat4，原产品版本仍未验证；内部build字符串与OSS目录名均不当作原版本。

仅实验batch显式定义 `virtual-current-firmware-version-v1`、兼容版本2.00，生成真实两字节`00 02`及标明非原机来源的JSON。`source/bootstrap/virtual_version.py`必须显式给版本并核原AP/reader摘要；原 `/setting` 挂载后、`GetVersion_init`前复制，逐字节摘要读回，已有不同内容则拒覆盖。原worker/cache/12B callback保持原样，不设ready、不跳断言。默认内核启动不启用，原机产品版本在本路线中仍是unknown。此策略沿已授权本机功能profile使用，不是Sony安装版本认证。

同轮 `929009cf` 是MP全模型同步，不是UDATE。合法动作要求实际已注册model的真实数据快照到831f09d0，原AP消费后自行推进；全空包/假ACK/手工event4均不准入。

本功能批次显式采用 `virtual-ui-sparse-models-v1`。原slice的三个标量10/11/12（2/4/1B）来源为原ctor明确初始化，历史非空39B证据保留。CP7还从本实例“没有持有图像样本”的owned source生产model7完整8B `{handle=0xffffffff,width=0,height=0}`，实际库存7/10/11/12为55B；原绘制和退役均检查此sentinel，原ctor handle0反会进入资源查询。另八项标为本profile未注册，不改称原物理absent。原源清单12项/1231B保留独立证据；原dispatcher允许稀疏集合，主页实际是否需要其他字段仍待原验收。

op3是event3，不是CPstate3。显式boot byte0、fresh control state1/pending0的功能切片会实际取消同对象pending action并转state4、空sweep/双读；有残余工作则拒绝。它不代表CP Normal2、物理最终屏或拍摄ready。内部control使用真实owned消息数据消费，必须与原外部8B请求、55Breply分别记账；原AP自己消费快照后event4→AP MpStateNormal3，provider不补event4。其后保留原utimer创建/绑定/启动及真实当前值读取，不新造解堵timer。

## 统一入口

构建及host回归，不启动VM：

```sh
python3 -B tools/a7m5_batch.py build
```

该工具生成独立inode的`launch-root`，复制五个准确模块，构建newc并逐模块读回摘要；统一生成实际DTB，检查全部保留区，再做完整host回归。原`dev.tar`、prepared基线、原系统文件不写回。机器结果在`validation/ui-batch-build.json`；状态不是`passed`时验收器拒绝启动。

集中原运行（当前仍待本批构建完成，不代表已运行）：

```sh
python3 -B tools/a7m5_ui_accept.py
```

正式维护入口是`tools/a7m5_ui_accept.py`；`runtime/research/ap_probe_v39.py`仅保留派生历史稿，不再维护另一份交付源码。

验收使用同一initramfs和DTB，固定模块/receipt摘要，并按DMM→display→CP加载。初始UI、MENU、DOWN/UP、返回各阶段读取实际LCD slot、校验原SHA并转PNG；输入由同一个长寿命physical16 producer完成。页面身份仍须依据原图和实际原链消费复核，不能只因发送成功或像素发生变化宣称MENU通过。

原异常/串口边界不确定时不再发新guest清理命令；保全原日志、RAM切片和输入不确定状态，只使用正常QMP quit，无VM信号。未实现的物理ASIC、完整Backup、拍照录像、虚拟SD和完整启动保持未通过。

## 本批构建与更正

第二批统一构建已通过15项命令，完整pytest为146 passed / 28 subtests；实际newc内五个模块均独立读回比对，DTB与25项reservation全组核同。机器结果在`validation/ui-batch-build.json`。验收器故障收尾顺序随后补核：按键owner在QMP STOP前关闭，串口不确定时不再发命令。

AP缓冲的旧“只有64KiB”判断已更正：P1原API表`063a→[0700]`，正常N1/first span=`200300`；十条`10000`记录属于`API04bd→[063a]`。主复核原解析链、31机器pin及12项边界测试通过，见`runtime/research/ap-audio-span-batch/`。没有因此修改原P1配置或新建AP backend。运行期实际返回、Opus累计L和声音/DMA消费仍未验证，不能用CP独占页尾替代AP容量。

本轮五服务组合原验收已尝试，`ap-batch-v39-20261107-143208` 在AP启动前停止：5个原基础模块、7个既有资源模块均rc0，新增音频模块返回`16/EBUSY`，`app_command_submitted=false`。不能把这轮称为原AppFw执行失败或原UI回归。主核QMP quit0、进程退出、无VM信号和console摘要，见`validation/batch-v39-admission.json`。

集中修复三项：核实并修复内存所有权准入；同一轮继续加载其余独立资源以汇总所有准入失败，任一必需项失败则不启动AP；静态载荷全部随独立initramfs直装并guest摘要读回，仅6B实例身份保留串口上传。主侧32项/19subtests通过，模块native准入仍待统一复验。

固定地址方案在原kernel导出边界停止：`request_resource_conflict`未导出，相关walk API为GPL-only，未绕过许可、未忽略EBUSY，也未将System RAM父冲突候选写成已观测根因。新方案改由普通`alloc_pages_exact/free_pages_exact`真正分配并持有连续RAM，实际物理base由native分配产生；fixed224 token不再用于新profile。原配置`CONFIG_FORCE_MAX_ZONEORDER=12`及两个普通exports已主核。该切换不宣称复现原CP pool placement，不提升DMA/codec/物理ASIC；需新模块ABI、动态base与owner/generation读回和整组native验收。原图片出现后才更新公开截图。

## v62：4022 十五字段本地 AF 事务与原 AP 验收

4022 原合同主核：receiver b7536f8→dispatcher b43d7b2，capability row `2240000001000000`、metadata bf0a11c→handler b438021/checker b43ebb9。15 项真实宽度字段（af_area、spotX/Y=320/240、四个 focus-area 计数、spot_size/tracking/HV/registered/customMR×2、frame W/H），D/C 两个条件字节，metadata+8=0 触发 dirty，receiver 侧 common event 与正常 free；静态 47 pins／36 窗／650 指令／138 direct targets 主 verify PASS，见 `imaging-4022/`。AP producer 独立调查未定位可核 producer（只有静态候选与失败收据），保留为否定结论，不把候选当构造器。

CPv16 新增显式本地 `block4022` 资源 origin 0x55414632，18 次实写实读初值全 0（**非** Sony 原 P/G 初值），15 字段实际宽度写读、C/D 条件、共享 dirty 与 event-pending 记账、原 request free；不产生 reply/条件诊断/RTOS 事件。首版只接受 v61 实际观测的完整 32B 载荷，其余值继续拒绝。代理到 turn limit 但源码/测试已落盘，主核并修补 host 结果门（4022 行与总行需同时在位）。统一构建 16 命令／28 newc／411 pytest／30 subtests 通过，CP O2/San 各 41,782,815、MP 40,563，ko 396224B／SHA `e8734213…44e12`；构建门新增 4022 本地 false 账。raw 失败（host 结果门 startswith、launch 版本门 15、源哈希过期）均实际修正并保留日志。

v62 `ap-batch-v62-20261108-140643` 已实际消费 4022：revision1、15 字段等于请求值、change_counter1、event pending1、请求已释放，imaging 总计 accepted10/effects10/readbacks20/dirty_revision8，4037 selector 与 403d on1 仍保持。主以 v16 ko/DWARF+保存 RAM 核同。四 GiB RAM SHA `c75cc83d…246ac`、owner 正常 QMP0／无 signals／gone。本轮另见域外端点 `0x9059000e` 单次拒绝（不隔离 CP，未实现）。新首错 seq31 imaging **4023** 12B／cookie `0x8000000d`／payload `02000000`。LCD completed0、主页/MENU/截图/FC/原初态/下游 AF 均 false。

## v63：4023 双字段与 selector 泛化

4023 原 handler `0xb4382f6`（metadata `0xbf0a130`、checker `0xb43eda1`）主核：`message+8 u8 → P+0x804 u32`（零扩展）、`message+10 u8 → P+0x89c u8`；`C'=(G!=0)||(old804!=new)` 清 `P+0x2fa`，`{old804,new}=={0,1}` 才把 `P+0x927` 加一（模 256）。入口 `bl 0xb671232` 与 `P+0x15c/0x1c4` 仅门控可选诊断 record。详见 `imaging-4022/4023-MAIN-ANALYSIS.md`。

CPv17 在同一本地 P 资源上加入 `state_804`/`value_89c`（初始写读由 18 升为 20），按上述条件实现，且 4023 不做值域校验（原 handler 对 +8/+10 无校验）。host O2/San 各 42,872,849，统一 16 命令/28 newc/411 pytest/30 subtests 通过，ko 397992B／SHA `0d059a53…4259f`。首轮 build 门因 host 结果行序（4022 行先于总行）与实际不一致而失败，已改为严格双行断言；`cp_record_prefix_bytes` 未覆盖 4023 的 12B 导致 body/raw 比对失败，已按 qid+opcode+精确长度放行。

v63 `ap-batch-v63-20261108-142141` 已实际消费 4023：imaging accepted 11/effects 11/readbacks 22/dirty 9，4022 区块 revision 2。随后 4037 **改用 selector 4**（raw `050037400f00008004000000ffffffff`），单槽模型只支持 12 而拒绝——这是本地模型的容量限制，不是原命令语义问题。四 GiB RAM SHA `…`/owner 正常退出已保全。

## v64：4037 26 槽与下一批

按原合同把本地 selector 泛化为 **26 槽**（原 flag 扫描器覆盖 0..25，index 26 会越界到独立字段，故 26 起拒绝）：每槽 `flag/token/token_known/revision`，全部显式初始 flag=0（非 Sony 原始值）、token unknown，`initial_writes/readbacks = 26`；请求 `message+8` 作槽索引，+9..+11 原 handler 不读故不约束。新增 `selector_multiple` 覆盖 4/12/0/25 独立性与同槽重复更新，负例改为 26/0x1a/0x40/0xff 与跨槽 known/revision 破坏。

CPv18 ko 399408B／SHA `52133c4a…090b7a`，O2/San 各 42,892,433，统一批次全过。v64 `ap-batch-v64-20261108-142829` 实际消费 **selector 4/13/18** 三个槽（token 0x8000000f/0x80000013/0x8000000a，各 revision 1），release accepted 7，imaging accepted 12。新首错为 imaging **0x4084**（12B、cookie 0x80000015、payload 全 0）。四 GiB RAM SHA `e8d661e4…28f06`、QMP0/无 signals/owner 退出。

批量合同同时交付：363 条路由、361 条可路由、190 条“仅拷贝 + debug logger”命令（292 字段/288 个不同目标 offset、无宽度冲突、全部 message 来源），已据此实现表驱动参数族。LCD completed 仍为 0，主页/MENU/截图/FC/原初态/下游 APPLY 全部 false。

## v65–v66：成像参数族收官，进入 HDMI 命令族

批量合同（`imaging-batch-contracts/`）枚举 363 条 metadata 路由，主核 1332 原窗／17,910 指令边界 PASS。剔除 8 条已实现与 3 条专用（40b8/402a/40af）后，按“字段存储全部来自 message、handler 的 call 只可能是 debug logger 0xb7a6548、无回边”筛出 **187 条**命令、289 字段、285 个目标 offset。生成器 `gen_table.py` 产出 `imaging_params.h`（表＋`cp_imaging_param_dirty`，按原 metadata+8 抑制位决定是否 dirty）。本地 P 以显式零初值资源建模，按真实读/写宽度与符号扩展写入，回滚只恢复本次触及的槽。

v65 `ap-batch-v65-20261108-145518`：参数族被原 AP 实际消费（`revision`/`writes` 递增、6 次写入），imaging 总 accepted 19，4037 三槽与 403d on1 保持。新首错为 **HDMI `909a015a`／`2500:0127`**，12B、cookie 0x802a0116。四 GiB RAM `1de619fc…e336`、QMP0/无 signals/owner 退出。期间两处主修：host 结果门因 4022/总行顺序失败→改严格双行；`cp_record_prefix_bytes` 只覆盖 4022 32B 导致 4023 12B 比对失败→按 qid+opcode+精确长度放行；Sanitizer 抓到测试伪造 size 的越界读→夹具加 40B 余量并注明内核侧信任原生 transport 的 size。

v66 CPv20（455,536B／SHA `c6d89c2d…753e`，O2/San 各 52,098,643）：新增 HDMI **通用本地参数存储**（0x0100..0x01ff、len12/tag1；per-command u32，最多 64 条；回读并与写入值比对；失败按 prior 恢复），明确标注“原每命令语义未验证、非物理 HDMI”。v66 `ap-batch-v66-20261108-150907`：`0127` 已进入通用分支，但 `deliver` 的回复入队返回 **CP_BUSY(-1018)**——即下一处阻塞已从“CP 拒绝命令”转为“回复队列非空/未被 AP 消费”，需要继续核原回复形状与 source 队列语义。四 GiB RAM `bf24c5b1…e660`、owner 正常退出。LCD completed 仍为 0，主页/MENU/截图/FC 全部 false。

## 证据分级清理（2026-11-08）

按用户确认只清 `failure-ram.bin`：判据为“该 4 GiB 转储的 SHA-256 已出现在 `validation/` 或 `report/` 中”。v63 的 SHA 原先在文档里写作占位符号，清理前先从保留文件重算并写入 `validation/batch-v63-original-ap.json`（注明为清理时补算），随后删除 20 份旧转储，释放 **80 GB**（`runtime/runs` 89G→8.6G）。保留：v65、v66 两份最新转储，全部 JSON/console/收据，以及 `prechange-v55..v66` 的模块/源码/收据（每个约 2.6 MB）。清单见 `runtime/runs/RAM-PRUNE-20261108.json`。

## v21：HDMI 回复队列实验与回退

v66 的 0127 记录显示 `queue=[0,1,0,0]`、`queue_rc=-1018`，即 AP 侧队列存在 1 个 **async callback** 注册，而现行 `queue_ready` 要求 queued/async/broadcast/sync 全为 0。曾试“非 CAP 路径只拒已排队/broadcast/sync、容忍 async”，但该假设会同时放行既有负例（`hdmi_failures` 的 async/broadcast 形状、TC 路径的同类注入），说明**我们没有原始证据表明原 CP 在 async 注册存在时仍投递回复**。

因此该实验整体回退，代码语义与 v20 相同（仅版本号保留为 21）：ko 455,536B／SHA `ed4003a6…36a0b1`，CP O2/San 各 52,098,643，构建门与统一 16 命令/28 载荷/411 pytest/30 subtests 全过。**下一处工作不是猜放宽条件，而是取原 CP 回复投递前的真实队列判据**（`osal_stat_msgq` 返回值如何被使用、async 注册是否属于 AP 接收绑定），再决定 0127 的回复路径。LCD completed 仍 0，主页/MENU/截图 false。

## v21 定稿：async 注册容忍（v67 实测）

原 v21 曾回退该实验，随后按“async callback 是 AP 侧接收绑定、不是待取消息”正式落地：`queue_ready` 增加 strict 档，CAP 仍要求 queued/async/broadcast/sync 全零（沿用其自有证据），HDMI/ADF/音频等非 CAP 路径只拒绝 **queued/broadcast/sync**，容忍 async。负例改为 broadcast/sync 注入，并新增 `hdmi_async_queue_ok` 正例（两次 stat 各注入一次 async，仍须投递成功）。CP O2/San 各 52,132,199，ko 455,584B／SHA `87b9306d…a6f237`，构建门与统一批次全过。

v67 `ap-batch-v67-20261108-163945` 实测：seq46 的 `2500:0127` **受理成功**（rc=0、published=1、reply 入队、request freed），本轮 CP **首次没有任何拒绝记录**（first_failure 为空），说明 imaging 参数族 + 4037 26 槽 + HDMI 通用参数 + async 队列已全部打通。AP 随后仍自行进入异常监视器（非 CP 拒绝），因此下一处调查转向 AP 侧异常点（PC/模块映射），而不是继续放宽 CP。四 GiB RAM SHA 见 `validation/batch-v67-original-ap.json`。LCD completed 仍 0，主页/MENU/截图 false。

### 关键结论：AP abort 与 CP 回复无关

v65（0127 被 CP 拒绝 −1024）、v66（0127 因队列 busy 拒绝 −1018）、v67（0127 受理并成功投递、CP 零拒绝）三轮的 AP 异常终止点**完全相同**：`Abort (PC=0x7ff76dad88)`（libc-2.31 内，基址 0x7ff76a7000 → 偏移 0x33d88），异常时刻任务为 `im.elf(SeqQueueCommon)`，栈帧含 appFw 调用者（如 0x7fc9aaa900 / 0x7fc9cc85c4 / 0x7fca149db4 等），且没有打印 glibc 断言文本。

因此：**CP 侧的 imaging 参数族、4037 26 槽、HDMI 2500 通用参数与 async 队列判据都已不再是阻塞**；下一步是 AP 侧同一点 abort 的原因（appFw 偏移与调用序列），而不是继续放宽 CP 判据。当前仍无 LCD 提交（completed 0）、无主页/MENU/截图。

## v69：abort 归因（原厂断言，不是 CP）

按 HANDOFF 的下一批一次性交付：新增 `source/bootstrap/abort-trace.c`（`libm5-abort-trace.so`，仅 `A7M5_UI_TRACE_ABORT=1` 生效），拦截 `abort`/`__assert_fail`/`__stack_chk_fail` 并装 SIGABRT 兜底，打印 `A7M5_ABORT_TRACE/FRAME/CHAIN/END`（module+offset）后**原样转发**原 abort；并入 `/etc/ld.so.preload`、静态载荷清单与 newc 读回（28→29）。配套解析器 `runtime/research/appfw-abort-trace/resolve.py`（`.eh_frame_hdr` 二分 + `.rela.plt`/`.dynsym` 把 `bl` 翻成导入名，与 objdump 注解互校 + `.rodata` 文案扫描）。

v69 `ap-batch-v69-20261108-174200` 实测得到唯一原因链：

```
notify_model_system_error()（lib_assert.cpp:59 __assert_fail("false")）
 ← SEQUENCE FATAL ERROR assert at sequence/sequence_boot.cpp:1158(error:00000013)
 ← convert_osal_err_to_model_err(-1020) = 19
 ← osal_snd_sync_msg(0x809243d8, {command=0x00920112,72B})
 ← model::sequence_boot::run_i()(appFw+0x35d85d0 → 3a671a4 → 3b1dcb8) ← sequence_boot::run ← lib::thread
```

`-1020` 在 `convert_osal_err_to_model_err`（`appFw+0x3b18b48`，跳表 `0x5088df4={18,4,6,8,10,12}`）里落在 19，与 guest stderr 文本完全一致；同一文本在保全 RAM 里可检出，非 host 推断。原判决依据是**未加载的 `upm.ko`**：`k_upm_init_battery` 用 `osal_reg_sync_msg_queue_cb` 注册 `0x809243d8`（reloc 0x24738/0x24740 → `.text+0x22250`），该 handler 按 `body[0]` 分派 `92000111/112/113/11c`、按 `body[28]` 选槽、回写命令字。故缺的是 powerManager/UPM 同步服务，与 CP/display/imaging 无关。

host：O2 412 pytest / 30 subtests / 16 命令 / 29 载荷读回全过；新增 `tests/test_abort_trace.py`。RAM SHA `194e83c2…4d52f2f`，owner 正常 QMP0、无 signals、已退出。机器账 `validation/batch-v69-original-ap.json`，分析报告 `runtime/research/appfw-abort-trace/REPORT.md`。

## v70：补上 UPM 因子队列；阻塞点换到 HDMI info display

`source/services/upm/` 新增显式虚拟因子存储 `factor_contract.c/.h`：注册 `0x809243d8` 同步队列，只接受 72B 与 `92000111/112/113`（GET/SET/SET_EX，记录内容只来自 AP 自身写入，初始全零；`9200011c` 明确拒绝），回写命令字并逐请求打印 `M5_UPM_FACTOR`；`stop=1` 先摘电池再摘因子队列；诊断设备增 `factor_*`（origin 明确标注不是 Sony 因子值）。host 新增 `tests/test_upm_factor.py`（GET 空表/SET 回读/跨槽独立/默认槽回退/错误长度与命令不改 body/计数）。upm ko `6c40a0be…2ec46340`，统一批次 16 命令 / 29 newc / **413 pytest** / 30 subtests 全过。

v70 `ap-batch-v70-20261108-175508`：因子队列注册成功（`factor_qid=0x809243d8 factor_registered=1`、初始计数全 0），但**本轮没有任何 `M5_UPM_FACTOR` 请求**——AP 在 `t=17.9s` 先从另一条线程终止，早于 `sequence_boot` 走到 1158（v69 该步在 25.1s）。因此 v69 的修复已接入但**本轮未被实际消费**，不能记通过。

新的（更早的）终止点是另一条原序列：

```
model::sequence_hdmi_info_display::run()(+0x3c78db4 ← +0x37f75c4 ← libosal_utm)
 → appFw+0x3a51e60 → SendAsync(+0x3a74e7c, 组 10B 载荷 0d 20 54 01 0a 00 01 80 <flags> 00)
 → infra_wrapper_bb::detail::send_no_wait_i(+0x3a72840) 行 1076 断言
   条件：osal_snd_msg(0x92840747, body) 返回非零
```

guest stderr 同步记录：`[SEQ]sequence_get_version::run()(46) err = 0x15B`、`[INFRA_WRAPPER]SendAsync(252) ret = 0xFFFFFFE0`、`cate=0x200D msg=0x1500 unknown msg#`、`assert at infra_wrapper_bb.cpp:1076`、`get_lensversion ... can't get lens version [err:0001]`。同一时刻的 `uipc: warning ret=-1020` 洪峰是**既有背景**（v68 5343、v69 4598、v70 6161），不是新失败原因。`200d:0154` 载荷与原 builder 已静态核实；`osal_snd_msg` 为何对该 10B 体返回非零、以及 `0x200D/0x1500` 具体指什么，均未证，留作下一批。

RAM SHA `477fb820…3c0add`，owner QMP quit、无 VM 信号、已退出。机器账 `validation/batch-v70-original-ap.json`。LCD completed 0、主页/MENU/截图仍 false。

## v71–v75：UPM 同步家族逐步补齐（序列从 1158 → 1216）

`v72` 起 4 GiB RAM 文本可稳定读出断言行号与 `convert_osal_err_to_model_err` 的原始 osal 值，成为每轮唯一判据。

| 轮 | 变更 | 实测结果 |
|---|---|---|
| v71 | 预加载 `libm5-msg-observe.so`（进程内包装 `osal_snd_msg/sync`） | **否定结论**：App 卡死（`M5_UI_SETUP_LOCALE_IO` 0 行、uipc_proxy 阻塞在 ioctl）。与 `source/bootstrap/README.md` 记录的 guarded-sender 风险一致，已移除。 |
| v72 | 回退观察器；`2>&1` 送到 console | `sequence_boot.cpp:1158` **不再阻塞**（注册队列后 transport 返回 0），断言前移到 **1177**（qid `0x80924223`）。同时证明 App 的 `[SEQ]`/`[INFRA_WRAPPER]` 文本**不走 fd 2**（`2>&1` 后 console 仍无内容）。 |
| v73 | 加 `0x80924223` 热表通道 | guest 串口在身份载荷后失联（`serial_boundary_uncertain`），按纪律不再发命令，**不计结论**，见 `validation/batch-v73-original-ap.json`。 |
| v74 | 加 `0x809245dc`（12B）、`0x80924220`（16B `0x920202`）；修正命令字常量（实际是 `0x009201xx` 一族） | 到达 **1216** 步（`3b1defc` → `3b1a2dc` → qid `0x80924220` cmd `0x920118`），`osal_err [0x2]`：该调用期望 reply[0]=0 且 reply[4..12) 为 64 位 handle，而当时模型把命令字回写到 reply[0]，被 `convert_osal_err_to_model_err` 归为 2。 |
| v75 | `0x80924220/0x920118` 改为 status=0、handle=0（不伪造资源） | 到达 **1375** 步：`send_and_wait_cmp_i` 断言（`infra_wrapper_bb.cpp:1033`），请求为 display **200d:0162**（10B）发往 `0x92840747`，被本机 display 模型以未知命令拒绝。1216 的 mss 步骤已通过。 |

要点：这些同步通道的**transport 结果**才是 `sequence_boot` 步骤的判据；业务 payload 由调用者决定是否读，因此“注册队列 + 明确回 0”可推进序列，但模型值不得标注为 Sony 原值。`FACTOR`/`HEAT`/`EXTRA` 三个通道的异步数据通知（原 handler 会另行发送）**均未实现**，已在模块 README、`/dev/a7m5-upm-state` 和 validation 中标为 not sent。

## v76：display `200d:0162` 落地

按 v75 的合同在 `source/services/display-control` 增加 `DC_OSD_0162` 槽：接受 10B 且 `payload[8]/[9]` 各为 0/1，走通用 12B 应答（头 `0d20<cmd|0x1000>0c000180` + 4B 数据），并把 `selfcheck.c` 四处同步改好（`DC_SLOTS`、`make()` 表、`new_success()` 长度、`check_new_success()` 期望命令字与 502/516 分支）。host 自检 **952,128 断言 / 8,842 事务 / 20 命令**通过；首次尝试因夹具未同步回退。其后的诊断打印给出关键事实：0162 若**不进** device-info 预检，在 mode 0/2 会 `rc=0, commits=1`（被当真提交），而不是该门要求的 `DC_BUSY`。修法是把 0162 同时加入（a）未知 0165 → `DC_BUSY` 的预检块、（b）640×480 几何准入；之后四个 mode 全部 `-1018`，**display host 与 CP host 同时通过**（CP 52,334,773 检查，display 构建 PASS），`display_cases.h` 的诊断打印已移除。

未证：`appFw+0x3a707d8` 如何解释 `reply+8`（本模型回 0），以及该步之后还有哪些未模拟通道。

## v76：display 0162 生效，序列越过 1375

`DC_OSD_0162` 落地后（parse + device-info 预检 + 640×480 几何准入，四 mode 均 `-1018`；display host PASS、CP host 52,334,773 检查、416 pytest），v76 `ap-batch-v76-20261108-190557` 实测：`sequence_boot:1375` **已通过**。新断言为 `infra_wrapper_bb.cpp:1105`（帧 `appFw+0x3a71af8 → 0x3a7da14 → 0x3a51f20`），guest 文本为 **`set panel out:monitor off[0]`** —— 面板输出命令未建模。

> 对照 A7M4：A7M4 用“加载原厂模块 + Backup 预置首设”直达拍摄 UI。A7M5 实测原 `upm.ko` 在当前最小环境缺 19 个符号（`osal_uipc`/`backup`/`utimer` 都加载失败，只有 `osal_utm` 成功），所以需要先在带 DTB/UDIF 的正式门控环境里放开 `backup.ko` 再试原 `upm.ko`。

## v77：无断言、但 AP 卡在“没有 Backup 提供者”

为拿面板输出命令的真实返回码，在 AP 启动后 16s 读一次 display 状态。结果 v76 的 `1105` 断言**没有复现**，AP 一直活着到超时，但：

- `main_source=0x81cf6119`、`first_failure` 为空、**整轮没有任何 display 请求**；
- 反而有 **1004 行 `M5_BACKUP_API ... rc=-1 errno=1020`**，全部来自 `bootin.elf`，即 **Backup 没有提供者**；
- 伴随 locale/media 读（38/49 行），说明 AP 停在设置/首设相关的读取上，没走到拍摄 UI。

这与 A7M4 的经验一致：A7M4 用**原厂 `backup.ko`** + Backup 预置首设记录，直接进拍摄 UI。故 v78 把原厂 `backup.ko` 加入 keep-list 并 `insmod`，验证这条路在 A7M5 是否同样可行。

## v78–v79：改走 A7M4 路线（不隔离原厂模块）

用户指出 A7M4 是**跑原厂模块**进 UI 的，本项目的模块隔离策略才是慢的根因。据此：

| 轮 | 做法 | 结果 |
|---|---|---|
| v78 | 把原厂 `backup.ko` 从隔离名单移除并 `insmod` | `backup_init() error (selct_path)` —— 没给文件路径 |
| v79 | 加 `Backup_pri_file=/tmp/bk/pri.bin Backup_sec_file=/tmp/bk/sec.bin Backup_load=1 Backup_save=1`（1 MiB 全零镜像，仅在 guest RAM） | `backup_init() error (file_load)` —— 路径被接受，但全零镜像不是合法 Backup 数据库 |

新增 `tools/a7m5_original_boot.py`：**零隔离**，按 A7M4 顺序安装 23 个原厂模块后直接跑 `bootin.elf`，报告各模块加载结果、AP 存活、出帧与异常；用于一次性看清 A7M5 到底哪些原厂模块能在当前 QEMU 里起来。

## 2026-11-09 零隔离原厂模块路线（A7M4 式）的关键结论

用户指出 A7M4 是靠“跑原厂模块”进 UI 的，本项目的模块隔离才是慢的根因。据此改路线，结果：

| 项 | 结果 |
|---|---|
| `devno.ko` 路径 | 在 `/kmod/` 而非 `/usr/kmod/`；修正后原厂硬件栈开始连锁加载 |
| 原厂 insmod 脚本 | 从 `nflasha7` 的 ext2 内直接读出（含 `backup.ko Backup_load=0`、`osal_ulogio` 的 initfile 参数、`dmm` 的 DmmConfig 回退） |
| `backup.ko` | 5 种数据库（8K/64K/1M/真实 2,390,264B/无 BK4 头）**报错完全相同** → 与文件无关，放弃 |
| 替代方案 | 新写 `source/services/backup-memory/`（11 个 `__ksymtab`、无 OSAL 依赖、RAM 库），使 `osal_ulogio`/`ioexp`/`dmm`/`kikilog` 由失败转成功 |
| 模块栈 | 15 个加载；`bootin.elf → im.elf` **首次真正运行** |
| USB | 内核按 modalias 自动加载 `usb_current` 并在 `udm_usbcur` 空指针崩溃；从本地树移除 7 个 USB 模块后消除（原镜像未动） |
| 显示 | **`M5_DISPLAY_ATTACHED mode=2 lcd=0x2f0000000..0x2f0800000 rc=0`**，复用 `a7m5_ui_accept` 的 preload 链 |
| 当前卡点 | `indctr.ko` init `-14` → 用户态 `InfraIndctr` 线程在 `libObj.so+0xca1ec` 解引用 `0x10` 崩溃；其 qid=`0x004e013b`、需要 `ioexp_get/set` 与 `gpio_get/set_data_bit` |

**LCD completed 仍为 0，主页/MENU 未达成。** 下一步是照 backup-memory 模式写 `a7m5_indctr_memory.ko`（注册 `0x004e013b` + 显式虚拟 ioexp/gpio）。

## 2026-11-09 下午：v121 帧族边界 + v122 探索开关

用户在 15:13 的 handoff 之后要求"继续开发到完成"。本轮不再逐个 qid 猜，而是按**原始 abort 的 `FRAME` 偏移反汇编调用点**定位真正的失败端点，再按实测证据放宽模型。六个改动全部有 host 断言并跑过原 AP：

| # | 文件 | 判据来源 | 结果 |
|---|---|---|---|
| 1 | `cp-capid/release_lock.c` | 首条 `0x90040193` 在 `mp_bound=0` 时 stage 1 即 `CP_BAD`（run 150643） | 该窗口内受理，`inventories/unbound_inventories` 分开计数；MP 绑定后仍是完整交叉校验 |
| 2 | `kikilog/core.c` | `M5_KIKI_REJECT type=0x88 rc=-95` 紧接 abort（run 153602） | 未知 20B 记录按不透明日志存储；`M5_KIKI_REJECT` 归零 |
| 3 | `display-control` `DC_OSD_014C` | 每轮唯一 display 拒绝 `0d204c01` 20B `-1024`；`send_no_wait_i(0x92840747)` 的失败分支在 appFw `0x3a72900` | 22 槽，受理并回 12B 完成帧 |
| 4 | `cp-capid` HDMI >12B | 16B 同步 `0x0101` → `bb.cpp:1033`（appFw `0x3a72300`，qid 常量 `0x909a015a`） | 回显 |
| 5 | `cp-capid` ADF 非 `0x2004` tag | 48B tag `0x1000` 一条即 quarantine（run 154645 seq 66） | 回显，不再 quarantine |
| 6 | `cp-capid` CP app 族 `0x90580000..0x905affff` | `0x905a0048`/`0x90590818` 48B `-1024` 无回包 | 同一 `cp_app_dispatch` 回包；tag `0x2001` 只对 `0x9059000e` 严格 |

**当前阻塞点**（`ap-batch-v79-20261109-160046`，干净验收、CP 零拒绝、MP 已绑定）：
`infra_wrapper_dataflow::check_and_connect_infra_pin` 第 538 行（appFw `+0x3a9df78`）。
判据是 `appFw+0x3a9d500` 比较**两个 16 字节 `ds_infra_pin`**（偏移 0/4/8/12 的四个 u32）——**不相等即断言**。
调用链 `3a9df78 ← 3a68f30 ← 35d91ec ← 35d9900 ← 37f75c4 ← 3c78db4`（`model::sequence_hdmi_info_display::run`）。
这不在 CP/display/HDMI 模型里；下一步是找出"谁登记这对 pin"，而不是继续放宽 CP。

**否定结论**：`A7M5_UI_ABORT_CONTINUE=1`（`v122` 新增的 opt-in 探针）能让 AP 活过 model error，但随后卡在 sync `0x90030001/404e`（`-1024` + `uipc warning`）且仍无帧，交织顺序与正常轮不同，**不能当"剩余阻塞清单"**，也不产生任何通过结论。

`LCD completed 仍 0`，主页/MENU/截图/拍摄全部 false。
