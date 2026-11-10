# 原正常键列表在启动后变空

> 最新根因修正：`034902` 被动原观测命中 `195166c`（LR回35d91f4，原run_i路径），30秒窗口内没有命中2951094/1955d6c；原16B指令读回一致，断点全撤/实际detach，无输入，owner2994866正常QMP0/无信号/已退出。不能把先前旧/新count差异或静态移除路径当作本轮已执行清空。原注册函数的**重复键独占检查**才是当前闭合的错误：新增媒体行flag0、真实MediaDetect已独立注册、原UI1085表也含这两键，导致整批正常键表在分配前被拒，normal callback handle却已由原调用方保存且忽略SetEventKeyList的false，后继恢复入口因handle非零不再重建列表。

## 两个原媒体键必须共享

原SetEventKeyList `libObj+d2098` 在持原7a008d semaphore时先扫其它callback：已有项config_pos>=0、键码相同、对应type2行flag+20的bit6未置即报`set same_key`并返回false。原关键机器码 `d2160=422040b9`（LDR flag+20）、`d2164=e2023037`（TBNZ bit6跳过拒绝）均在正式input builder全SHA后再次pin。旧六行时media config_pos=-1，这一重复检查跳过；加入可路由媒体行后变成index6/7，flag0因此暴露跨监听器冲突。原1085表3c97370的index653/654（3c9920c/3c99218）正是 `{0c000003,0c000003,7ffffffe}`、`{0c000004,0c000004,7ffffffe}`，不是另造注册项。

修复只给两个媒体行flag设`0x40`，使用原多订阅语义。416B实际C blob只在offset336/384两个字节0→40，原六普通键行逐字不变，媒体osalId仍0/状态仍UNKNOWN，writer仍只有六键，原API/订阅者/GUI字段/原代码均不改。新blob SHA `973dc42fb8dc642bce7743a4c4908434deef24dc645517af42532191ffab23ba`，旧487e…原件与原失败保留。

有界原AArch64执行**8例**：00独占拒；仅任一媒体共享仍拒；两媒体40都共享则进入原callback查找前边界；80/80仍拒；旧media config_pos=-1跳过；普通MENU既有独占订阅继续拒；实际编译新blob同样通过。每例执行固定原指令且原config/incoming字节不变，sem/logger三个外部cut明确，正例停在原d21d8分配/lookup之前，**不是完整API/native allocator/receiver/free/物理配置通过**。初次global Python无Unicorn拒绝保留，改用已有研究venv运行，不引入产品运行依赖。机器结果 `original-media-sharing-CPU-validation.json`，脚本 `verify-media-sharing.py`。

input O2/ASanUBSan/host真实队列/模块交叉构建、bootstrap、三项preflight及两worker126pytest/2subtest已过。新generation1794254552101242573原 `040400` 已实证同一原App队列005503e0接收两媒体事件和ENTER/ENTER/MENU六边沿，首ENTER将scr0076_0001实际转换到dlg_med016。原第二ENTER ON prev0、MENU ON prevUNKNOWN均原样保留，无强置缓存；writer正常close/held0，owner3313170正常QMP0/无信号/已退出。**正常键订阅消费已恢复，原LCD帧/主页/MENU像素仍false**；无PNG/GPE拒绝，真实GPE/运输数仍0。最新原Widget树35节点、16个隐藏叶，原可见背景640×480和文字/图标尺寸正常，GraphicsEngine dirty-valid0，原重绘体1710次。下一检查原GraphicsEngine元素根/绘制遍历，不再把输入不消费当当前阻塞。原4GiB RAM和所有前失败保持，机器收据另立。


2026-11-10。原LCD/主页/MENU仍false。当前阻塞不能再归为虚拟writer没有入队、旧20a3 future、原media lookup缺行，或单凭GPE0判断原App从未绘制。

## 已实际核定的边界

最新 `033048` 使用generation1794252594976683078、display `2a4595e2e0447d181f9289891d98a2dea933ad642a95e97a0363fbd3d55e218e`、CP `33633dffb7fd061d146854f41d06cb2448b0f82762ba43ccb1976c070b1c56f0`。原VDF请求41/提交41/拒绝0，原403e/4147后继继续，无原assert；ENTER/ENTER/MENU共6个原16B边沿已真实分配/入队/readback0，writer最终DONE0/held0/failed0并正常close。**没有原App32键接收记录，也没有原LCD完成帧**；不得把writer rc0升级为原GUI消费。

该原owner2918942正常QMP quit/rc0/无VM信号且主核已消失，原4GiB失败RAM SHA `3526f6d0ed0a08e25e620bc06202345deee906de8e8c683fb23161350f0f8225` 保留。原页表唯一root2061f3000经原代码指纹/PTE/完整walk核定，所有后继只读本RAM。

- 原Input singleton555559a890/table555559ab40，type2仍8行：原六键配置逐字不变、媒体0c000003/4两行。原InputRecv return counter15，Main received counter8；原recv最后保存的16B为MENU释放 `ab010000000000000000000000000000`，lookup index3。global inhibit270/271和drop gate8c均0。原六键状态表保存MENU/ENTER最终status0，说明已经越过原16B接收/查表/Main处理。
- 原InputMain `d388c` 的源逻辑遍历同一listener链，每条listener再查80B key绑定；只有匹配的physical keyCode与条件才能构32B InfraInputEvent送原I-InputEvent。
- 当前5个原listener中，normal callback queue **007ae0d9的count=0/table=NULL**。44项007ae0da是基础键表，不含这六个键；另两个1项为媒体，2项007ae0d8也不是正常键表。不能要求最终App队列005503e0直接成为InfraInput listener，原中间层确实存在。

## 与真实旧成功对照

原 `004555` 已有原App32四边沿与原MENU converter证据。对其独立原RAM/root27e1b2000用同一源布局重新只读：同类normal queue007ae0d9的count为 **1085**，原绑定确实含3/15/30/1ab/1ac/1af，logical同值且inhibit0；其余44/2/媒体节点与最新逻辑类别相符。每轮的原root/对象/节点各自记录，不混用owner或内存地址；这证明当前缺口位于原订阅生命周期，而非用猜测新physical code替换已通过的六键。

机器对照：`runtime/research/native-media-routing-20261110/original-key-listener-before-after.json`；原native逐节点/80B绑定/44B状态和线程单调FP在033048的`original-input-*.json/bin`。此处未以“无log”作为唯一否定证据。

## 原生产者

固定appFw SHA23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472，libObj SHA80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768。

- 原 `19514bc` 建44/1085/2三组；`19515e8` 只建44/2两组；`195166c` 单独恢复1085组。
- 原 `2951094→19516c0` 调原RmCallback移除三组，`29510bc` 在原模型上下文4d54内调用它；原App主循环重初始化分支实际调用29510bc，随后19515e8只恢复基础组。仅凭这些静态函数还不能认定该轮触发原因或擅自命名为APO。
- 完整直接BL/B扫描找到195166c两个原直接调用：35d6344（FDE35d4e38，原sequence_boot::run_procam）与35d91f0（FDE35d6f80，原sequence_boot::run_i，紧接3a68f04后）。原eh_frame_hdr版本/编码/表界和已知1955a84/1955bac入口先自校验，再求这两真实FDE。相关helper未发现RELA函数指针引用；这不自动证明不存在其它间接调用。
- 新原Still线程单调FP已停在 **3a3801c**：原循环比较owner+2e0/+300队列头尾为空后等待。它已经越过3a25a68的EE start gate，不能沿用旧3a37e58前段EE等待结论。FTP仍另有等待，Common/Display队列当前为空等消息。

下一有界观测使用三处原hardware breakpoint，只在观察到本轮实际App映射后装入：195166c、2951094、1955d6c。每次命中核原16B machine bytes，保存真实寄存器/单调FP及原Apploop消息0x170B；不注册键、不发输入、不清flag、不改原代码/数据。解除全部断点、实际debugger detach后才允许原owner正常QMP quit。该诊断不是显示验收，也不把原AP阶段reply常量当物理CP ready。

## 本轮独立并发修正

前`032334`尚未发键即遇原041f send-no-wait1076断言；原041f在030733同产物已通过。native display普通线程使用mutex_trylock确实可在进入dispatch/日志前拒绝正常竞争；已改同一mutex等待，保留同task重入/atomic/IRQ、身份/内容/rollback检查。显示O2/ASanUBSan/C90、CP混合线程/重入/所有权检查、三preflight与两worker112pytest/2subtests通过；新033048原41提交0拒绝。旧运行具体pre-dispatch rc未采到，不写作独立动态BUSY命中证明，旧原断言不回填。

## 收尾

024012/025712两份已结束失败RAM同路径/inode/长度/SHA/mtime稀疏化核同，实际回收5.773239GiB，原内容保留。三份旧展开root因活引用前置拒绝未删，实际回收0；全部cpio keeper与当前launch、原固件、原失败日志/RAM保留。最新native输入/生命周期诊断资料有后继消费者，当前不删其原RAM。
