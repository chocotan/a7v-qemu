# 原 AP / UI bootstrap 记录

本机隔离 QEMU，使用本次 `dev.tar` 的原内核和用户空间。当前验收目标是原拍摄主页面与 MENU/返回；原像素与输入尚未通过，下面的启动进展不能当成 GUI 成功。

## 已闭合的启动问题

- 原 `bootin.elf 'target=qemu ' dmode=3` 能启动原 `im.elf`。
- 原 `libMWF` 的 MonDrv 需要两个共享 RAM 资源属性。`source/bootstrap/mwf-memory.c` 仅在显式 profile 下提供 `fa0028=201000000`、`fa005d=1000000`，范围来自本机 guest 的原 `:ex` 保留区。其余 Backup API 保持原实现；没有合成参数库。
- ap-v5 越过原 MonQueue 空指针，继而暴露 USB 硬件线程异常。ap-v6 采用 A7M4 已验证的方法，在派生 RAM 根树隔离无后端的 USB 库/模块，原 im 保持运行。原归档及提取文件未修改。
- ap-v7 的 monitor 输出只有 472 字节，输出环没有满。日志背压不是本轮阻塞原因。

## 早期阻塞（v7–v10）：GRM → DMM open

原 IMDB 将 GRM 分给 THREAD_INFRA0、CameraBackground 分给 THREAD_INFRA2。原 im 依次 join Infra0/1/2。ap-v8 取得主线程用户栈：`libosal_utm+f70 → im+31a8`，确认当前在等第一个基础设施线程；最后一次解析 CameraBackground_init 不能证明它正在阻塞主线程。

原 THREAD_INFRA0 内核栈的两个实际返回 PC 与原 `grm_ma` 的完整代码匹配：外层 MA 同步处理内，向 `0061003c` 发 DMM open，再在 `014c0424` 等 `8020` 回复。真实消费者检查 sequence，并读取三个输出，不能用空成功替代。ap-v10 被动观察又确认外层 `osal_snd_sync_msg(014c0424,...)` 来自 `libObj+111ee0`，没有返回。

详细原字节、分组、完整 ABI 见 `runtime/research/camera-background/2026-11-07_CameraBackground-report.md`。原/P1 DMM 的 `.text/.init.text/.data/.rodata/.modinfo` 已逐字节核同；本次 P1 自带 `DmmConfig.bin` 62544 字节，SHA256 为 `2a3159623ea246ec62caeb10f1b0786f3a7b40ee5291390e81bc7876bf6dc798`，可作为同机型的原文件输入进行明确的本机实验，尚未据此宣称与原主系统设置相同。

DMM 的唯一 Backup 导入不能简单以错误返回代替：原回调忽略读取状态，并读取未初始化的 output。`backup-unavailable` 的拒绝报告保留。新的 UI-only profile 显式声明 `51000f=0`，仅用于不启用 SSBI 额外查询的功能策略；它不是 Sony 工厂值、不是参数库，Backup readiness 仍为 false。模块构建、原 allocator 实际消费与后续图形验收分别记账。

## 观察器自身的失败与修复

ap-v8 的非主线程 ptrace 检查超时；只主线程有 detach 完成证据，不把该轮记作三线程通过。该轮仍正常 QMP 退出，原超时保留。

ap-v9 的全局 dlsym 观察器改变了其它 DSO 的 RTLD_NEXT 调用位置，使 IPC interposer 解析回自己。这轮 IPC 内容不能当成原请求证据。修复为只修改原 im 的 `1bd80` 导入槽；先核完整 im SHA `722bf6ba4864ddbaa8e6455e9c60d7b412961568b9ce2654f7a680e483290d00`、原调用指令和已解析的原 slot，再写入并恢复原页面权限。不再导出 dlsym。ap-v10 已实际显示 `im-only armed`，恢复原 loader 进展并记录来自原 libObj 的 MA 请求。

`tests/test_bootstrap.py` 检查单观察器及两个预加载库组合、启用/禁用、参数/返回码/errno/原数据不变和坏指针安全拒读。原内核未启用 CROSS_MEMORY_ATTACH，后继 `/proc/self/mem` 在本轮也未读取到载荷；`observed=0` 不是全零原消息，不能据此推断消息长度或内容。

## 图形接线

`source/ui/` 的软件 GPE/LZ 已有 host 和交叉构建证据。`source/bootstrap/ui-install.c` 负责在原 im 解析 grm_init 后、原绘图启动之前显式安装，核本机 DT model，保留原 handles，使用与 guest 相同的 18 个保留区。`source/bootstrap/build.py` 生成 profile 和输入/产物摘要。

`source/display/` 正在实现同步原 proxy 复制与同提交功能 LCD 消费；原图、真实 callback、MENU 输入及退出尚未验收。仅 preload 图形 DSO不会自动安装。UI 安装、真实 raster、原 bitmap、虚拟显示消费、输入与截图需全部分别保留证据。

## 运行账

| 原运行 | 结果 |
| --- | --- |
| ap-v5-20261107-002053 | MWF 资源被实际调用，随后原 USB 内核异常 |
| ap-v6-20261107-003354 | 隔离无后端 USB，原 bootin/im 保持运行，GUI false |
| ap-v7-20261107-005345 | 三类 kernel 栈、原模块/映射、472B monitor 环；GRM DMM 等待 |
| ap-v8-20261107-010953 | 主线程用户栈确认 Infra0 join；检查后继线程超时，保留失败 |
| ap-v9-20261107-012652 | 全局 lookup 导致观察器自递归，该轮 IPC 无效 |
| ap-v10-20261107-013734 | 私有 im lookup 实际安装；原 MA 请求未返回，GUI false |

原件及各轮 console、QMP shutdown、上传读回摘要都在对应 `runtime/runs/`，不复制进公开文档。

## 后继原运行（v11–v23）

- v11 首次实际加载 UI 资源模块，原 DMM 在日志区域查询失败后使用空地址。v12 按原顺序装载原 ulogio、同机型 P1 的 `ulogio.bin` 和 DMM，两个模块均 Live，真实日志RAM服务恢复。原 kernel Backup 的 read 按字节数返回，v2 provider 已纠正为1字节，并给未知 datasize 错误，走原 ulogio 的已核安全回退。
- v13 原 GPE 库尚未绑定全部私有导入；v14 用真实 `RTLD_NOW` 后 GPE install=0。v15/16 内容证明 DF 的 free/size 仍在原 lazy PLT；只允许固定原 relocation/磁盘值/32B PLT/RX身份的那两个正常 loader 状态，外来 pointer 仍拒绝。
- v17–v19 发现 native BL 周围没有可分配页。固定1MiB网格及实际 VMA free-gap 扫描均保留失败。最终仅借原 libObj `2a1000` 未属 PT_LOAD 的对齐保留页，完整核归属并保存/恢复整页内容与 PROT_NONE；没有占用陌生 VMA。
- v20 原执行暴露无后端指示灯线程异常；派生 IMDB 仅关闭 qemu 的 LED/触摸两项，原 SHA、原 mask、全差异和 guest 前后读回均记录。v21 的 MP native DMM 地址不在原 UC 映射；v22 明确新增独占的虚拟 DMM UC 范围，不称原 Sony 内存合同。
- v22 后继错误由原 `Backup_nread` 的两个未初始化输出产生无效 CPIR 映射；故障 PC 是原 `strncmp` 首读，不是 memcpy。完整证据与现场复算见 `runtime/research/mp-startup/`。
- v23 `ap-v23-20261107-033914`：完整原 `/system/mpImages.dat` 经 loader 进入独占真实 DDR，并由 guest `/dev/mem → dd → 原OpenSSL` 重读 SHA `17a961...df6a6f`。原 `fa0254/fa0255` 两笔 nread 实际各返回8，provider还对整个RAM原件再次核SHA。GPE install=0、padding borrow核同、功能LCD install=0。**原 Application_System_Init 首次实际进入 AppFw 线程**，后继在 TextRM init 的真实错误返回上主动 assert，尚无已消费像素。

## 后继原运行（v24–v32）

- v24 在工作目录提供原 `fontlist.dat` 为 `TEXTRM_FONT_LIST`，读回原 SHA `8bbce5...ffa9c`，TextRM 初始化继续。后继 BT 日志对象为空；v25 关闭 BLE/Classic 软件接口后触发 AP 缺接口断言，已撤回，不再沿用该派生 mask。
- v26 保留 BLE 接口，仅对空 BT 日志对象 serialize 返回原调用者支持的 false，日志不发布；后继原 `kikilog_set_notify_cb` 返回 -127。v27 尝试原 inter-CP 模块直接在硬件初始化异常，原失败保留，不重试装载。
- v29 的真实内存 Kikilog 模块因继承 proprietary OSAL taint 后引用 GPL-only export 被内核拒绝。v2 改用全部44个普通 export，保留原license/vermagic；v30 `ap-v30-20261107-051236` 实际加载返回0。新失败转为 `InfraAppRemoteBoard` 对空共享RAM执行 `memset(0xffa0,0,0x435c)`。
- 原 RemoteBoard 完整三个消费者已保存于 `validation/remote-board-abi.json`：`fa01a3` 为物理地址、`fa01a4` 为长度，原初始化及接收写入均落在 `[0xffa0,0x142fc)`。UI资源总span扩为 `0x240000`，完整 CPIR 仍保持原字节/摘要；其中 `[0x2f1220000,0x2f1240000)` 独占给原Board，启动前读回128KiB全零SHA。v31 `ap-v31-20261107-051917` 两资源被原程序实际读取并继续，后继到原 UPM `register_callback` 的电池订阅错误。没有生成远程协议包，也不宣称远程硬件完成。
- 原 `upm.ko` 初始化无条件依赖 CP共享RAM、`0xfc595000/0x200` 和IRQ75，未直接加载。最小有状态实现移交 `source/services/upm/`：显式 stable-external-mains 功能输入，保存订阅、同状态GET及迟滞、REMOVE、有限原请求窗口通知，未知命令拒绝；114原4224路由保持未实现。模块UND33项全部普通export，host/ASanUBSan及构建分别有receipt，不等于guest全部消费。
- v32 `ap-v32-20261107-055901` 用显式 `level=100 lower=20 upper=30`，这些是功能输入，无Sony物理值含义。原 AP 实际发 `qid80924222/source80920021` 的16B `{920118,0,920013,80920021}`，服务保存真实订阅并返回0，`notify=0/retained=0`，未制造首通知。之后原AppFw报告 `SEQUENCE FATAL ERROR`，FP链 `3b26924←297a874←2a88d20`；正在追原错误上下文，不能把通用fatal函数当原始原因。

## v33：boot-factor 查询实测

`ap-v33-20261107-062928` 仅加入两导出的被动boot观察器，未接回复服务，原LCD安装rc=0。原 AppFw 返回PC `3b1cfa8` 实际 alloc=0，`3b1cfc8` 实际 sync=-1020；40B请求命令为920111，原header source=`a5a5a5a5`，是分配器默认标记，不能当owner lease。请求余36B没有在调用点初始化，poison/旧字节不当启动记录。完整原行、摘要、正常QMP退出见 `validation/boot-query-observed.json`；无queue与无consumer仍未进一步动态区分。

原fatal已由旧FP/栈三字 `{19,27,4}` 和固定原文本定位到 `model_api.cpp:1703` 的 `get_boot_factor`；`2ca257c` 是32B boot-factor model getter，并非错误上下文。原body+16诊断名为 `key_level`，在已核 `rep_boot_controller::init` 中只进日志，但不推广为全局无消费者。PowerButton raw2、boottype/其他字段域及数据来源分别有证据；loader COLD枚举不能直接套用为body boottype。

独立数据服务候选要求九个字段全显式输入，不含默认合法数组；原物理字段含义与本机功能配置分账，未运行/未消费不提升。原查询40B的+4是bootkey，不能套用16B电池消息的业务rc位置。

## v34–v35：完整本机启动记录实际消费

v34 `ap-v34-20261107-071839` 在AP启动前返回-EBUSY；v1模块/构建保留于 `runtime/research/boot-factor-build-v1-history/`，具体init出口未采。原OSAL指令证明boot队列低16位4127创建时broadcast=1，它是配置而非consumer；v2只修此混淆，继续拒绝queued/async/sync消费者和异常配置。首次v2构建在仍固定version1的检查处拒绝，原失败保留；同步精确version2检查后通过，未弱化license/vermagic/export守卫。

v35 `ap-v35-20261107-073414` 实际status=`{0,0,1,0}`，注册成功。原AppFw真实40B query返回0，观察器在同一原映像/本轮bias下读到global32由`{27,4,0,...}`变为`{2,0,1,0,...}`，完整32B两读均等实际回复投影。主独核原行/摘要与QMP收尾，见 `validation/boot-factor-consumed.json`。这证明本机功能记录被原model消费，不表示物理Sony记录已还原；原caller free返回尚未直接观测。

后继 `SeqQueueCommon` 在 `libmpr.so::mpr::Init` 主动assert：真实bias=`7fdc48a000`，原文本 `app_dmm.cpp:41`，调用链 `libmpr+34fc74←d6278←appFw+3ad9ac4`。调查确认需原 `/dev/stream2` 的32B物理区段表ioctl及真实mmap，不能只给Backup RAM值；固定逻辑窗640000000+20000000不在现DDR，需明确typed DDR backing。三映射后还有原capidtbl24B同步请求，未实现前不能空ACK。现有MonDrv全局fa0028/fa005d保持一致，正在核共享小区布局，避免按caller返回不同地址。

## v36：真实stream2与正常public表协议切片

被自动审查拒绝的私有导入槽候选未部署，18份半成品与摘要已冻结到 `runtime/research/mpr-capid-blocked-history/`。替代使用原kernel `osal_reg_public` 正常二槽注册；原应用分配/发送/接收/free及导入槽保持原样。原PUB文件先由guest哈希，随后隔离到自动加载路径外，从未加载其硬件实现。

`ap-v36-20261107-093249` 已真实验证三个typed域：同一DDR双映射、独立`/dev/mem`对照、192B产生/恢复、FD关闭后VMA可用、fork继承FD拒绝及VM_DONTCOPY；见 `validation/stream2-native.json`。原MPR七笔8B资源读取实际发生，现有Mon全局值保持201000000/16MiB，原库共享布局补核也已主核。

正常public服务先如实拒绝三笔域外请求且不污染本表；随后原1000/1001/type1/1002四笔实际分配与enqueue成功，receiver按原request qid的四次free均返回0。QMP停机物理读回表头由`{1024,0,0,0,0}`变为`{1024,1023,1023,1023,0}`，全部metadata记录仍0。见 `validation/cp-capid-native.json`；末次AP reply free返回与原CheckState尚未直接观测，不提升为完整CP/拍摄。

后继失败的准确位置为 `sequence/sequence_cold_boot.cpp:154 / error0xd4`：原SIDB `Backup_nread(a50000,g_macAddr,6)` 返回不等于6，唯一映射407→d4。主独核cold SP7fbdae0750、SP+98=d4；早先根据共用fatal尾部猜line41不成立，该早期解释已保全到 `cold-sequence-v36/main-earlier-interpretation/`，原run未改。

媒体查询gate越过不等于媒体服务成功：原GetMediaIDByAttribute忽略transport W0，初始error/count0可能保留；v36三零ID不作有效media证明。正在补窄被动观测，并核SIDB六字节身份的实际用途与明确本机实例数据合同。90280964三笔已定位为时间/license累计服务，未证为本次原因，保持域外真实错误，不实现或更改其计数/flags。

## v37：原SIDB身份与原媒体空列表

`ap-v37-20261107-101654` 使用 `runtime/instances/menu-ui-v1.json` 的稳定本机LAA身份，六字节文件上传后原OpenSSL摘要读回、guest只读普通文件校验。原AppFw `35edd9c` 与原MPR `1f3cbc` 两调用均返回6；主独核输出地址正好为原 `sidb::g_macAddr` 符号。仅是虚拟实例数据库节点，NIC仍none、非Sony工厂MAC，见 `validation/sidb-instance-identity.json`。

三笔真实96B媒体查询(selector8/9/27，原SeqQueueCommon TID544)均alloc0/sync0/payload error0/count0；原服务把16项ID槽写为ffffffff，与发前零值不同，已证明实际空查询回复。见 `validation/media-queries.json`。这纠正了“可能只是失败保留零payload”的未验风险，但不把caller后续三零ID当可用媒体，也不提升虚拟SD或SIDB线程验收。

冷流程已越过SIDB后继gate，进入 `init_hdmi()`。当前fatal唯一绑定 `909a015a / hdmi_set_premium_photo`，`infra_wrapper_bb.cpp:1033`；真实保存sender SP7fbdae05e0、libc保存X19=909a015a、source81cf6147与12B正文匹配原seq9。栈直接只证send非零；-1024是原callback日志与已核native ABI反算，并非现场W0采样。seq8 `9058003f` 是独立ADF音频HDMI格式设置，不是分配或注册。

下一采用正常public内核服务的明确disconnected控制对象模型：真实manager/shared/parameter绑定、selector双写/readback与ADF格式/路由条件后才回包；不宣称原CP ctor已执行，不生成connected/ready/frame事件，不占用capid表作控制对象。原硬件格式、原HDMI输出与更广状态机仍未验证。

当前 `A7M5_DISPLAY_COMPLETED=0`；软件安装通过仍无已消费像素，原主页/MENU/返回均未验收。UPM原GET/通知/free尚未发生验收；native qid owner/generation pin未知，模块只允许当前请求窗口，不实现任意后台通知。物理ASIC、参数库、拍照录像均保持未验证。各轮原错误与独立输出保留，不回填。

## v38：HDMI控制事务通过与批量主页/MENU阶段

`ap-v38-20261107-110958` 显式启用 `disconnected-control-v1`。原ADF36B和HDMI12B事务均完成真实setter/readback、native回复投递和request free 0；premium从`0/0`变`1/1`。物理HDMI、connected事件和原CP构造器仍未执行，见 `validation/hdmi-control-native.json`。

首异常转为原InputEvent回调注册链：`libObj+d0d38`读取`-1`。静态链收窄到 `PhyKeyConfigAlloc(2)`／Backup `007a0001` type2配置和ctor提前正常返回后仍发布singleton的候选；旧栈证明next-ID不是正常构造的1，但本轮配置返回尚未采到，不把候选提升为运行根因。`9061003c` unit063a是交错打印的另一资源请求，已定位为声音缓冲，不能直接归因首异常。

用户明确要求改为**批量实现→统一host/构建回归→一次原AP综合验收→集中修完该轮问题→再验收**，不再每修一个服务就启动一轮原AP。本批量范围仅为原拍摄主页及MENU打开/返回：并行完成六键真实配置/输入producer与状态、unit063a声音资源、显示链预检和统一验收器；未知项只能在综合验收暴露，不能预称全部完成。

批量期间没有新VM。已有完整40B/DMM caller与7a0001只读观测代码只做集中host/交叉检查，不单独跑v39；当前原运行权威仍是v38，主页、原LCD像素和MENU均false。

