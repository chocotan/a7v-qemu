# ADF set_path：配置回显被原 AP 当作错误状态

2026-11-09，隔离 QEMU。固定 M5 appFw SHA256 为 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`。

原 `sequence_boot` line1799 的失败来自 `adf_sys_set_path`，此前由共享 fatal 返回地址推断为 date_add 失败是错误的。`35d7208` 是多错误共享出口；原 line1799 的判断在 `35d933c` 读 SP+328，失败块 `35d94a0..950c` 再跳到公共 fatal 代码。原字符串 `5006181/500619a` 分别为 `Success adf_sys_set_path` / `Failuer adf_sys_set_path`。原日期 import 观测器已安装但未收到调用，这轮不能声称日期函数执行过。

原调用链为 `35d9338→3a533f4→3a779b4`。底层 `3a779e4..f4` 构造 tag `2004`/cmd `0202`/inner12B/type1，`3a77c20..50` 发送 `9058003f`、request inner12B、response inner12B；`3a77c54..5c` 从 response+8 读原状态，经 `3a70bfc` 转换写入 caller result。

失败原记录 `ap-batch-v79-20261109-201459` seq72 的请求为：

```text
4c61cf81a0a0a0a00100240018000000240000007f000000042002020c00010007000000
```

配置字段是 inner+8 的 `07 00 00 00`。旧通用 echo 只改 response bit，导致原 caller 把 7 当成状态，最终 line1799 报 error2。请求受理/发布返回0不足以证明业务正确。

当前实现将明确功能模型内的 path 配置存到既有同代 generic authority，使用独立 key `20040202`；写后实际读回一致才构造原12B status reply，status+8=0。接受的字段范围直接来自原请求构造：path byte 为4/5/7、第二byte0..2、第三byte0..3、尾byte0；其它值拒绝。未知 ADF 业务继续保留原局部行为，不宣称完整 ADF 模拟。

分配/发送失败还原原条目位置、数量和写计数；这同时修复旧 generic rollback 总写最后条目的问题。host 测试包含成功保存/读回、相邻条目保持、分配失败/发送失败回滚、两类畸形字段。guest state 增加 `adf_path_known/raw/readback_rc`，并固定标记 `adf_path_virtual=1 adf_path_pixels_consumed=0`。

`ap-batch-v79-20261109-202229` 已实际越过 line1799：原 seq72 接受 ADF0202，原 seq73 接受 ADF0211，随后原调用进入 `35d9428→3a54b74→3a7bca4`。新的首拒绝是 seq74 `qid912f0335`、48B `03000000` 加零尾，transport 返回-1024，在 `3a72318` 共享 send failure 点中止。因此 ADF path 的本轮原 AP 消费成立，显示完成仍为0。

原 `912f0335` 名为 Digital Level（电子水平仪），并非 ADF 包。原 `3a7bc40..84` 由输入 bool 非零构 op3、零构 op4，请求及响应均48B。`3a7bca4` 奇特地从原 request+40 而不是 reply 读错误，因此不能把 reply+40 称为已证 Sony status。后继显式虚拟模型仅保存 enabled bool、实际读回/回滚，并按公开本机控制合同回传48B；不模拟角度或传感器就绪，不声称原硬件接收者布局已恢复。其控制消费仍以新运行判定。

ADF0211 的原构造固定给 `00 01 01 00`，原 response+8 为独立 status，故后继同时将该配置保存/读回后给status回复，避免继续回显配置当状态。

`ap-batch-v79-20261109-202937` 已实际消费电子水平仪：seq74 op3、48B 请求与回复均发布、原请求释放正常；后继 seq75 首拒绝为 `91170319` 的4B `64 80 05 00`，其 source 为未使用的 `a5a5a5a5`。原 `3aa0104` 明确只 `osal_snd_msg`，成功即写caller结果0，不收reply。因此后继功能模型只保存/读回原 u32 配置并释放请求，不为该端点分配或发送任何reply。其业务具体名称不由该数值推断，保持opaque。失败注入核配置回滚及请求owner。

电子水平仪首个新内核构建失败在C90不支持循环变量声明，host及sanitizer此前通过；改为现有风格声明后cross构建完成。原失败 `903-external-module.stderr` 保留，未称host通过即原kernel通过。

这里只建配置状态，既不声称实际 CMOS/成像/HDMI 路径或传感器样本消费，也不以空 status 代替配置保存。全部显示/主页/MENU状态在内容验收前保持 false。
