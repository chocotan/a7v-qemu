# 0165：原设备信息查询的功能数据源

本切片仅服务隔离 QEMU 的原主页／MENU。原 `200d:0165` 请求8B，等待18B数据回复；原 `0118` 本轮另有 panel=1 变体。现有 owner/generation、消息分配、原 source、队列检查、发布与 free 边界继续适用。源码、host、原AP和像素分别验收。

## 原字段与命名证据

`runtime/research/display-query-0165/` 固定原CP路由、18B writer和0118完整u32写者。真正下层是 `VDF::VdfDisplayCmdGetDeviceInfo` / `2001:0121`，读取两个设备的尺寸与两个 aspect；它不是空完成回执。

`display-device-identities/` 与 `display-device-enums/` 通过原CP source→上层回复→原AP参数→原命名 trace 闭合以下接口：

| 18B回复偏移 | 类型 | 原消费者含义 |
| --- | --- | --- |
| 0..7 | 4×u16le | `200d / 1165 / 18 / 8001` |
| 8、a | 2×u16le | panel 水平／垂直尺寸 |
| c、e | 2×u16le | EVF 水平／垂直尺寸 |
| 10 | u8 | panel aspect |
| 11 | u8 | EVF aspect |

wire aspect：`0=NONE、1=4:3、2=16:9、3=3:2`。它们不是connected、ready或工作完成状态。原CP两个getter存在不对称clamp；本切片直接配置合法wire值，不利用fallback冒充已初始化。原CP raw image的零与条件bulk-copy写者都不当作fresh物理初态。下层12B scratch的长度单位保留原研究边界，本实现只使用已核的上层18B。

原 `0118` 的mask=3使panel/EVF分支生效；原 `b112002` 读取body+9的panel byte，`b112008` 把它写入完整u32。模型仅准入实际已证0/1，保存完整zero-extended u32并独立读回；不按source未知值扩大到任意枚举。仍无额外completion。

## 显式虚拟资源

当前模块v6的 `info_profile` 默认 `disabled`；关闭时不允许查询凭BSS成功。`virtual-vdf-info-v1` 要求显式传入六项参数；数据属于同一kernel state、generation及原im owner，不来自Sony bank或每进程静态副本。

本次验收选择：

```text
info_profile=virtual-vdf-info-v1
panel_width=640 panel_height=480 panel_aspect=1
evf_width=0 evf_height=0 evf_aspect=0
```

这是一份**新定义的虚拟资源配置**：panel 640×480 / 4:3、EVF NONE。不是先前已有的640×480硬件资源证据或Sony factory值，也不宣称连接状态。NONE与零尺寸是本有限虚拟profile的成对规则，不推广为所有Sony原模式规则。

源10B顺序为4×u16le尺寸、2×u8 aspect，当前明确数据为 `8002e001000000000100`。configure完成后必须从同state独立读回全部10B；参数或代次变化拒绝，同数据可幂等。数据查询不从空request payload覆盖资源，也不改设备属性；未知source不发布。

模块加载前仍核隔离machine及原kernel/OSAL/AP/CP五资产的完整SHA/尺寸，字段映射以同一原CP身份为界。CP组合内容门同时记录新profile的七个参数；runner实际insmod参数须与该门相同。AP前读取真实device诊断，核known/10B/raw值、几何/aspect、代次、初始零请求计数。

## 原消息事务

原AP用 `osal_snd_msg` 后在临时source等待独立数据回复；这不是borrowed direct-sync。provider真实alloc18、填已核header、复制本代实际source10B、set source `92840747`、send回原temporary source。原AP复制18B后由自己free收到的reply；provider仅free原request。

错误或中断不把未知source转成零数据。发布前失败释放自己拥有的reply，状态／计数保持原事务规则；已发布数据不能回滚成“没有发送”。保持原allocate/send/free返回码与owner不确定性，不能只看函数rc0。

## 内容型验收

构建／host通过不代表原UI。实际检查依次为：组合内容门 → guest source10B读回 → 原0165请求 → 原18B数据消费及原接收方free → 原0118 panel1真实写读 → 原LCD proxy像素／摘要 → MENU／方向／返回 → 原QMP正常退出。

首次原frame必须记录实际宽高并与显式配置核同；不匹配保留原PNG和失败，不称设备geometry已验证。source/display/abi.json只约束原库和函数身份，没有一个隐含的640×480默认；原绘制器仍从原prepare/frame消费数据。无原像素时不生成占位截图。

物理ASIC、物理LCD/EVF、connected/ready、拍摄／录像、SD和完整启动均不由本切片提升。v51已在guest读回完整source10B并发布一笔18B设备Info数据，panel1原u32写读/requestfree也已完成；原AP独立reply copy/free与原LCD几何仍未直接采到。新增OSD配置及下一轮整体结果以新build receipt和原run证据为准。
