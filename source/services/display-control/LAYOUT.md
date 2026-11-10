# 原显示斜率与 YUV 布局的有限配置

本切片只推进隔离 QEMU 的原主页／MENU。v52同代有两笔真实失败：013a是异常栈所在请求；0148来自另一线程。不能用最后一条0148日志代替原EM首请求。

本次显示模块v5/18操作保留原Info/aspect、panel1、TC和OSD行为，新增两个依已配置panel资源的操作。它们的成功回复是配置接受／状态写入结果，不是物理ASIC完成通知。

| 操作 | 原请求 | 本有限效果 | 回复 |
| --- | --- | --- | --- |
| 013a | exact10B `0d203a010a0001800001` | device1/panel brightness slope完整u32=0，独立读回 | 12B `113a`，result0 |
| 0148 | exact40B，见下 | 同代panel资源核对；实际保存并独立读回完整32B布局配置 | 12B `1148`，result0表示校验接受 |

## 原源合同

013a的下层010d是 `VDF::VdfDisplayCmdSetPanelBrightnessSlope`。payload首字节是值，第二字节是设备选择掩码；本原请求00/01不是两个bool。原SubsystemAccessor setter设备1写owned资源+154完整u32、设备2写+158，getter同址；原setter返回后生成lower110d，再经原CP生成upper113a。模型仅准当前已观察的00/01，未配置或不匹配的panel资源拒绝，不用构造器全零冒成功。

0148的下层0305是 `VDF::VdfInputCmdSetYuvLayout`。原validator对layout1只准该布局选择与timing<4；成功先发送1305/result0，再复制完整32B转给设备F01d。原设备消费者使用layout、aspect、source flags和8B timing/id写入owned resource，有已解析getter；后续布局矩形setter分支、sel7设备fanout和物理apply仍unknown。因此本有限软件模型保存完整已验证配置并独立读回，明确区分configuration accepted和physical apply。

原layout0的矩形边界分支与本layout1不同，不能套邻近setter就宣称原layout1写了矩形。保留输入／输出矩形为原配置数据，不声称恢复所有硬件变换。

## v52完整原请求

```text
0d2048012800018007010100000000008002e0010000000000000000000000000300000000000000
```

原40B body来自caller保留的真实OSAL request地址 `ffffff807e5febc0`。原kernel页表、metadata的source81cf614c/size40、前28B日志及整包SHA `bc2e3c31d363ac7a44cdf20bec828ccfb5cf4e239262716b5f0264ae1ba0d4f5`核同。尾12B是实际读回，不是根据已知字段补零。

| body offset | 字段与实际值 |
| --- | --- |
| 8 / 9 / a | sel7、layout1、src1；保留原数字含义，不称三台设备ready |
| c..13 | in_yuv_area四u16 `{0,0,640,480}` |
| 14..1b | out_yuv_area四u16全0；该layout1原接受输入，不当有效帧 |
| 1c / 1d | aspect0、type0；不与GetDeviceInfo的设备aspect语义混为一项 |
| 20 / 24 | timing3、u32 id0 |
| 其余 | 原请求实际为0，整包精确比对 |

有限模型必须读取同state/generation的Info资源并核panel640×480及输入区域相容；未知、NONE或不同几何拒绝，不允许为新请求重配源。这是软件资源一致性规则，不等于Sony所有模式的普适边界。

## 实现和验收边界

`DC_MAX_REQUEST` 从28升40，`dc_value.payload`从20升32，CP公共owner的显示记录前缀也升40；全路径fixture、独立读回、模块ABI和能力矩阵同步。不能截成28B后成功。

两个操作均沿已核原临时dynamic source/原分配/独立12B回复/原sender free路径。成功回复前必须有完整源与真实参数读回；发布前失败恢复owned前像并释放自有未发reply，发布后不可假回滚投递。未知source/actor/generation或free不确定保留原失败，不重发。

无原LCD像素不输出占位图。后续实际原AP消费、原LCD帧、参数变化、MENU方向/返回和正常退出分别验收；本源码/host结果不提升native/physical/scanout。原证据、矩形分支未知和19范围验证入口在 `runtime/research/display-layout-0148/`。
