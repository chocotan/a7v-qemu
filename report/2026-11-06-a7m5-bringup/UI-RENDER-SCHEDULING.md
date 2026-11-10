# 原 UI 绘制调度与 MENU 消费边界

> 2026-11-10 新原基线 `030733`：403e已完成六项复位/16B阶段reply且原同线程继续4147→403d0；全程无原assert，仍LCD首帧超时。原 `1955a84` 的真实callee-save X24=4172，固定原 `1955bac` 每次调用 `1954e50`后才递增X24。因此原重绘体确实已执行4,172次，不能把采样时flags3/2或GPE0解释成未进入绘制循环。详细新源窗、PLT解析、单调FP与原对象读回在 `runtime/research/native-media-routing-20261110/` 和该run的 `original-*.json/bin`。

## 新原运行的空绘制边界

唯一页表root20b31e000按原app64B代码指纹/父PTE/全路径walk核定。原GraphicsEngine/WidgetSystem经固定libObj的两个sys_getInstance getter实际GOT→data→对象解析：graphics5555d173d0、widgets5555d18670；原Widget时钟120177669/period33333/next120192430均只读。原GraphicsEngine当前dirty-bank index0且valid byte为0；原 `183e90→11d544→13b7f0→13b730`在此条件不进真正framebuffer绘制，GPE成功worker/barrier全0、VDT callback0仍成立。

原WidgetSystem root list按 `18ac64/187760`解出8个Layer，原visibility链 `1872b4→17be7c→176eb8→13d300`读Screen+38 bit1，不能凭类名或指针存在说可见。按原Tree+20 first/+8 next/+18 parent、enabled bit1遍历，逐节点核parent且有cycle/3000节点/64深度边界，7个可见Layer下共61节点，34个叶对象为 `view_string` 和 `view_tp_button_02/03`，原mode+41=3。原Widget::setMode18862c明确3对应setVisible(false)，不能把3叫任意风格值。其它27个mode<3节点的bit3均已置位；原18a164/onDrawNotice只在已处理时置该位，**bit3不是应当手工清除的故障flag**。按原notifyDraw visitor本采样无符合条件的native draw-notice目标。

这只闭合了当前空帧的原数据路径，尚未证明谁/为何把叶对象保持隐藏，也不能由末态证明本轮从未出现其它mode。下一优先用真实输入诊断当前scr0076提示/原MENU，再追实际setMode生产者，不写原GUI字段、补回调或强设dirty。

输入诊断首`032334`在发键前遇到另一原041f send-no-wait断言1076，keys0、owner2864866正常QMP0/无VM信号/已退出，原失败RAM保留；旧native display mutex_trylock会将正常线程竞争当BUSY而不记录dispatch，此源缺陷已改同一mutex等待，重入/atomic拒绝和CP→display独立锁顺序保留。该次具体pre-dispatch返回码未日志采样，不能把静态锁缺陷写成已独立观测的BUSY返回；修后同场景原验另记。

2026-11-10。当前进一步定位与最小实现见 [NATIVE-MEDIA-INPUT-ROUTING.md](NATIVE-MEDIA-INPUT-ROUTING.md)：原控制器已有35b请求但媒体流程准入两标志0；原MediaDetect事件0c000003/4缺type2行而被原输入lookup丢弃，现补原路由且无媒体状态service。原产品型号索引5不能当模式拨盘。以下保留本轮早期被动调度观察。原LCD、拍摄主页和MENU仍未验收。`004555` 的两组MENU已经到原App32接收端；本轮只读保全RAM进一步证明原UI也保存了映射后的键，并执行过正常按下转换。下一边界为原ds_event过滤/派发与实际绘制，不重复原发送器或仅凭接收计数认定菜单已开。

固定原 `appFw.so` SHA256：`23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`。动态资料在 `runtime/runs/ap-batch-v79-20261110-004555/`；原指令、函数边界、窗口摘要和反编译拒绝在 `runtime/research/ee-cap-notify/mp-update/`。原RAM、原资产均只读。

## 原 App 对象和空闲状态

按真实单调FP链及 `1955a84` callee-save恢复原主循环X21，读回 `App` 对象 `0x7fc54c5d38`。X19=0；原调度两字段 `6ccf438/43c={3,2}`，即本次采样点处于原循环的空闲分支。不是由UI提示或线程名称推断。

原 `App+718` 的RTTI为 `presenter_controller_manager`；其指针字段的原对象包含 `rep_boot_presenter` 与 `rep_boot_controller`。原vptr相对本轮真实load bias解析为 `6b64418` / `6b6a540`，并保存与邻接类型分开的表项。`manager+1e8=4fd`、`+1f0=31f`仅记录原值，未擅自把它们定义成current/previous层或启动完成状态。

**解释修正：** 类名含 `boot` 不足以证明还在等待开机或一定尚未切换拍摄页。原 `236b7d0` 访问 `view_mp_af_window`，`20c139c` 原诊断名为 `rep_boot_presenter::hide_cp_widget_by_upper_layer_screen_layout()`；这组对象实际参与AF/CP图层和布局。`2367444` / `1ca9ea8` 使用的28项×32B原表含640×480坐标与widget种类，属于布局数据，不能当作键回调表。初步把该辅助路径当作按键路由的假设已撤回，原输出和拒绝均保留。

原 `1954e50..1954f50` 的完整256B指令明确调用原 `WidgetSystem::processEvent/processCommands/updateFrame/notifyDraw` 与 `GraphicsEngine::drawFramebuffer`；不是相机自己的手绘GUI。当前保全状态仍是GPE提交/成功workers/barrier全0、display prepared/completed0、原VDT callback/owner0。对象已创建不等于实际提交过绘制。

## 原 MENU 转换的动态证据

静态32B输入、UIBIZ映射与ds_event合同复用 `runtime/research/input/status-final/REPORT.md`，不改原转换器。原 `19501d8` 把归一化输入的status/ex/from保存到KeyStatus自持容器；本轮原容器只有一项，节点原字节为 `next=0, key=13, status=0, ex=0, from=1`（完整40B及原容器头另存JSON）。这是已处理最后释放的原UI缓存，超出了 `M5_KEY_RECV` 仅证明32B接收的边界。

原 converter 位于 `App+718+58`。原 `194de64` 写的 `+100` 正常首次ON latch=1；原 `194c0e0` 所用 `+10c..10f` 组合键latch在采样点全0。没有清除、设置或改写这些字段。原表的MENU初次ON/OFF分别为 `0201000f/02010010`；当前证据不把最终缓存值说成同时刻所有历史条件的完整快照，也不凭静态表宣称该两ID已实际走完后继。

## 被动原派发诊断

`runtime/research/ee-cap-notify/menu-consumer-probe.py` 复用既有独立Guest、内容guard、虚拟六键、故障保全和QMP正常退出。只增加该轮专属 `/run/user/.../gdb.sock`，只接受硬件断点，不降级软件断点，不写guest数据。先观测 `214f1ac` 的原MENU入口，再记录原converter三个输出、`1956274` 返回后的ID、原派发器返回值及key consumer终值。只发一组正常按下/释放；断点移除及debugger detach必须实际成功后才能结束。

该诊断不是显示验收、输入延迟benchmark或直接factory调用。host仅先检查RSP封包/寄存器、checksum拒绝及读内存长度边界；原AP结果另记，不能由host自测提升。新VM预算按实际可用381.124GiB核80GiB（64GiB预留+8GiB故障RAM+8GiB临时/日志），不沿用此前空闲空间估算。

## 仍未通过

`A7M5_DISPLAY_COMPLETED=0`；拍摄主页/MENU/真实LCD内容保持false。原MP更新、20a3、TEE transport和真实键接收/转换分别保留已验证范围；没有为获得帧清原flag、伪造完成事件、改原assert，或把CP功能模型描述为物理ASIC验证。
