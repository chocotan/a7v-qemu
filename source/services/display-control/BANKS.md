# 主线程通知门与24条YUV布局选项

本批只推进隔离QEMU原主页／MENU。原v53已经完成013a斜率与三次0148完整布局接受，后续0500和0144仍拒绝。本实现必须保持正常消息、真实配置消费和原像素三者独立。

## 0500：原通知门及真正1500事件

实际请求为 `0d2000050a0001800100`，来源是原main source（v53为81cf6119）。原AP使用 `send_no_wait_with_main_thread_i`，当前函数没有等待回复；但CP handler实际分配并发送12B `0d2000150c00018000000000` 到保存的sender，然后把owned资源根+4写为完整u32=1。该字段被后续通知域筛选逻辑读取，不能把sender字段+54c当成业务状态。原post-enable函数是两字节BX LR，不由此推出硬件ready。

有限模型仅准已观察值1/尾字节0：保存同代owned u32 gate和独立saved_source、读回后真正发布1500事件，再按原请求所有权释放。它按事务prepare/publish/commit保护失败前像；不宣称逐条还原原CP send-before-store的可见时序，也不称1500是当前AP函数等待的同步completion。事件接收与free需原运行证据，不能以send0替代消费。

main source必须与已绑定原源一致。原AP主receiver在3a7d244载入9de3758，并在3a7d254调用 `osal_rcv_msg_tmo(...,-1)`。原OSAL队列word1也计blocking waiter，已在MP保存RAM和原接口证据中核实。因此只有0500的同main source投递允许形状 `{queued=0, word1=0或1, broadcast=0, sync=0}`；其他临时回复仍保留全零形状门。多waiter/callback、queued、broadcast或sync继续拒。stat不是owner-generation pin，不能把该形状证明误写成队列身份认证。

## 0144：完整776B与逐记录转换

原API为 `SendVDF_SetYuvLayoutOption`，不是原像素或OSD bitmap。请求是8B header `0d20440108030180` 加固定24×32B source records，共776B；原v53整包已由保存RAM中的caller-retained指针、source/size metadata与页表读回核同，SHA `1610448778e32f448ddc6ece6dc8a4d8ddf584f4f79484aac3194631bd47d7a0`。

每条记录必须结构化处理：

| offset | 处理 |
| --- | --- |
| 0 | source选择掩码，按原转换清bit4：`value & ef` |
| 1 | mode；active记录中仅0/1；mode1跳过矩形边界分支 |
| 3 | typed enum；原validator允许0..7及特殊0x16（十进制22），不发明名字 |
| 4..11、12..19 | 两组4×u16矩形分量，使用u32加法避免x+width溢出 |
| 20、21 | 原byte字段，保值；原转换日志不等于拒绝条件 |
| 22、23 | 本upper转换清零，故原context分支在当前路径下给相同结果 |
| 24 | timing型byte，active时要求小于4 |
| 28..31 | opaque u32保值，绝不解引用为指针或DMA地址 |
| 2、25..27 | 原转换初始化零；其余未复制位置同样保留原转换规则 |

原inactive mask0跳过后续validator条件；active mode0分别按selector的原尺寸界验证：0为640×480，1为1920×1080，2为2048×1080（其他按原getter回0界）。本upper转换的selectors恒0，不把这些常量叫作已运行CMOS资源。mode>=2、timing>=4、enum3不在原域或几何越界拒绝。

额外的功能资源边界要求同state的Info源为显式虚拟panel640×480/4:3、EVF NONE；它是本profile的一致性要求，不推广为Sony所有布局模式。所有记录及尾部opaque字段完整转换和逐字段读回，不能只memcmp一个前缀或保存大blob后回成功。

## 自持双bank和接受结果

原lower030b通过MMGR读取记录、校验后写两个768B bank之一，原DevCmd f01e最终将768B实际复制到owned cache并置dirty。模型以两个固定768B bank承载同类自持软件配置，活动bank才是live资源。准备阶段写inactive、独立读回全768B及typed字段，再提交active/known/revision/dirty_pending；失败前像与发布不可逆边界保持原消息规则。

每slot的payload继续最多32B，0144只在slot中保有界summary，实际数据放独立双bank。完整数据必须可从诊断读回并独立hash核同；内核`%ph`有64B上限，诊断逐字节生成完整768B hex，不能输出截断却称全量。原记录前缀仍最多40B用于有界日志，`bytes=776`与完整数据消费单独记账。

回复为真实12B `0d2044110c00018000000000`，仅在结构化校验、自持写入与全量读回后产生。它表示配置接受，不能证明后级ASIC apply、所有selector物理目标、scanout或帧已完成。dirty_pending保持，模型没有伪造frame-ready、清gate或host重绘。

## 集成和验证

显示模块v6/20操作，CP静态依赖精确核v6；其他Info、OSD、斜率和40B布局接口保持。大记录最大输入776B，日志前缀40B、slot payload32B、专用双bank768B各有独立边界。kernel core编译必须通过 `-Wframe-larger-than=2048 -Werror`，不得为复制双bank而放宽内核栈门。

源合同与原字节：`runtime/research/display-0500/`、`runtime/research/display-0144/`。另同轮DF0116已证原typed两个hook均空操作，AP不等待也不查sendrc，可继续保留已知unsupported；不为了成功数制造state或ACK。optional912503d0仍unknown，未据返回失败宣称阻塞或完成。

最终验收仍要求原请求真实消费、1500接收/free、1144接受数据完整读回，以及原LCD像素、MENU按键/返回和正常退出。host、源码和参数cache成功不提升原LCD/物理项。
