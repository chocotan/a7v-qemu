# 原 RM 空槽输入与可读主页后继

本项为隔离QEMU新增显式 `A7M5_ACCEPT_MEDIA=ui-media-empty-slots-v1`，保留原默认 `ui-media-simulated-v1`。旧simulate配置走原Default软件端点，原Start固定发存在，最终进入格式化／卡不可用告警；可读内容已由v20逐像素验过，但前景对话框消费MENU不导航。新profile以**虚拟、not Sony data**的两个已知空槽为输入，通过原RM服务／原MediaDetect生成absence，不修改AP页面、缓存、ready或原断言。

## 原合同

固定原资产：

- `libInfraMediaConfig.so` SHA `b37f7be40559eea31661e04bf88aaa2323075cddb52364031c19c6d3bd923cbd`。
- `libInfraMediaDetect.so` SHA `e9a70edd993bd93c96a680e8562c152e6a66d1ba463f1a84cb3dbd9eb9a96574`。
- `libInfraMediaCommon.so` SHA `8470f40d17fd1db022d8ff5ba38485a521df8a5dabe1ece4c940257ce78d1472`。
- `mcmn_drv.ko` SHA `c9b5d18668b55080107dd48fc6aac60a4fa8c697efb5706c5df3523fb72e3156`；不加载其物理驱动，只作为原合同证据。

原64B配置的deviceID改为ROM已有df00/df10（`/nondev/rm1`、`rm2`），实例logical ID仍为显式虚拟7f4d0001/2。原属性8/9和39保持，增加66/67（源byte19 bits2/3）；原BackupData2AttribData展开到Info+86/+87，原StartThreads据此选择RM。其余14项仍为未配置，不把零配置当NoCard。

原MediaDetect `105a4` 使用query9读取100B配置，`107e0/107f4` 证明每组mask在 `config+group*32+8`，不是四字节prefix后再加8。模型两组mask分别1／2，第三组及未知附加字段为明确的虚拟零配置，不宣称Sony物理拓扑。原用户MediaCommon也正常读取同100B配置，保留其原设备／callback／reject实现。

原内核服务队列 `80d9016e` 的命令9为24B头+100B配置，命令3为24B头+4B通知qid。原user helper要求真实reply队列；backend先释放原request，再申请／复制／发送真实reply。通知采用原7B格式 `{2,0,0,3,0,0,0}`：type2、两RM使能、两端口未连接、无hold/removal。原mcmnd缓存通知用登记qid作metadata source；原MediaDetect前端callback据该source释放，模型保留同合同。

原 `MediaDetect::Update(ff88)`／`StartInOut(fd64)` 局部AArch64执行：启用的空端口→状态word2／原inout0；存在端口及held存在端口→word1／inout1。两slot分别绑定原owned MediaInfo，mask1／2。该局部proof将原mcmn reject和最终MWF传输明确作为cuts，不声称它们native执行；首次fixture误读W2（队列）为inout已纠正为原W3，失败日志保留。`original-empty-RM-check.json`为分账。

## 实现与边界

`source/services/ui-setup/rm-native.inc` 复用既有模块的隔离model、im原执行文件SHA、leader/mm/start/exec/generation绑定。原mcmn模块已加载、队列被占、资产不符均拒绝。只在显式empty profile注册async服务；原旧simulate默认不变。请求头、尺寸、owner、reply/notify queue形状先核；未知／跨owner输入拒绝。所有回复和通知真实分配、读回、发送；失败时真实释放，释放失败保留pointer并fatal，模块常驻拒unload。无文件系统、块设备、SD映像、格式化或ready回复。

host用实际callback实现测试配置和7B通知、request先free、真实输出分配／转交／释放、malformed request、不支持／过期owner、allocation/send/free失败保全及原mcmn冲突。O2／ASanUBSan各6441核心断言、879device断言；C90/原kernel普通导出交叉构建通过，模块SHA `483dccbbc2b7b429ee75601a7ede9023f0213311aa1103d34d47d6d66bdbb279`。首集中gate夹具缺新增字段及pytest import失败留档，全部修后两worker回归通过。

## 原AP记录（持续更新）

v22 `092412` 在AP启动前被host `rm_notify=0` 与kernel实际 `rm_notify=0x0` 文本差异拒绝；模块确已注册，不能算原消费。host改精确实际字面量、两个worker检查通过，guest二进制／generation不变。原owner1715646正常QMP0／无信号，无RAM捕获（AP未启动），原失败保留。

v23 `092550` 已实际发生：原MediaCommon请求9，replyqid `80d5610a`；原MediaDetect请求9，replyqid `80af610e`；原register3登记 `80af6111`，真实7B通知发出。三request frees／三reply成功、notification1、reject0、fatal0。原Input随后实际收到两媒体事件 `0c000003/4`、status0、prevUNKNOWN、ex1，来自原callback，未手发App事件。原页面走rep_boot→rep_shooting→scr7240_0001。GPE0/GPE1真实绘制和flush继续，但首MP输出在既有resource/work/copy/reply共用出口拒绝，retained request `7ff755fec0`、frames0，主页／MENU不提升。原owner1719741正常QMP0／无VM信号。机器分账 `original-empty-RM-native-v23.json`。

本轮完整RAM保全被空间守卫拒绝：启动前free76829634560B，结束实际free约67984814080B，运行期间本文件系统可用量下降约8.8GB；本run只有约10MB普通文件，不能将下降归因于本run输出或擅自清理其它活任务。原CPU、LCD区域、monitor、CAP表和线程／console／失败收据保留，**完整RAM未保全**，不能声称完整证据。先完成自有历史RAM零洞回收，并在新预算增加12GiB并发空间余量。新MP诊断仅细分失败stage和progress／queue／wire前缀，不改原检查、资源释放或像素发布条件；后继结论另记。

后继v24定位并修复MP唯一receiver重新wait前的合法间隙后，v25 `100243` 的同一显式空槽profile已显示可读原触摸引导，连续epoch1/2/3；不再被卡错误告警覆盖。正常ENTER使原页推进，但后继0145显示配置缺口触发原wrapper断言；有限0145修复已过原ABI/host/cross，尚未原AP验收。v26 `102147` 更早出现原MP metadata字节0与旧decoder硬要求1的独立拒绝，原空槽合同没有回退或修改。其原完整RAM与QMP0/无VM信号均保留；具体根因、修复和后继验收继续集中记录在 `BLACK-NATIVE-UI-CONTENT.md`，主页/MENU保持false。

复现与原件位于 `runtime/research/native-media-routing-20261110/empty-media-*`、`original-RM-*`、`original-mcmnd-*` 和各run。所有旧告警、超时、原图及RAM保持原值；结束RAM仅经完整摘要／活引用／inode／path／mtime守卫挖零洞，不删除内容。主机输出均在项目目录；后续大写入继续64GiB保留预算。
