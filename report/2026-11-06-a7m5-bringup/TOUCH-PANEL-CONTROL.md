# 原触摸面板控制0143

2026-11-09，接续已过的cold20a3、TEE context/shared-memory、finder HDR及DMM062a负业务回复。目标仍是原主页/MENU和实际LCD帧，未以控制命令代替显示完成。

## 原失败与源合同

`ap-batch-v79-20261109-233117` 已实际提交finder HDR0172并发送回复、原AP消费DMM062a的8020/fc00负业务回复，后继seq92继续。新断言原链 `3a72318←3a7458c←3a52020←39f8404`。

原 `39f82b4` 的字符串为 `model::sequence_set_touch_panel::run()` / `sequence/sequence_set_touch_panel.cpp`。原 `3a7451c` 读input完整w0，`cmp w0,1; cset w0,eq`，把结果byte写入request+8，request+9清零。组包tag200d/cmd0143/length10/type8001，destination92840747；通过既有 `3a72188` 等待12B回复，reply+8为status。

原完整窗口、字节、hash与caller边界在 `runtime/research/ee-cap-notify/next-controls/next-display-original-pins.json`。固定原appFw SHA `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`。

## 实现

只在现有显式虚拟display控制模型增加slot23，旧slot索引保持，合计24个控制。word只允许0000/0001；沿用owner、来源、明确geometry及transaction守卫，把真实两字节提交到现有authority并读回，然后走原OSAL回复/原receiver消费。失败仍保留旧状态或原不可撤销的已提交记录。

这是触摸面板“设置”控制，不是触摸坐标/手势注入，也不是物理touch初始化通过；相关字段保持未实现。原AP代码、断言和错误条件没有修改。

## 验证

增加256个byte取值的正负检查，复用所有晚期control的真实队列、分配、发送、原owner、状态读回和失败回滚检查；CP跨服务调用夹具同步更新。旧晚期辅助函数改为按请求编码生成实际reply ID，按真实packet长度核字节，避免以后再把未知slot当作layout或async gate。

18条集中命令通过，普通与ASan/UBSan、cross-build和pytest **430 passed / 30 subtests passed**。原 `ap-batch-v79-20261109-233727` 已实际提交 `0d2043010a0001800100`、slot23/readback0、OSAL reply send0/requestfree0；原29笔display控制均committed、0rejected，未出现新原assert。Common恢复空闲队列，原0143同步调用不再等待；首帧仍90秒超时，owner正常QMP0/无VMsignals，原RAM/thread保全。原callback/free单独钩子未采，不能把send0扩大为独立replyfree收据。后继阻塞调查见 `MP-AP-UPDATES.md`，原LCD/主页/MENU保持false。
