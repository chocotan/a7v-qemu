# 原启动末段控制：状态消费与负业务结果

2026-11-09，本机隔离 QEMU，原固件不改。原 AP 主页/MENU/LCD 内容目标在通过前保持未完成。

## 已在原 AP 消费

| 功能 | 原证据 | 功能实现与实际运行 |
| --- | --- | --- |
| ADF path `2004:0202` | 原 `3a779b4` 构12B inner，response+8为status | 配置保存/独立读回后给status，`202229`越过原line1799，详见 `ADF-PATH-STATUS.md` |
| ADF0211 | 原 `3a7894c` 固定配置 `00 01 01 00`、response+8为status | 独立同代配置保存/读回；`202937`后继实际消费 |
| Digital Level `912f0335` | 原 `3a7bc30` 非零bool→op3，零→op4，各48B | 显式虚拟enable状态；`202937` seq74实际发布和释放；不提供角度/就绪/精度 |
| 单向 `91170319` | 原 `3aa0104` 4B `00058064`、只有send，不等reply | 保存/读回并free，不生成reply；`203252`原seq76成功，其后CP4051/40c5/4102实际受理 |
| 人脸检测菜单覆盖40ed | 原 Thumb `b43acac` 读msg+8 u8，非零归一1，写 `c1f81b8+d8e`；条件外部helper `b7a6548` | 自持bool、全部256种输入及失败回滚；`203723`原seq79受理，外部helper未执行、物理人脸检测未验证 |

运行名均带完整前缀 `runtime/runs/ap-batch-v79-20261109-`。固定原app SHA为 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`，原CP逐窗口及digest复用 `runtime/research/imaging-batch-contracts/pins/`。这些是配置控制消费，不能累计为实际图像/传感器样本功能。

## 新的 DMM 负业务路径

`203723` 原seq80调用 `9061003c`/op18、40B、unit `00050b58`，参数来自启动 `35d9630..964c`。原 `3ad1cc0` 的 `3ad1e20` 读reply+2 signed16，负值使调用者保留输出0并转换业务错误；`35d9650` 明确允许失败后跳过可选单位大小的保存。

旧audio-only模型把这条未知请求当transport错误并把整个DMM/CP状态隔离，随后真实CP4139也被连带拒绝。后继对这一个已识别请求给明确 `8018/status=-1024` 的40B负业务reply，不分配lease、不增加serial、不把slot0标published、不声称单位容量。原AP消费负状态与reply free仍须在新运行验收。未知其它请求仍保留拒绝。

host检查通过真实socketpair消费这笔reply，核负状态、size0、无map/serial/slot污染，再在同一authority发正常音频分配并成功。该检查证明服务未因合法负业务查询停止，不代表目标单位存在。

## CP4139全块复制

原 `handler-b4382d0` 仅将msg+8起 `0xd0=208` B经原memcpy helper复制到owned root+a08，然后root+a07置1。新owned `bulk4139`与小参数事务分开存储，保持通用40B ledger限制；精确216B请求、同代actor/owner/metadata、完整payload比较、实际volatile写入/读回、复制flag/revision、原request free均独立执行。release或检查失败还原原块和imaging事务状态，不分配reply、不造CP后继事件。

host覆盖208B各异内容、216B边界、最后字节在中途变化、request free失败回滚。内核原2048B单函数frame阈值保留；不把大块添加到每个小参数事务双快照以增加栈占用。diagnostic用64/64/64/16四段核定完整原始块，`downstream_applied=0`。

## 原 AP 后继结果与网络配置

`ap-batch-v79-20261109-204545` 原seq81收到DMM负业务reply且两边释放正常，原seq82完整CP4139受理/读回/free，原seq83继续CP4181，再进入显示配置。没有修改原AP错误检查；运行已进入后继sequence（未额外观测boot函数返回值，不等于完整启动通过），中止在 `sequence_get_wired_ether_info` 的44行，frame `3666e58`。

原 `libNetServiceEther.so:e610` 首先 `Backup_read(02d50014)`，必须返回1B。原run在此返回-2，服务给错误导致sequence终止。原flag0分支 `e694..e6cc` 自行构造未配置的网络信息；flag非零才再读100B配置记录。下一小切片通过现有显式 `virtual-zero-v1` defaults提供这个source-proven fresh flag0，unknown/strict仍原样转发，不构造Ethernet响应、不声称虚拟NIC存在。

独立GLM审查对bulk事务和DMM负业务未发现must-fix；其中“host代码不涉及guest栈”的说法不正确，主会话已拒绝该解释，相关C确实编入resident模块。主交叉构建与原kernel加载已通过，2048B frame阈值未增加；不以代理一句无风险代替实际编译。

## 证据链与边界

原send/request→source-bound模型实际保存/读回→原transport释放→原AP后继调用，是本轮配置消费判据。host检查、交叉构建、原AP、原LCD内容分开；所有失败原件保留，正常QMP收尾在各run `shutdown.json`。主会话已核 `195918/200329/200845/201459/202229` 五轮QMPquit/rc0/无VMsignals，后继按各自收据记账。

先前日期推断与无消费缓存候选已撤销接线，源码/日志在 `runtime/research/date-probe-history/` 保留。详见 `DATE-INITIALIZATION.md`，不能将其静态日期结论再当原line1799根因。

后续磁盘低水位用无损zstd保留RAM：17份4GiB转储先压缩，再流式解压核完整尺寸和原SHA，才移除未压缩副本；73,014,444,032B变为4,133,868,476B，回收68,880,575,556B。每run `ram-archive.json`记录原/归档摘要，原 `failure-ram.json`不改，完整日志见 `runtime/research/date-probe-history/ram-lossless-compression.jsonl`。使用 `zstd -d -c failure-ram.bin.zst` 可恢复原字节，不把仅保留摘要当RAM保全。
