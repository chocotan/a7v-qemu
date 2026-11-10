# 原 UI 成像参数：有限单向受理

`virtual-ui-imaging-config-v1` 默认关闭，仅在隔离 QEMU 的原主页／MENU实验中启用。它为九个有界原命令切片提供自持参数状态、独立读回和原请求所有权处理；不是完整成像引擎或物理 ASIC 模拟。

原 v51 在 `infra_wrapper_imaging_argo_rs_branch.cpp:3288` 的 `40b8` 发送失败。实际12B请求为 `0500b8400000000000000000`，destination=`90030001`、source=`80020002`。这与同轮显示服务 `200d:0154` 是两个独立请求。

## 后继4063聚合参数待处理队列

原v31 `113809` 的2700B/type5 `4063` 是单向发送；原AP `3ab3914..3ab3930` 明确reply指针/长度均0。原CP `b435c40..b4365aa` 将同一块2692B payload拆成200笔typed子命令，`b43d72a`再按原表派发。当前没有完整恢复这200个参数handler，也不把单向send返回0称作原CP参数已应用。

显式功能profile有且只有一个完整聚合待处理槽。它保存原2700B wire（含opaque cookie），另存独立volatile读回，前后核原header/source/尺寸/actor/lease/instance generation，实际释放原request后才记queued1/submitted1/readback5400。slot在同一静态cp_state中，未在kernel栈分配大数组；`-Wframe-larger-than=2048`不变。无需且不发送业务reply。`typed_parameters_applied=0`、物理CP/ready/成片保持未验证；不累加现有单handler的accepted/effects/dirty，也不伪造其副作用。

队列满就拒绝第二笔，不覆盖尚未处理的完整数据。释放前拒绝清自持准备副本；free失败或free后中断保留完整内容并置uncertain，原资源所有权如实记账。跨owner/代次、重复、尺寸错误、输入和自持内容晚期变化均拒绝。先前17组host故障/容量用例和O2/ASan/C90构建已过；新增缺少已绑定CAP owner、聚合owner不符和聚合代次不符三项拒绝，现共20组，随本轮集中gate复验。原AP实际排队与后继页面仍待原验。

原2700B包已从保存kernel RAM读回，SHA `6afcce0e35251b8f4d39019198617b4445de3d4c412e678bd93c103ebbc197cd`。局部原指令proof验证单向发送实参和200个原typed派发位置，全部typed consumer为明确cut，没有冒称它们执行；见 `runtime/research/native-media-routing-20261110/original-bulk4063-check.json`。下一消费者是恢复必要typed handler或明确虚拟应用模型；当前队列不能作为完整成像API完成证据。

## 同一sequence的后继控制

原4173、402d、4014、40c8、4057、409d、4000分别发送12/28/24/332/12/12/24B，并等待12B result；原AP都以f000为成功，其它值保留失败。本功能后端对这些确切接口返回f001不可用，不执行或冒称完成原异步工作。source/actor/lease/代次/command/尺寸均核，完整输入（最长332B）保存并在投递前重新比较；回复携带原command/cookie并经真实OSAL readback/send/free。302c原有零payload守卫保持，4073和4173均只准原bool0/1及零padding；其它payload仅在失败结果路径保持opaque，不据其值编造配置/ready。16个失败接口的324组故障覆盖完整payload晚期改写、重入、重复receiver、队列、来源、owner、alloc/send/free及代次，原有20组聚合队列检查保留。

416f是原单向12B局部policy：原b437b1e把byte8==1规范为第一byte；第一输入为1时写第二byte，否则只在第二输入为1时写1，其余保留。功能profile只准两输入0/1，tail0；未被写过的第二byte保持unknown，不能把BSS当原CP初值。独立volatile读回、dirty_pending及原request free沿已有参数事务处理，不发reply、不清dirty、不宣称downstream应用。12组原Thumb执行（logger-off无external cut）与12组合host前像/9种故障用例核同；原send/wait/失败解码证据共37例见 `runtime/research/native-media-routing-20261110/original-sequence-controls-check.json`。这些范围不等于完整CP或成片。

## 序列请求的不可用结果

原3000/3001/3006/3007/3012/302c/3030通过同一原3ac3740运输层发送24B/type0，并等待12B result；3003原3ac364c同样发24B，但明确等**16B**，不可套12B回复。其result在+8，原函数只在f000返回业务0；f001保留失败1。原3003成功builder的额外四byte来自原硬件对象；本功能profile的失败回复将它们明确置为“不可用0/非Sony数据”，不声明任何硬件属性，原失败返回不消费这些flags。原AP用zero和poison两组额外flags实际执行，失败结果均保持1。

只为上述八个精确command恢复失败协议：type0/byte1=0、exact24B、原source/actor/lease/代次、完整opaque payload快照/readback、真实OSAL reply分配/读回/投递和原request free；不执行RTOS sequence，不产生准备/开始/停止成功。3003输出16B，其余12B，全部f001。已存在的302c零参数守卫保留，未知command不因属于30xx范围就准入。

原source transport和原结果解码共25例，3003失败flags无效性单列，见 `original-sequence30-check.json`；本局部proof没有运行原RTOS/物理操作。已有结果型控制故障用例扩到18组输入×18fault，324项组合，包括3003完整16B和所有opaque payload/cookie/源/代次/重入/队列/free边界。原AP消费和完整主页/MENU仍须另验，失败回复本身不等于这些功能通过。

## M5 自己的源合同

原 CP 全SHA固定为 `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99`。M5参数根为 `c1f81b8`，字段地址和handler均由本轮M5原窗核对；不能套邻机型的偏移。

| cmd | 原handler | 完整u32目标偏移 | 本有限输入 | common dirty |
| --- | --- | --- | --- | --- |
| `40b8` | `b43a732` | `+198` | 当前已实际请求的byte8=0；word4和尾3B均0 | 写1 |
| `402a` | `b437c78` | `+188` | 原AP分支产生byte8=0/1；word4为opaque原cookie，尾3B0 | 原metadata row+8=1，跳过dirty setter，保留现值 |
| `40af` | `b43a69c` | `+18c` | 原AP enum0→byte1、enum1/2→byte0；word4和尾3B0 | 写1 |
| `401c` | `b4374c4` | `+334/+338/+33c/+340/+344/+348`，另有`+32c`累加器 | exact24B，当前原16B payload全0；word4 opaque cookie | 写1；post-handler event待处理 |
| `404e` | `b43787c` | FC CancelTracking的12B工作投递；无参数快照 | exact8B/no payload/opaque cookie，显式虚拟mode0与真实无帧库存 | metadata+8=1，保留已有dirty；两个后继均pending |

三项均要求type5/byte1=0、exact12B、精确qid/source和同原im actor。字段按byte8零扩展写完整u32，不把它当word4的cookie或opcode。构造器只创建未知参数槽；不从BSS推断Sony初值。

原checker只作条件日志，return被dispatcher忽略；不能拿checker结果制造业务成功或跳过写入。返回1的handler由原dispatcher按metadata调用 `b5ed9e4`，其直接效果是把 `c789065` dirty byte置1。它**不等于同步完成下游 APPLY**。后继原reader、条件consumer及clear入口已定位，活跃参数根／完整历史／物理执行尚未闭合。本模型没有dirty清除、history提交或downstreamApplied=true路径。

## 实际受理边界

启用profile先绑定本cp_state实例及其真实lease/instance generation，公共owner继续只有一份。参数state不得被复制到另一owner后当有效资源使用。原sender actor验证及当前进程、metadata、原8B／12B标量、24B的401c、32B的4028前像再次核对后才执行对应有限副作用；同状态全u32及dirty字段独立读回。

成功路径只调用原 `osal_free_msg` 释放已交接的request一次，不分配或发送业务reply。原AP该路径 `x4=x5=0`，不等待reply；它在真实send成功后写自己的output0。此处transport0表示已由模型实际接收并保存本handler的参数／dirty效果，不表示硬件完成。

模型暴露 `common_dirty`、`functional_apply_pending`、每参数known/u32/revision、accepted/handler_effects/readbacks。`downstream_applied=0`保持。402a不能趁此清dirty或伪装完成前一个40b8；后续40af仍留下pending。所有未知命令、范围、源、代次或失败资源拒绝并保留原证据。

发布前失败撤回自持参数前像；原free失败或free后中断留下真实owner不确定／已释放标志并隔离，不重试free、不冒称caller仍拥有。cap table、HDMI、DMM、MP和显示事务不得被此参数写入改变；测试分别核对。

## 接线与检查

模块v8使用 `imaging_profile=virtual-ui-imaging-config-v1`，组合root内容门同名参数必须匹配；启用需要既有display功能profile。CLI/root默认disabled，原其它caller仍可用默认尾参。原五/多资产完整SHA、模块哈希和ordinary exports/固定内核ABI守卫保留。

AP前诊断必须显示启用、非零绑定generation、accepted/effects/readbacks/dirty均0且三参数known0；数据初态不借用原机setting。运行后按实际请求记录验证完整raw、u32写读、dirty保持和原free；没有原消费不提升。

证据在 `runtime/research/appfw-v51-first-fault/`（46原窗、三资产SHA、原EM910字与三metadata row核对）。原 CP leaf／dispatcher及dirty setter的源语义已经固定，原CP receiver或下游APPLY loop没有被本机执行；成功模型的原request free是自己的真实OSAL受理行为，不回填为原RTOS free已执行。

## 401c：原零delta参数切片（CP v12候选）

v57实际越过403d后，原producer `3abec00..3abecb0` 发出24B `05001c400300008000000000000000000000000000000000`。主从原EM的producer栈和kernel保存packet独立读取完整24B并逐字节核同；原API的回复输出指针和长度均为0。旧imaging ledger仅截12B，不能由它补猜尾部；新核心针对该24B长度保留完整原包。

M5 handler把byte9/10/11零扩展写三个完整u32，将word12/16/20再写三个完整u32；byte10和11均0时，还对旧`+32c`加有符号byte8。**本次实际byte8=0，因此累加是恒等变换，无需假造旧累加器值。** 有限实现仅准入本次全零16B，六个被明确写入的word实际写0、各自known/revision与完整volatile读回；旧accumulator的raw/known/revision整体保留，原`+330`空隙不赋值。不同payload拒绝，扩展前必须恢复其旧值及非零分支合同。

六个新word在绑定时保持unknown；BSS零不叫已知原值。测试先填非零高位，再用原零输入检查六个完整word都被清零，且未知accumulator的poison位和known0不变。`block401c.raw[16]`记录实际已消费的请求数据，不能当原参数初值。

handler返回1后的原common dirty仍置1，`post_handler_event_pending=1`只记录后继工作待处理；没有调用或冒称执行原RTOS event48／mask10000000，也不清dirty、不同步宣称下游APPLY。请求仍使用既有同owner／generation／actor／metadata／不变前像／rollback／原free事务；不分配、不回业务reply，不触碰403d锁状态、CAP、MP或其它服务。

源合同及原机器窗在 `runtime/research/imaging-401c/`；v57失败和正常QMP退出保留在 `validation/batch-v57-original-ap.json`。该四命令候选已完成统一构建，v58实际消费见下；不能因参数受理通过就提升原LCD或菜单。

v58 `ap-batch-v58-20261108-030840` 用CPv12／SHA3314a3ac…7643c4e。主按当代ko的真实loader布局、DWARF和保存RAM页表核六字段各known1/u320/rev1、blockknown1/rev1/raw16zero；accumulator仍known0/rawbits0/rev0，rawbits0不代表Sony原初值。imaging总accepted4/effects4/readbacks8、dirtyrev3/dirty1、eventpending1；accepted的实际代码路径要求成功free，但该条console日志丢失，未把独立per-request free边标通过。原AP进入新404e8B，请求 `05004e4004000080` 从kernel packet和EM栈逐字节核同，原handler和完成语义正在核，不造reply。

统一16命令、28newc、411pytest／30subtests、CP O2／ASanUBSan各16,883,715和MP各40,563通过；原8/10/11资产门、ordinary exports与实际kernel2KiB frame门保持。原四GiB SHAef2b966d…8270f6b、owner2146838 QMP0／无signals／实际退出均主核；模块／源码／receipt保全prechange-v58，机器账为 `validation/batch-v58-original-ap.json`。原RTOS event、下游APPLY、LCD/MENU仍未通过。

## 404e：有界CancelTracking工作投递（CP v13候选）

v58完整原8B为 `05004e4004000080`，source80020002、dest90030001，无payload、无业务reply。主对34原窗、mode侧13窗、5字符串、37条精确指令、3独立objdump核同。原名为SET_TRACKING_OFF／FC::Api::CancelTracking；metadata+8=1跳过common dirty setter，不是history快照。原mode0分支构造descriptor byte0=0/word4=1，随后实际分配并提交12B工作（u16+0=0901、u8+4=0、u32+8=1）到CP内部90060197。该原代码没有同步参数bank copy，内部callback/FC处理是否完成没有被本轮执行证明。

原mode取自owner+7c所指对象+28a。绑定有复制／偏移两种近源，live writer/初始化/restore顺序未知；原非0分支对+928旧byte做mod256增量，旧值也未知。**不据BSS或相邻机型推mode0。** 当前profile明确创建一个独立本机UI mode资源0，origin55494643、same owner/instance/lease/resource、自身实际volatile写入和读回；其known只属于新功能资源，原mode历史未验证。

404e准入前及free前真实读取CAP头和全16KiB records两遍，核ENABLED/published、无producer/borrower、实际MP no-frame来源的完整identity/resource/revision/known/payload、无frame/held buffer/在途control和稀疏注册表。读取后的source/control/绑定再次重核；空CAP环单独不充分。原actor/exec/mm/代次、8B metadata和逐字节不可变前像、重入/quarantine边界保持。

工作槽属于同一自持authority，逐字节volatile写12B并独立读回，自己的padding清零；不宣称原工作buffer的未初始化padding为0。它不是AP的high9 OSAL队列，不调用AP `osal_send(90060197)`去冒CP内部投递。submitted/queued与dequeued/processed/completed分开；当前只完成有界工作投递，后三项保持0，通用post-handler event也pending1。dirty及其revision、旧参数、401c、403d、MP、HDMI/CEC和CAP数据保持。原request仍只用原API free一次，不生成reply或ready。

**当前限制是单个pending工作槽，无消费者。** 第二笔404e明确拒绝并保留首工作；该容量是本功能模型限制，不是从原8x96B分配池推导的队列容量。需要第二笔时必须先恢复实际工作消费合同；不通过清pending、假取消完成或覆盖旧工作绕过。源码/host及原AP投递验收分别记账，FC取消、原内部OSAL/RTOS、physical mode/ASIC和原LCD/MENU仍未通过。

v59 `ap-batch-v59-20261108-034351` 已实际执行404e私有工作投递：queued1/submitted1、work12=010900000000000001000000、setter/readback/free全0，原AP进入新4043；dequeued/processed/completed仍0。主以v13模块/DWARF/loader/PTE核保全RAM状态。新4043完整8B `0500434005000080` 与EM栈相同，实际源合同另记；不把404e投递当FC取消完成。统一16命令、28newc、411pytest／30subtests，CP O2/San各18,521,725、MP各40,563过。原4GiB SHAedfd6749…f7ae、owner2195387 QMP0／无signals／退出主核。原LCD完成0，无主页/MENU截图。

## v14：按保存队列集中闭合后续参数

后续对象来自 `runtime/research/ui-pending-sequences/v58-pending.json` 的完整25节点原队列。该census由原执行器caller保存寄存器、用户PTE、对象vtable和next/prev/count不变量核实；**候选wire不是原VM已发证明**。新路径仍须由原AP实际请求验收。

- `4043`（v59实际请求）：`SET_P_SHIFT_RESET`，8B/no payload/opaque cookie；原leaf仅写P+2fd字节1，metadata+8=0，置dirty。当前自持逻辑字节actual write1/readback/revision，原prestate未知、下游APPLY待处理。主源核8新窗＋6复用边界／70指令／独立objdump，见 `runtime/research/imaging-4043/`。
- `409c`（job3候选）：`SET_DIRECT_ZOOM`，8B/no payload，原P+d1e字节模256递增、metadata+8=0 dirty。独立本地计数明确origin55445a4d，本地初态0实读，原prestate未知；known1/初始写读属于新资源，不冒称原机。0xff→0回绕、非法prestate、原输入及free均测。原报告10窗／140pins／8独立objdump，见 `imaging-409c/`。
- `403d on0`（保存队列多次候选）：原M5 shared requested做BIC8000并直接回复原cookie f000，早于后续清理和仲裁。主核36原窗及七对象候选raw；本模型实际BIC/volatile读回/effective，保留其它位和suppression。on0对已清位仍执行原受理前缀，不额外加原代码没有的持锁条件；hold/other/15slot保持unknown，资源完成false。其它mask/source/on>1仍拒绝。见 `release-lock-variants/`。
- `4070`（job1候选）：12B/zero word+8/opaque cookie，原leaf复制28B callback descriptor并提交原队列。descriptor字段 `{b43d8ef,0,b715a05,0,0,0,0}`是源证据数据，新模型将它们作为**不可调用的opaque bytes**复制到自持28B工作槽并volatile读回；绝不把这些原地址当host函数指针。queued/submitted与dequeued/processed/completed分账，回调和通用event pending。原callback在真实状态0时才有独立type4/1010通知；当前不生成通知、不伪造状态、不调用原callback。新单槽满时busy并保留旧工作；容量是本功能模型限制。见 `ui-pending-early/`。
- `4028`（job2候选）：32B，cookie80000007，当前实际branch数据全零。原run只读对象+14/+18/+1c；+20/+24不进入包。原CP先刷新状态资源，derived mode1时保留业务字段，零delta/ring尾不创建ring。新显式本地模式资源origin55504d4d，初态1并实际写读，刷新实写同值并revision递增；不改三scalar/401c/404e/409c，dirty保留pending。原CP live mode、save/restore、ring owner/consumer仍unknown；不填固定derived mode1冒称原状态。原报告43窗／13pins及两完整包，见 `ui-pending-early/`。

所有新操作复用同一owner/generation/当前actor、实际metadata、逐字节输入不可变、原请求free一次及发布前回滚。记录器对成像包按opcode和exact长度限制8/12/24/32B，坏长度或未知opcode最多8B；普通/MP/原子/reentry路径同一helper。无业务reply或手发AP事件。

局部集中O2通过20,936,910断言；测试自身初轮字段/指针类型、owner首绑、故意UNBOUND／预先pending、revision溢出及旧on0拒绝期望已逐项修正，原始失败日志保存在 `runtime/research/ui-v14-impl/` 与 `imaging-4043-impl/`。统一构建、ASan/UBSan和v60原AP已完成本批接口验收：主保存RAM核4043/409c/4070/4028及403d on0，imagingaccepted9/effects9/readbacks18/dirtyrev7，releaseaccepted2 requested/effective0。4070 queued1／dequeued/processed/completed0，原1010未发；FC完成仍false。新首错为 `90040193:4037` 16B `050037400a00008012000000ffffffff`，正在核其不同命令合同，不套403d。v60完整RAM/QMP0/无signals/owner退出及模块保全见 `validation/batch-v60-original-ap.json`；原LCD0/MENU仍false。有限GLM审查0开放mustfix，主核10源SHA一致，原pins与native证据由主另核；诊断dirty计数非原子日志限制保留。

完整源证据及主核收据在 `runtime/research/imaging-404e/`，mode侧原窗在 `imaging-404e-mode/`。两个调查代理到轮数上限，主核现存工件并接管；没有把无最终回复当作丢失交付，也没有当作完整独立审查通过。

首轮统一sanitizer在165原stderr发现新增404e坏长度9会让原账本先读9B，越过实际8B body。主已根修共享prefix helper：成像记录先按opcode与exact长度核已知形状，404e／未知／坏长度最多8B，只有三scalar的合法12B和401c的合法24B扩大；普通、MP、原子与重入记录都用同一个helper。补实际8B被伪标12／24B及坏9B负例；失败原件保留，不放宽sanitizer。该修复不把不合法输入提升为可消费，也不从记录外补猜payload。

本批源码、host/cross、原AP消费和最终LCD/MENU分别记账。拍摄、录像、真实SD、物理ASIC、完整启动和中央history均不在此profile完成声明内。
