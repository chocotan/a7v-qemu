# 原 UI 黑色内容问题与主页／MENU 恢复

**本题显示目标已完成。** v40恢复原拍摄HUD；v41 `135919` 实际完成原主页→MENU→DOWN“Format”→UP“Shutter Speed”→MENU返回，返回的614400B像素与进入前完全相同。新增18项原纯软件setter、原mode2两步变暗混合与真实像素消费是本轮关键修复。v42 `140858` 又通过严格完整像素返回判据，两owner均QMP0/无VM信号/退出；7组保存LCD重新解码与原PNG完全一致。权威结果、原图和复现步骤见 [HOME-MENU-COMPLETED.md](HOME-MENU-COMPLETED.md) / [original-home-menu-validation.json](original-home-menu-validation.json)。

快速自动采样仍会记录上一页或过渡帧：v41自动第二轮return=false、v42快menu_differ=false均保留，不能把新epoch当页面身份。菜单/焦点采用同一v41稳定原图和正常按键消费判定，v42只追加严格return通过，不回填旧标志。原 GPE/MP/framebuffer/LCD/1101链消费成立，物理ASIC、YUV读取、CMOS/成片/录像/虚拟SD写入仍未验。以下是问题分解、早期阶段及原失败记录，不再代表当前主页阻塞。

## 实际运行与收尾

- 原v12 `073317` 首LCD epoch1，source241e431a0、614400B、unit406。raw和PNG完整SHA已重算核同；pixel SHA `a058732fe374201a91ab2ee9885f3fc1c34241a0e355d1717ad9f96b63db8db9`，PNG SHA `4eb57253605c71963d1c5dc42c4bfc2f7f5af572846c270ea6e316045daf52bd`。主看图为均匀黑色，307200个非零B是RGBA4444 alpha，不能称主页。原owner1635954 QMP0／无host信号／双RAM保全。
- 原v13 `073813` 正常MENU两边沿由原App32收到，LCD仍只有一帧，最终menu阶段超时；实际writer正常close，原owner1638394 QMP0／无host信号。原线程核收Main/Repeat/Recv三常驻，ILog未观察到。
- 原v14 `074046` 同一VM、同一resident writer正常ENTER／ENTER／MENU，原App32共六键边沿含第二ENTER prev0、正常OFF prev1。首ENTER使原scr0076→dlg_med016，并产生原LCD epoch2、实际unit407/source241f6f1a0；pixel／PNG与第一帧同。第二ENTER和MENU无新帧，无新UI/raster/assert拒绝。
- v14收尾时host写`request-004.json`出现“文件已创建但内容尚未写完就被读”的竞争，最终原host错误是 **JSONDecodeError**，不是计划中的OriginalFrameTimeout。原结果、空读边界和日志不回填；driver异常路径实际关闭writer、QMP0／无host信号／双RAM保全。因为错误类型不同，旧监督器没有采线程／maps文件。控制发布已补完整文件fsync后原子link、目标存在拒绝，reader也延后尚无换行的部分文件；合成selfcheck核重复请求不覆盖／完整读回／无临时遗留，通过。没有为这个host bug修改guest。
- 原v15 `075757` 新文字布局被动观测32个命中、每次原code16核同、8组请求的字体属性／字符串／布局结果均为1。实际detach、0剩余断点、trace error null，原owner1648041 QMP0／无host信号；host主动OriginalFrameTimeout仅结束诊断，不是原AP异常。没有因此提升页面内容完成。

## v20可读原内容与v21真实MENU委托

修复缓存、原工作图像注册与Blit自动缩放后，generation `1794271375366632988`（93来源、18收据）通过134host／21subtests、三launch前检与交叉构建。v20 `084331` 首原LCD实际显示 `Unable to use memory card. Format? Slot 1`，Cancel为橙色当前焦点，原警告图标／按钮／边框／文字均可读。正常ENTER选择Cancel，原scr0076→dlg_med016；最邻近epoch2是黑色过渡帧，后独立capture取epoch3可读 `Unable to use this memory card. Remove and reinsert the memory card, and then format it.`，不混称同一时刻coherent。MENU两原边沿收到但epoch／像素不变。原owner1683644正常QMP0／无VM信号，writer正常关闭，完整RAM保留。

两张原图 `original-readable-format-cancel.png`、`original-readable-media-caution.png` 已从原run复制并全SHA读回；独立PIL解码逐像素比对LCD slot中的640×480 RGBA4444，全部一致。原pixel SHA分别 `4d359ee67d67f6b6a7faafe3cc23db175ccfaadd1f33abdcd0db40b801794169` 和 `25bd1d8d8bc2da29c040208edbeb54245098411ae5173152b53a36ee63c9b117`。机器分账 `original-readable-content-validation.json`；只提升原文字／图标／LCD内容，不提升主页／MENU或物理ASIC。

v21 `085609` 复用同guest候选，仅被动观察正常Cancel后MENU。每次命中核原code16，实际事件 `0201000f` 委托前景controller `1b50724`（原 `dlg_dbl021_base_controller` vptr `6a8a728`），后返回且无切页；原member表解析到 `1b4e580`，原机器码为 `mov w0,1; ret`。离线解析不冒充该member断点命中。观察器实际detach／0断点／无trace error，原owner1689793 QMP0，无VM信号。

本轮Common线程在原 `37f753c` 等待新队列节点，不能继续说旧boot/20a3阻塞。保存态附近三自链接头属于不同队列，不因地址邻近套用；group2唯一active对象RTTI `sequence_still_record`、原run `3a37e58` 独立记账。App原保存register恢复owner `7fc3cb2d38`、context `+718` RTTI `presenter_controller_manager`，layer0为原scr7240控制器、layer1为媒体对话框。不要将inactive队列旧active或页面名当根因。

当前显式simulate端点按原Default固定发送存在通知；原用户态RM库已有逻辑设备／reject／callback实现。新 `ui-media-empty-slots-v1` 保留旧profile，拟用原df00/df10描述与来源已核的Attr66/67配置，真实 `80d9016e` query9/register3＋原7B状态消息，让原MediaDetect自己生成absence。原Update/StartInOut局部机器执行已证empty→state2/inout0、present／held→state1/inout1；mcmn reject／MWF transport cuts明确，不能提升native。新backend所有权／配置offset／callback源与free路径及两线程集中构建仍在验收，**未原AP通过**；禁止直接写UI／cache／ready或假格式化。

## v25接收线程间隙修复与触摸引导

原v24 `093654` 的精确失败为 `GPE-queue-shape rc=5`：work8/barrier2，active0/failed0，队列0/0/0/0。原唯一receiver尚未重新进入wait是合法间隙。`mp_wait_raster` 只为这个间隙、已排队工作及临时raster锁忙作至多1000次×1ms等待；仍要求原工作与barrier、空队列、唯一receiver及锁内二次核对。duplicate/broadcast/sync/fatal、像素双读、真实free、原1101和LCD SHA条件没有放宽。O2/ASan各3404断言及相关两线程host检查通过。

原v25 `100243` 已连续完成LCD epoch1/2/3，unit406/407/406，源为原FinalFrameBuffer `241e431a0/241f6f1a0`。epoch3显示 `Swiping to the left/right/up calls out the touch function icon and Fn menu.`、手势图和原OK。pixel SHA `7c06ba3274ca2d1fee26f66ee45010aafe267259d974f730c526c9670776c45a`；独立解码640×480全部RGBA4444像素与原PNG一致。公开原图 `original-readable-touch-guide.png`，机器分账 `original-touch-guide-validation.json`。

正常ENTER的原App32 press/release均收到，页面 `scr7240_0001→rep_shooting→scr0132_0001`。后继原10B请求 `0d2045010a0001800100` 在旧display parser返回-1024，未commit/未reply，原 `infra_wrapper_bb.cpp:1033 send_and_wait_cmp_i` 断言。邻近PNG仍为旧引导，不能声称主页已显示。原owner1776582正常QMP0/无VM信号/退出；完整4GiB+16MiB RAM保全后全SHA核同稀疏化，实际回收3110961152B，path/inode/length/mtime不变，ctime变化另记。

固定appFw `3a72ca4..3a72df0` 证明0145请求10B、mode为u16、期望完成12B；原CP `ae42fc8` 将mode0/1转换为同值typed u16，`b11583c` 构造1145及真实结果u32。六例原指令局部验证覆盖AP两输入、CP两转换及成功/非零结果完成，lower apply、logger和delivery cuts明确，未冒充原完整CP执行。证据 `runtime/research/native-media-routing-20261110/original-display0145-check.json`。

新增 `DC_MODE_0145` 只准入已证模式0/1，要求同代显式640×480虚拟panel资产，实际owned配置写入并读回后通过既有queue/owner/rollback/真实request free与原1145流程；不写ready/UI字段、不模拟未证物理apply。原AP/断言未改。模块交叉构建、三launch guard、两线程58host/21subtests通过，generation1794277204412359923。首次gate把旧capid-only目录当生产CP receipt而拒，第二次暴露selfcheck JSON硬编码25；均保留原失败并已按实际生产路径和DC_SLOTS修正。下一原v26同VM正常关闭引导并验HOME/MENU；完成前保持false。

## v26原metadata零值与原字段copy

原v26 `102147` 在首帧前被旧MP decoder拒绝，stage为request-resource-decode。原2176B包在+18是metadata字节0，+19为0、+1a为1；旧代码把整个u16硬要求为1。离线恢复原retained `7ff755f8c0`、两份memoryspace/Bitmap并核原libObj机器码：物理地址、format0、640×480、614400B及原owner全部匹配。对同一host副本只改+18为1即可通过旧decoder，输出原unit406、sequence1、layout3；该反事实副本明确标注且从未送guest。原失败、原包和编译decoder的assert stderr均保留在 `offline-MP-resource-decode.json`，不是修改原AP求成功。

原vtable RTTI为 `mpgrm::fbm::FrameBufferMetaInfo`。`19bbc4` 初始化首字节0，`19bc24` 只改该byte，`19bc88` 把owner+8起28B原样copy；`19e7c8` 将该元数据copy到2176B包+18。这个byte与同一Bitmap resource内的像素format不是一个字段。原AArch64两例执行initializer/setter/copy、无external cut，metadata0/1都实际形成对应原payload；byte9的opaque padding沿实际原wire保留0，不给它编造语义。`original-frame-metadata-check.json`记账，不提升物理含义。

修复只把+18的有限域从1改0/1，+19仍必须0，+1a仍1；其余metadata、完整source、尺寸、资源、Bitmap像素format、两次像素映射/读回、GPE工作/flush/唯一receiver/锁、原request free/LCD SHA/1101检查不变。原完成证据增加实际metadata_byte字段。两种状态各跑原有17组native故障/时序矩阵，增加metadata2/padding1/type0拒绝。两份实际原包均经同compiled decoder和原completion callback ABI通过。集中两worker193host/21subtests、display交叉构建及三launch guard通过，generation1794277964364262464；未变GPE/UI/bootstrap模块按原摘要复用，不重复原VM。

原v26 owner1796911正常QMP0/无VM信号/完整RAM保全，稀疏化按原SHA/路径/inode/长度/mtime核同，实际回收3111550976B。离线root reader初次拒绝kernel停止PC与原image不同，查明原B指令在运行时变NOP；原image唯一jump-table0x7caf30同时绑定code5db894及target5db8d0，剩余12B与两处独立kernel code pin核同。reader只接受这种来源精确可核的jump-label转换，结果显式 `kernel_stopped_PC_exact=false`，不伪称全部原字节相同；三组合成正/负自检和原保存态复核通过。首次工具链路径resolve脱离venv造成Unicorn未找到，原错误留存后保持venv路径修正。

后继v27 `103337` 已实际完成原metadata0/1两种帧：epoch1是metadata0/unit407，epoch2/3是metadata1/unit406/407。可读触摸引导正常关闭后，原0145 seq33已rc0、value1/readback0、原reply发布及原request free0。机器分账 `original-display0145-native-validation.json`。后继原0301请求 `0d2001030c00018000000000` 被旧backend拒，原wrapper1033断言，原owner1804009正常QMP0/无VM信号/退出，完整RAM保留；不回填主页完成。

## 后继0301/0170合批配置

原sequence `3927e70..3929cf8` 在0145后调用 `3a52df4→3a7eea8`，产生0301 12B path/mode/format配置；实际原请求四byte为0。原CP `ae42058` 按byte转换，真实 `b10d684` 写path byte，再构造12B typed `9058003f` 下游请求；原 `b115a3c` 构造1301 12B结果。后继同一sequence还有原 `3a52374→3a778e4` 的0170 bool；原CP `b11274e/75c` 将byte零扩展写完整u32到owned对象+4c4，原 `b115ccc` 构造1170结果。其余同链已存在CP/ADF接口保持，未为未知值增加通用成功路径。

本轮合批追加 `DC_ADF_PATH_0301=26`、`DC_CONTROL_0170=27`，旧slot不重排。0301仅准入原已见全零四byte，0170仅bool0/1且tail0；同代显式panel资源、实际owned配置写入/readback、原result完成、source/actor/queue/lease/rollback和真free均复用同一核心，物理pipeline应用保持未验证。原AP、原断言及UI状态不改。

12例原指令局部验证覆盖0301与四种0170输入的真实请求、0301真实path byte写入和typed lower请求、0170两次完整u32写、两接口0/非零结果完成；logger、下游transaction、native delivery cuts明确，未提升原完整CP执行。`original-display-config-check.json`为证。28命令共用host fault/owner/rollback矩阵、O2/ASan/C90交叉构建、三launch guard与两worker集中回归已过；下一v28同VM正常ENTER后核主页/MENU。原触摸引导/0145/metadata消费与完整主页/MENU/物理CP/ASIC/拍摄分账。

## v28原0301消费及0110后继

原v28 `104421`：0145后原0301 seq38已rc0/commit1/published1、slot26四byte零配置readback0、原request free0；原AP随后实际发出并接收两条9058003f后继配置。再到正常sequence `3928340→3a517f4→3a73618`，原0110请求 `0d2010010a0001800000` 被旧parser拒，原wrapper1033断言，未变更该检查。原owner1814167正常QMP0/无VM信号/退出，完整RAM保全后同SHA/path/inode/size/mtime稀疏化，实际回收3112185856B。0170尚未走到，不能提升native。

原0110 producer `3a73618..3a7372c` 对合法输入分别输出bool0/1、10B请求并等待12B完成；原CP `b110e62/70` 将byte零扩展写独立对象+60完整u32，`b1133f8` 构造1110/12B和真实结果。新增slot28仅复用finite bool parser及同代panel/owner/queue/owned readback/free/result/rollback，不写ready或原AP。原proof现18例，新增两种AP输入、两种CP poison→完整u32写入和两结果码1110；0110的logger/string helper及delivery cuts均明列。

29项共享host矩阵、O2/ASan/C90模块构建、三launch与两worker58host/21subtests通过，generation1794279026710943538；v29原验进行中。新增失败均另记，不回填v25–v28。恢复开发后四轮RAM零洞＋四旧展开root逐树比对保留cpio，合计毛回收14655438848B实际分配块；原保全内容与完整cpio仍留，新增材料/其它活动不混称净回收。明细 `runtime/research/{MP-quiescence,MP-metadata,display-config,display0110}-native-cleanup-20261110/summary.json` 与 `resumed-launch-expanded-cleanup-20261110/summary.json`。

## v29原0110消费与302c业务失败回复

原v29 `105123` 已消费原0110 bool0，seq39 rc0/commit1/published1、slot28/value0/readback0/request free0。后继90050004的48B pin query未被现有endpoint路由覆盖，按原拒绝保留，未伪造pin；随后原 `39283d8→3a57be4→3ac3a68` 发24B `00002c302e00008000000000000000000000000000000000`（prepare_still_ee），旧imaging parser只准type5参数写而拒绝type0业务请求，原3ab1818断言。机器分账 `original-display0110-native-validation.json`，原owner1823320正常QMP0/无VM信号/退出，完整最新RAM仍保留raw以便调查，零洞仅回收分配块。

固定CP原302c入口 `b755f06` 设置参数后进入真实sequence，gate/scheduler/state依赖并未完整模拟；`b756abe` 的f000成功builder本身不能证明准备已完成。因此本轮**不返回f000**。原AP `3ac3a68` 在真实send/wait返回后只在result==f000时返回业务0，f001会保留失败1；同CP协议原3020失败builder实际构造type1/command/cookie/f001。采用明确virtual的不可用302c业务结果：type1、command302c、原cookie、statusf001，完整12B真实OSAL分配/读回/投递/原request free，prepared/ready/frames保持0。这不是原CP302c负分支已执行的声明，原scheduler/RTOS/preparation仍false。

新增unavailable计数与cookie只记失败回复，不累加imaging accepted/handler_effects，不改CAP发布/HDMI状态或原UI。复用既有delivery时显式区分失败业务回复与CAP/control路径，保存source/actor/generation/lease、两次metadata/payload检查、晚期reentry/篡改拒绝和不可逆发布后的所有权。17组host覆盖合法async callback队列、malformed/source/owner/sync/queue/alloc/send/free/晚期改值/代次/reentry；原C90/内核模块导出和两线程回归、三launch前检通过。原指令proof三例明确transport cut，证明AP保留f001失败及原通用负状态格式，未执行原CP302c完整sequence。

新v30只验证原AP是否实际消费这个失败结果并按自身业务逻辑显示后继；直到原LCD内容、正常键和退出齐备，主页/MENU不提升。pin query未覆盖也继续留作独立缺口，不能用通用echo冒充实际pin资源。

恢复开发后的新清理另立 `resumed-launch-archive-cleanup-20261110/consolidated-summary.json`。五旧RAM和四cpio已完整zstd解压长度/SHA核同后移raw，原收据/失败/图片保持，archive keeper及restore-index受保护；精确restore.py已接入新索引并对真实cpio/4GiB RAM各完整check-only通过。累计毛回收23862919168B实际分配块（不是文件系统净变化），当前302c RAM/当前launch/原始输入仍留。归档mode/ns mtime按zstd真实保留行为合成自检通过，恢复路径不覆盖现存文件。

## v31原两失败结果消费与4063单向聚合请求

原v31 `113809` 在同一次正常ENTER后实际消费302c、4073两个type1/12B/f001结果，原cookie8000002e均核同，prepares1/controls1、原reply投递和原request free0，prepared/downstream_applied/frames均0。原AP继续到sequence39294e0，而非被修改的断言；机器分账 `original-unavailable4073-native-validation.json`。后继原2700B/type5 `4063` 被旧parser拒，原3ab1818断言。原owner2231959正常QMP0/无VM信号/退出，完整最新RAM保全；全SHA/path/inode/length/mtime挖零洞实际回收3111063552B，原失败不回填。

保存kernel RAM中原packet `ffffff807e5f8440` 已逐字节读出2700B，SHA `6afcce0e35251b8f4d39019198617b4445de3d4c412e678bd93c103ebbc197cd`。原AP3ab3914..3ab3930明确x4=x5=0，不等业务reply；原CP b435c40..b4365aa把2692B payload按200个typed子命令分派到b43d72a。原指令proof只执行200次派发清单和单向send实参，typed handler均为明确cut；不能虚构一条f001回复，因为原AP本就不等回复。

当前显式功能profile新增一份完整参数待处理槽：同静态cp_state保存2700B原wire及独立volatile读回，双份5400B核同、source/尺寸/原header/actor/generation/lease前后核验、原request实际free后才记queued1/submitted1。没有typed_apply完成或原参数副作用的声明，不增加单handler accepted/effects/dirty、没有业务reply/ready。满槽拒绝第二次；free失败或free后异常保留原内容与uncertain。17组容量、malformed、晚期payload/自持缓冲变化、source/owner/代次、重入、同步、free失败用例在O2/ASan与原C90/frame2048约束构建通过。原AP排队及完整主页/MENU仍待验收。产品实现边界见 `source/services/cp-capid/IMAGING.md`。

此间目标文件系统可用量持续跌至约60GB，低于64GiB余量，已暂停新VM/大构建。新 `cpio-delta-recovery-20261110` 仅迁移151份精确旧不可变cpio keeper：固定原SHA基准、先全内存解码/差分/完整解码SHA，再写总计≤256MiB的新delta、原路径恢复映射落盘并调用真实restore.py完整验证后，才删除旧压缩表示。旧收据/原内容不变，基准/delta/索引均成为硬恢复依赖。合成和一个真实548MB样本已全SHA通过，151项尚在运行时不计计划约31GiB回收；大任务余量守卫不放宽。

## v32完整聚合消费与后继控制合批

原v32 `121038` 已真实保存4063：2700B/queued1/submitted1/uncertain0、两个2700B读回、原request free0、无业务reply、typed_parameters_applied0。主从保存RAM独立读取实际 `wire=ffffffc000a03ca4` 和 `verified=ffffffc000a04730` 的全部2700B，两份完全相同，且与此前原AP请求逐字节一致，SHA `6afcce0e35251b8f4d39019198617b4445de3d4c412e678bd93c103ebbc197cd`。收据 `original-bulk4063-native-validation.json`。随后40f9实际写读/free通过，再到4173 12B请求被旧parser拒，原3ab1818断言，owner2433652正常QMP0/无信号/完整RAM保全；原失败不回填。

为避免同一sequence逐接口重复跑VM，合批核剩余send/wait：4173/402d/4014/40c8/4057分别是12/28/24/332/12B，均等待12B result；原AP只在f000返回业务0，f001保持失败。功能后端只恢复这些精确接口的真实不可用失败结果，不调用未建模异步链、不写ready或原AP字段。最长332B完整原payload由owned快照保存，投递前核整个请求与source/尺寸/actor/generation，再真alloc/readback/send/free；不是通用echo或空成功。4173只准原已核bool，原302c/4073有限值守卫保留，其余opaque payload只走失败路径，不据其值宣称配置已应用。

416f为单向局部policy，原b437b1e对第一byte作input==1，第一输入1时写第二byte，否则只在第二输入1时写1，其余保留。新自持两byte状态及known位保留未知第二前像，实际volatile读回并留下dirty_pending，再原free；无reply、无downstream完成。原12组Thumb字节更新无external cut，另five controls原send/失败解码及416f单向ABI，共28例；source参数构造前段/transport/异步操作cuts明列。144组负结果transport/owner/late-mutation/duplicate故障、21组416f前像/故障及20组聚合队列检查/O2/ASan/C90/frame2048/module通过，三launch+两worker58host/21subtests通过，gate1794284365246464810；原v33已启动，原内容与正常退出继续单独验收。

151个不可变cpio keeper迁移已完成并独立核收，实际回收33807482880B，151份真实restore完整decode核原size/SHA、0失败；基准/delta/映射永久保护。详见 `IMMUTABLE-CPIO-KEEPERS.md`，不得因新gate启动就删除旧launch1794281614475751266/root.cpio。完整主页/MENU与成片仍false。

## v33后继控制通过与另一线程409d首次拒绝

原v33 `122020` 已实际消费4173/402d/4014/4057的f001结果、416f局部policy与既有40ed，原日志seq121..126，原request均free0。416f第一byte0/known1、第二byte0/known0，正确保留未知第二状态，dirty_pending1；40c8该分支未走，不提升原消费。机器分账 `original-sequence-controls-native-validation.json`。紧邻ENTER的host读回一度正常返回旧epoch3触摸引导，不冒称新主页或coherent。

首次新CP拒绝是另一个原thread550的409d，12B `05009d402e00008000000000`，seq127旧parser返回-1024并全局quarantine；后继CP app -1020是连锁结果，不当新的独立根因。原assert来自3ac3168的send/wait。另一个显示线程随后原014e16B `0d204e01100001800300010000eb8080` 被旧display parser拒。原owner2620432正常QMP0/无信号/退出，完整RAM/CPU/原请求/失败保留。

固定原409d handler b43a294虽写局部u32，还发原helper/异步callback；当前不能以本地写入返回f000。将其精确12B/12B result加入已有显式f001不可用分支，整块原输入保存/前后比较与source/owner/代次/队列/free合同保持；原AP3ac3168真实失败解码新增两例，原sequence合同共31例。

014e原完整AP producer3a73ab0产生mask3/mode1/color `0300010000eb8080`，原CPb11748a将同8B转换到2001:0202的16B typed lower请求，mask3保持3，b11560c构造114e/12B携带真实result。原局部四例覆盖完整AP构造、CPtuple转换、0/非零结果；logger/transport/physical apply cuts明确。首proof把typed opcode看错为2022而拒，原输出01200202保留后按原指令纠正为0202，未放宽wire或修改原AP。

新display只准这一原已见tuple，独立slot29/30slots、同代640×480panel、owned8B写入/readback后走原114e与request free，不宣称物理plane/color已应用。162组负结果、30slot display原矩阵、20aggregate/21policy及三launch/2worker集中构建在验；通过前不新VM，原主页/MENU仍false。

## v35原015d/4000消费及精确序列回复长度

原v35 `124125` 的015d mode0 slot30已commit/readback/115d回复/requestfree通过；4000模式转换接口也已实际消费f001失败并继续，既有4072参数已原写读/free。后继原3003 type0/24B被旧parser拒，原3ac36fc→3ab1818断言，owner2643615正常QMP0/无信号/退出，完整RAM/CPU/原wire/PNG保全。原结果见 `original-015d-4000-native-validation.json`，正常收尾零洞不改变原内容或失败结论。

静态原窗揭示3003的reply不是12B：原3ac36ec设置x5=16，原CPb7567e0..b756840也实际构造16B，+12..15来自四个原对象flags。本模型不能推定这些硬件flag，更不能回准备成功；f001失败回复只把它们作为“不可用0/非Sony数据”，原AP的失败返回不读取这些值。原函数用zero/poison两组flags执行，f001均保持失败1，f000测试值仍返回0，未修改原cmp。

同时核清同一3ac3740共享运输的3000/3001/3006/3007/3012/302c/3030，均为24B请求/12B结果；未知30xx不凭前缀准入。对这八个精确原command的虚拟不可用结果保留type0、原cookie/command、source/actor/lease/代次/完整payload快照/真实reply投递和原request free；3003独立16B，其余12B，全部f001，不执行RTOS序列/准备/开始/停止。原25例运输/失败解码proof明确registration/transport/原生命周期tail cuts，不提升原RTOS或Sonyflags。

306组结果路径fault、31display原矩阵、20aggregate/21policy/O2ASan/C90/frame2048及三launch/两worker统一gate通过，后继v36原验继续。原CP准备/typed4063/物理颜色应用/主页/MENU/成片仍false；“接口收到失败并继续”只记协议消费，不记这些业务成功。

## v36序列结果实际消费与4073另一原分支

原v36 `125010` 已实际收到3003的16B/f001结果，并继续到3012的12B/f001结果；原request free/发布均通过，prepares计数2→3，prepared仍0，机器分账 `original-sequence30-native-validation.json`。当前上层多线程的abort输出与kernel日志会交错，不能把printf行序当全局事件顺序。

后继原4073出现新bool1：`050073402e00008001000000`，旧有限接线只准zero4，因此按原策略拒。原fatal栈在3ac612c，不是此前3ac6758；两处都等待12B、从result+8比较f000并保留失败值1。已按该原bool1分支补入source proof，控制ABI共37例；只把4073输入域改0/1且padding仍0，与4173同样约束。仍返回f001不可用，不借此声称原异步应用/CP→release后继已经执行。

结果型用例扩为18组输入×18fault=324组合，另加4073/4173值2、255和非零padding拒绝六例，原其它检查不放宽。下一统一gate通过后原v37继续；原v36 owner2651364正常QMP0/无信号/完整RAM保全，zero-hole清理保持原path/inode/size/mtime/fullSHA，旧失败不回填。主页/MENU和typed4063/RTOS/物理功能仍false。

## v37异步013e作用域来源与明确不可用结果

原v37 `125946` 已实际消费4073 bool1的f001结果，原回复发布/原request free0并继续。后继来自原作用域qid80946114的013e8B异步请求 `0d203e0108000180` 被旧display来源guard拒，原3a71990→3a738d4断言。原AP函数原文案为vdf_get_yuv_read_start，不应按名称臆测为无副作用查询。机器分账 `original-4073-bool-native-validation.json`。

从该原保存RAM恢复唯一app页表并核原代码，`app+9de3768` 作用域对象首word实际为80946114；原producer3a738b0/b8把该对象传给3a718c8，原helper3a7195c加载首word，再原osal_set_msg_src和send。不是主临时source81cf6xxx；新模型仅对013e接该80946xxx范围，其余写入/通知来源策略不变，仍须同一原im actor/leader/mm/start/exec及固定原资产。证据 `original013e-scoped-source.json`，没有写guest对象。

固定CP lower013e `b117218` 构造原2001:0309/8B请求并等待lower事务；lower错误时真实返回ffffffff。原b114d98把结果u32搬运到113e/12B，未要求固定成功。因此功能后端明确YUV读启动不可用：独立slot31/32slots记录known failed scalarffffffff，owned读回后真alloc/读回/send/原request free，以原113e回复携带该失败；不提供buffer、不写ready、不宣称YUV读已启动。队列空且async consumer最多1；duplicate/broadcast/sync仍拒，同代panel资源核保持。

局部原5例覆盖完整asyncproducer、原helper从作用域对象读source、原lower失败及两种结果builder，allocator/memcpy/transport/lower错误注入cuts明确，不冒原native transport或物理读执行。32slot原故障矩阵、额外来源隔离/原8094qid读回/ffffffff字节及receiver形状检查通过；第一构建漏result32writer编译拒已保留，后复用原put16写上下16位，未放宽结果校验。显示host/cross已过，CP/三launch/2worker合批继续，原AP新013e尚未执行，不提升主页/MENU。

原v37 owner2659359正常QMP0/无VM信号/退出，完整RAM保全后同SHA/path/inode/size/mtime零洞收尾；最新原内容保留。下一原v38仍正常ENTER，观察新LCD和原异步失败处理，不用host插入完成事件、callback或ready解堵。

## 按用户加速要求合批剩余28个显示接口

原v38 `131601` 已实际消费异步013e：source80946114、8B请求、slot31 known failed scalarffffffff/readback0，真实113e投递/原requestfree0，原AP继续到显示路径0111/36B。未启动YUV读取/ready，机器分账 `original-async013e-native-validation.json`。原0111旧parser拒而触发原3a774a8→3a72318断言；owner2675787正常QMP0/无信号/退出，完整RAM保全/原失败保持。

用户要求“批量做，加快速度”后，同一固定原AP显示producer区域和CP结果builder一次性枚举，并排除既有32项、数据型16/18B查询及未证回复。新增28个精确command/request-size/12B result合同：014b/016a/016b/016c/015f/011f/0120/0164/011e/0159/0111/015e/0161/0404/0409/0401/0402/0400/0408/0405/0406/040a/041e/0131/015a/0128/0169/0135。不是“按前缀全回复”；最大原请求176B，未知/错误tag/尺寸/source/owner/代次均拒。

每项只恢复明确unsupported ffffffff结果，单独slot及完整原payload快照、独立owned failure scalar/readback、投递前全payload比对和真实OSAL分配/投递/free；不写对应配置、不宣称原operation/物理apply/读/ready成功。原AP原断言/错误判定保持。原CP28个结果builder分别执行ffffffff与非零poison，56例原结果opcode/12B/u32payload全部核同，logger/transport/operationhandler cuts明确。编译后的核心有限表也与固定AP/CP源窗口逐项核同，详见 `original-display-negative-batch-check.json`。

60项共享host矩阵覆盖旧成功配置和新失败操作：完整opaque非零payload、最末byte晚期变更拒绝、错误长度/tag/source、queue/duplicate/reentry、分配/发送/free异常、resource/owner/generation与rollback；一次集中O2/ASan/C90/三launch/两worker通过后再一轮原AP，不重复逐条跑VM。显示host/cross当前已过，最终组合仍须按新gate收据核收，不能把源码60项称作60业务已完成。原主页/MENU尚未通过。

## 旧host四线程条件已被原源码更正

原Input ctor `d0364` 确实创建I-InputILog。其GOT2c38b8的固定RELATIVE addend指向 **d6848**。完整原函数说明：未启用playback（owner+271=0）时，原线程自身清go flag、输出exit路径并`osal_exit_thread()`。所以要求它永远常驻是host验收错误，不能通过强建／保活线程修复。

监督器现在只要求原Main／Repeat／Recv三核心线程，ILog是否观察到另记，`original_input_four_threads_observed=false`不改成true。原MP帧provenance也按同epoch真实completion log标为`original-MP-final-framebuffer`，不沿用旧Proxy标签。guest二进制／虚拟硬件未变，两线程host回归通过；旧v12四线程失败保持历史。

## 从原保存RAM恢复诊断，没有再跑VM补文件

v14没有guest maps／线程快照。`recover-user-root.py`复用既有原5.15页表reader，从保存kernel task记录的comm／PID／mm／pgd恢复用户root，并用实际停止PC核原kernel机器码；对原appFw代码指纹反查实际可执行PTE绑定唯一app base。实际root **27e292000**、app base **7fc430b000**，读了590份页表，未把只读校验mmap当执行映射。`offline-memory-root.json`明确线程未重建，不伪造/proc输出。

随后复用input/media与UX reader，libObj bias由既有经过完整ELF／映射身份检查的display-padding owner日志导出，并再次读回原libObj机器码核同。原对象图8个Layer、35个node、16个隐藏，图形dirty末态0；没有AppFw stack所以draw计数保留None。末态dirty0和bit8已处理标志不是根因证据。

## 文字资源确实存在

可见view_string内实际存在`MultiLineTextSprite`（widget+830，固定原RTTI），字体RecordPtr与字符串RecordPtr都非空。原内存中实际英文包括：

- `Swiping to the left/right/up calls out the touch function...`。
- `Unable to use this memory card.\nRemove and reinsert...`。
- 原OK文案。

这些不是host生成的UI文本。字体为原type23组合字体记录；原fontlist、UniversOTS／HeiseiKakuGoth／MYingHeiC等LTT原文件存在。不能继续把黑帧归因于“没有英文／没有字体文件”。

可见TextSprite末态a5=3、a8=9、layoutrefe8=0，但这只是源码定义的freeze／cache生命周期状态，不单凭它认定异常。原getString／getFont字段与raw记录已保存；原12d848字体／字符串／布局的8组全部返回1，推翻“早期布局读取失败”的候选。

## 共享图像分配失败已由原执行证明

原v16 `080917` 观察 `12b0d4/12b11c/12b1c0/12b148`，32次硬件断点命中均核原code16。8组请求覆盖原 `DecodeImageRequest` 图标和 `RenderTextLineRequest` 文字，尺寸／格式查询均返回1；原 `1226d0` 缓冲分配均返回NULL，最终ImageData也均为NULL。文字例包括558×34/format8、68×36/format7；图标例包括600×280/format7、640×60/format7。这是实际共享失败点，不能继续归因于早期字体或布局读取失败。原观察器detach、0剩余断点、trace error null；原owner1653611 QMP0，无VM信号。host诊断主动超时保持失败原值。机器分账见 `original-image-allocation-failure.json`。

原 `1226d0→1364c4→136310` 先查询arena注册树。保存RAM中ResourceManager `5555d2f6a0`、CacheManager `5555d31f50`、allocator `5555d31ee0` 的实际字段和原字节均已存档，allocator树为空。原AP唯一直接 `ResourceManager::addArena` 调用位于 `19533cc`，完整生产函数为 `19531e4..195344c`；固定ELF指令在 `1953230/1953280` 读取 `Backup_read_8Byte(0xfa0191/0xfa0192)` 作为起点／长度。表 `6c1b890` 的三项为mpMemoryHeap `5c2040`、mpMemoryHeap2 `340000`、mpTextHeap `200000`，合计 `b02040`，最小／最大尺寸和类型策略保持原值。实际保存态表count=3、rows非空，但起点为0；当前provider未实现这两个原资源，长度不足会在首个addArena前返回。

原日志另有 `libInfraCacheMgr.so` 不存在；仅凭该日志不能认定其是必需生产者。已明确找到原AP自己的注册函数，因此修复走该函数的真实资源输入，不新增替代库，不直接填树。

## 当前修复与下一消费者

新增显式 `A7M5_UI_CACHE_RAM=virtual-ui-cache16-v1`，仅提供 `0xfa0191/0xfa0192`；其值是 **虚拟／not Sony data** 的 `[2e0000000,2e1000000)` 16MiB backing，足以容纳原三arena。启动时与原保留区、kernel、initrd、LCD、MP和MPR逐项排除重叠，内核memrsv与GPE地址profile使用同一生成来源；provider核隔离model和精确保留token。未选profile时仍原Backup路径。原AP及libObj、arena配置表、字体与图像资产不修改，原分配与失败检查仍执行。

交叉构建和原MP完成ABI检查已通过；首集中门禁错误地将其自身重跑产生的带时间戳MP收据当作“不得变化”，在新VM前拒绝。失败日志保留；已修记账边界，按源码／产物摘要核同复用四个成功阶段，继续三项launch前检和两线程host测试。缓存backing随后经v17原AP实际消费，见下；可读主页／MENU仍false。

v17 `082707` 已由原AP注册三arena：`2e0000000..2e05c2040`、`2e05c2040..2e0902040`、`2e0902040..2e0b02040`。两项原资源均实际读到，原表／注册函数未改；`original-cache-registration-validation.json` 独立记账。此前集中检查134项host＋21子项、三项launch前检及交叉构建已过。

本轮后继首个GPE请求是原48B **SetWorkImage，op6**，旧decoder不支持而按原策略拒绝并停止receiver；因此没有LCD，host仍失败。原owner1665541 QMP0，无VM信号，完整RAM保全并按合同稀疏化。不得把三arena注册提升为原图像／可读页面已通过。

固定libgpe原 `a818` 发送8B头＋40B描述；与普通16B绘制头不同。原 `d9b8..d9fc` setter只写所选engine的 `312a8/312d0`：描述0..27及32..39，保留28..31 padding，不发完成消息。新增精确decoder只接受已观察到的physical-only、RGBA4444尺寸／stride／span边界；native核owned RAM映射，持raster mutex调用原setter，并读回原有效字段。原68B代码完整加入ABI pin；独立原AArch64六例、零external cut，验证两引擎隔离／padding保留，原queue/free/像素仍不由该局部测试声称完成。记录 `original-work-image-check.json`。

v18 `083225` 原工作图像setter已消费且readback1；后继首600×280图标Blit因软件错误要求scale1.0而拒。固定原e2f0→c8b0在此等尺寸非平铺路径不读scale字段；实际原包scale0／1.0生成27项完全相同的命令与sprite输入。修正该guard后v19 `083651` 已实际消费首6笔原图标Blit，但后继33→68像素宽、height6的原控件纹理被软件“BitBlit只能等尺寸”限制拒绝，无LCD。两轮原owner均QMP0／无VM信号，RAM／失败保留。

原e2f0在尺寸不等时合法调用d9fc StretchRotate，非平铺时缩放因子直接取目标／源尺寸，scale字段仍不读。局部原执行补齐真实internal PLT relocation后，实际请求产生原zoomX=68/33、zoomY=1.0，scale0／1.0命令和sprite输入一致；初次proof漏内部PLT导致fetch0x8ef0原失败保留，不作为原AP故障。CSL编码／hardware submit cuts均明列，不宣称物理像素通过。软件现复用既有nearest栅格和全部格式／旋转／span guard，由实际尺寸决定拷贝或缩放，不再按入口名称误拒；独立2×2→4×4颜色矩阵同时覆盖BitBlit／Stretch、raw74两值和scale0／1.0。原像素／LCD仍待下一轮实测。

下一核图标／文字实际像素及后继原GPE消费，然后同VM完成首次使用导航和主页／MENU像素验收。不得通过写可见位、清freeze、假图像、host绘字或独立生成PNG替代原AP页面。

原first-use内存卡错误与按键业务是否等待sequence另列，不能从dlg_med016名字猜等待原因。后续需要原业务/焦点实际消费和内容验证；不靠多按几次键或页面日志冒充MENU。

## 证据位置与清理

运行原件在各`runtime/runs/ap-batch-v79-20261110-*`；当前源码调查在`runtime/research/native-media-routing-20261110/black-dialog-*`、`original-input-logger-thread.kuna`、`native-text-layout-v15.log`。首MP-LCD机器收据为`original-MP-first-LCD-validation.json`。所有原失败与图片不回填。

已完成每轮RAM的同路径／inode／长度／mtime／全SHA稀疏化，保留完整可还原内容；本项相关收据`MP-scanout-first-frame-cleanup-20261110`、`first-use-native-cleanup-20261110`。只计真实分配块回收，不把4GiB逻辑长度当已释放。v16另按 `image-create-native-cleanup-20261110` 完整摘要、活引用及inode/mtime守卫稀疏化，实际回收3111813120B；初次相对caller被守卫拒绝，未变更RAM，原拒绝留档后改绝对路径执行。预算不足时另处理已结束历史040400的零洞，所有RAM内容仍保留。新VM／RAM保全前继续64GiB余量和具体预算，host /tmp仍不存实验输出。
