# 原 UI 的有限 CEC POWER 控制

`virtual-ui-cec-power-v1` 只在本机隔离 QEMU 中实现一个独立、可读回的虚拟 CEC 控制对象。默认关闭；启用必须显式给出 `cec_initial_power=0`，这是新虚拟实例的配置，不是 Sony factory 初态。物理 CEC 线路、逻辑地址、外接 HDMI 设备及 CEC 消息收发不在此切片内。

原 v54 的显示服务已经完成12笔请求，通知门为1，完整768B布局缓存与原请求转换结果摘要相同；后续异常属于独立 `909c015b` 服务。原CP初始化构造 `/dev/cec` 控制对象，命名 trace 为 `Start CEC Infra`。库入口为 `libInfraCec.so` 的 CEC_init/sus/res；IMDB 的模块ID与协议目的queue不同，不能仅查015b就把服务误认成CameraProfile。

## 原协议

| 字段 | SET_POWER 请求 | 回复 |
| --- | --- | --- |
| destination / source | `909c015b` / 原 AP 临时source（v54为81cf614b） | 回复原请求source，消息source为909c015b |
| 长度 | 12B | 16B |
| header | `000001010c000100` | `0000018110000100` |
| body+8 | u8 power，后3B为0 | u32 result，成功0 |
| body+c | 无 | u8 实际power，后3B为0 |

原AP把其输入 `u32==0` 转成请求power1，非零转成0；该变换不是identity bool。AP先检查回复result，再比较请求power与回复power。原native回调直接复制event中的期望power，不能把该echo当作applied状态的独立证据。

原CP当前state中的 SetPower 调用真实控制接口、保存desired值并产生8101完成；GET_POWER通过不同虚槽按OFF/ON返回0/1。原初始化状态不保证可响应完成。完整原ctor/driver状态历史没有在此模拟器中执行，本模型不推断它们已初始化。

## 虚拟资源与读回

同一个 `cp_state` 内持有明确的controller对象及其owner/generation、controller.power、desired_power、applied_power、OFF/ON logical state。创建时实际写虚拟控制器off并独立读回，然后建立已知OFF状态。未初始化、挂起、未知、损坏、代次不符、状态对象被复制或actor变更均拒绝。

SET先验证原12B请求、临时source、原metadata和同代actor；真正写controller.power后通过独立volatile读取核对，再提交desired/applied和OFF/ON状态。内部GET_POWER从控制对象和状态共同读取，只有两者一致才返回实际值。最终16B回复的power取该GET结果，不能直接从原请求byte复制后宣称控制器已消费。

本批不准入尚未完整核过packet framing的公开0201/8201命令，仅使用内部有状态GET。挂起/恢复/退出没有假成功命令；本实例常驻，悬挂或status非0拒绝继续。

## 所有权与错误

原API用 `osal_snd_msg` 后独立等待16B回复。模型沿现有唯一public owner路由，真实分配回复、设置source、发送到原临时队列，再释放原request；AP保留自己的receive/copy/free路径。队列仍要求全零形状，不放行未知callback以凑成功。

发布前错误恢复自持控制/状态前像，并释放可确认拥有的未发reply；原request保留caller所有权。若分配器返回别名或含错误的非NULL指针，保留不确定归属并隔离，不擅自free。发布后request free失败或晚中断不能撤回已发送的状态/结果，须保留真实owner标志和隔离状态。

这是一份事务化虚拟控制模型，不宣称逐条还原原CP先copy/free输入再推进driver/state的调度时序。controller/applied只表示本虚拟控制器状态，不表示物理外接设备电源或HDMI已连接。

## 集成与验收

CP模块v9静态加入CEC核心；两个原public入口及ordinary exports策略保持。root内容门、CLI和实际insmod必须选择同一profile及显式初态0，默认disabled/-1；新源加入host编译、完整source冻结和模块身份门。

AP前读取实际诊断，核CEC initialized/known/OFF、controller/desired/applied均0、初始写与读回均1，运行计数为0。运行后分别核原SET_POWER请求、实际控制写/GET读回、16B回复投递、原request free以及AP返回状态；只有原LCD像素和正常MENU/方向/返回齐备才报告主页完成。

原证据和40范围验证在 `runtime/research/appfw-v54-first-fault/`。源码、host/cross、原AP实际消费与物理CEC分别记账，未执行项不提升。此前显示数据消费不代表CEC正常控制已通过。
