# HDMI TC 输出参数 2500:0109

这项增量仅推进隔离 QEMU 中原主页／MENU的初始化。原v55 CEC控制已实际完成，后继 `sequence_hdmi_tc_output::run()` 发出本参数；它不是HDMI连接检测或另一个ready标志。

实际原请求为 `002509010c00010000000000`：目的 `909a015a`，原临时source81cf614b，长度12B，family2500/command0109/tag1，payload byte0及后三字节0。AP `3a790c0..3a791a0` 把其输入 `in.tc==0` 变成wire1、非0变成wire0；**CP保存wire本值，不二次反转**。

原名锚为 `Infra_HDMI hdmi_set_tc_output[%d] in.tc[%d] param.tc[%d]`。M5 CP `handle_set_tc_output@b1d2474` 经manager和当前state虚槽64进入静态TC参数setter `b1d6646`；selector10 setter `ae749cc` 把零扩展u8写入wrapper参数根+7c完整u32，matching getter `ae74b70` 读取同字段。0→0也实际执行写入，不能当无操作成功。

原静态分支只接受wire0/1；setter返回非零后回复result0，非法byte返回e0000001，setter失败返回e0000003。成功响应是独立12B `002509810c00010000000000`，source为909a015a，返回原temporary source。原0209 getter的16Bpacket未在本增量准入，内部独立读回使用同资源getter，不能为凑测试扩公开命令。

## 明确的功能资源边界

当前 `disconnected-control-v1` 持有独立的manager/current/shared/wrapper/parameter对象图与同owner/generation身份，routes为显式empty外部inventory。新TC字位于该已拥有的parameter对象，初态 `tc_known=0`；零内存不当Sony初值。成功SET先实际写完整u32、标known，再独立getter核值和源对象身份后生成8109。诊断分别输出known、完整值、writes和readbacks。

原8份静态state表的+64都指上述setter，但WaitStart、Outputting和ResourceChanged使用其它handler，涉及额外dirty、state transition或controller工作。此有限模型实现静态参数操作，不因connector断开就宣称重建了所有原state类型或active output；物理时间码、HDMI线路和clock pipeline仍未验证。

参数值、known及既有premium/format一同进入before/after/readback/restore。发送前失败恢复原known/raw前像并保留caller request；回复发布后不能假回滚，原发送/接收/free的责任继续沿原transaction。未知owner、绑定、代次、source、长度、上层envelope或raw域保持拒绝，不回空ACK。

## 复核与原验收

主对原CP/AP完整SHA、7个函数范围、17处机器指令、8个静态虚表slot及两selector10跳转独立核同；原请求也与v55保存RAM账本一致。复现入口：`runtime/research/hdmi-0109/verify.py`。`COMPACT.md`保留原注册、getter和active分支差异；没有执行原Thumb或物理设备。

CP模块v10标记新parameter布局和源字段。host核心、失败注入、AArch64编译、内容门和原AP消费分开记账；只有实际执行的0109及原状态读回才能报告此参数完成。原LCD像素、MENU/方向/返回和拍摄仍独立验收。

v56 `ap-batch-v56-20261108-021805` 已执行0109并进入后继release-lock sequence。主对保全RAM按实际v10模块SHA、loader布局和DWARF读取同owner参数，证 `tc_known=1`、完整word0、writes1／independent readbacks1，HDMI总commit3／rollback0。精确模块／receipt保存在 `prechange-v56/`，状态工具与收据在 `runtime/research/hdmi-tc-impl/main_v56_state.py`／`main-v56-state.json`；总账 `validation/batch-v56-original-ap.json`。没有独立观察AP reply-copy/free边，不能把后继执行再提升成全部消息边都已逐条采样；物理active TC输出与LCD/MENU仍false。
