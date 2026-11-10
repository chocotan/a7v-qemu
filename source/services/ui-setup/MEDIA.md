# UI simulated-media v1

`ui-media-simulated-v1` 给原 `InfraMediaConfig` 提供有限、只读的虚拟配置输入，目标是原主页/MENU。它和 locale、guide、clock 共用一个 kernel authority、im owner、mutex 和 generation；默认关闭。moduleVersion=4，原 pointer-free ioctl ABI1/72B 保持。

本轮实现待集中 host/cross 构建和原AP验收。本文不证明端点已启动、NoCard、物理卡就绪、文件系统或主页像素。

## 原数据路径

原镜像含 `e100 → /nondev/simulate / type9` descriptor。原 attribute39 对应 `funcSimulate / 00cf0404`。当前source revision2有两个独立逻辑端点：attribute8 / `funcSlot0 / 00cf040a` 与 attribute9 / `funcSlot1 / 00cf0408` 分别赋软件角色，各自保留attribute39。原AP按优先序分类为0、1；它们共用镜像的模拟device类，不表示两张物理卡。attribute66/67/68均0时，原 MediaDetect 分派到 Default 引用。Default 的 Start/Stop 会沿原 MWF 同步通知，AP只借用消息，原 sender 返回后释放。底层失败有被原代码忽略的路径，成功返回0本身不构成验收。

原 `CreateMediaInfoTbl` 读取16槽配置，构造自己拥有的272B记录；原AP再经 selector0、offset和200B Info查询，分配自己的40B记录、动态qid和输入callback。原冷链另外用selector8/9/39分别更新Slot0/Slot1/Simulate三份SourceField，sequence constructor快照三ID；run先使用Slot0，不会自动改用Simulate。v48仅Attr39已真实消费1024B、selector0/39=1，但Slot0字段仍0，错误19保留；本修订仅通过原输入增加Slot0角色/支持字段，让原冷链重建，不能改已缓存对象。此实现不写原内部表，也不发送手工local事件。

Default 原代码的通知值1、Stop值-1及固定状态字只属于镜像的软件路径；不能据此称物理卡、NoCard或文件系统已验证。RM对象仍由原代码构造：原配置查询若发送成功但没有reply，可停在无限等待，10秒初始化latch不是该等待的解法。运行中须保留并核实际失败。

## 显式虚拟输入

两个已配置槽，各自64B和非零logical ID；其余14槽显式全零未配置。未配置槽会被原构造器拒绝登记，不代表“有设备但没插卡”。

| 输入 | 值与来源 |
| --- | --- |
| logical IDs | `7f4d0001`、`7f4d0002`，本虚拟owner分配的两个非零opaque token；不是Sony原机ID |
| device ID | `e100`，镜像的simulate descriptor |
| 连接节点 | 4个0，原转换器逐项跳过；没有声明物理连接 |
| attributes | 槽0仅8、39；槽1仅9、39。其它位含RM选择属性均0；软件角色保持独立ID和原Default记录状态 |
| cfg+0a / +1b | 显式raw00，保持opaque；未赋予未知枚举含义 |
| cfg+1c..3f | 显式raw00，所核构造链未消费；不称padding或原厂默认 |
| `00cf0404` / `00cf040a` / `00cf0408` | 均为1，原simulate与两个软件Slot支持判据；每个Slot优先匹配自己的支持字段，即使Simulate支持1也不能以Slot支持0放行 |
| 其它已消费CF支持ID | 0，关闭对应判据；`00cf0403`不在白名单 |
| `010d006c` | raw1，原转换后PCApp支持0 |
| `010d0085` / `0115005b` | raw2/raw2，原转换后USBHost支持0，不触发条件写回 |

槽字节ID为 `00cf0000 + slot*40(hex) + byte`，共16×64个精确1B项。支持域仅17个已闭合ID。没有通用bank初始化、持久写入或其他ID的成功fallback。

## 启用与读回

模块原参数增加 `media_profile=ui-media-simulated-v1`；client原环境增加 `A7M5_UI_SETUP_MEDIA=ui-media-simulated-v1`。base profile、clock、generation仍必需。两端关闭为默认；client未选择则原调用透传，client选择而module关闭则拒绝。

启用前核三份原库完整尺寸/SHA：`libInfraMediaConfig.so`、`libInfraMediaDetect.so`、`libMWF.so`。旧9项原件和locale的11资源门仍保留。模块只允许隔离QEMU机型，原im身份和owner生命周期守卫沿用。

AP前 `cat /dev/a7m5-ui-setup` 第一行为既有locale诊断，第二行为：profile/enabled、配置槽数2、完整128B `media_config_raw_hex`（两个连续64B记录）、三资产guard、成功读操作数/实际字节数、generation。诊断不绑定im、不增加访问计数。`tools/a7m5_ui_accept.py` 在提交原AP前读回逐字段/完整128B/guard/零计数；不匹配即停止。

## 公共批量读

原 `Backup_read_multi` 是**双参**：`(zero_terminated_u32_ids, void **outputs)`。本调用提供65个ID（连续64项加0终止）和64个输出地址，成功返回实际复制数64；没有第三个count参数。

client仅接选中profile内、合法槽边界的完整有序64项。先验证全部ID/终止/输出，再在同一fd发两个 `M5_SETUP_MEDIA_READ=6` 请求；每个32B，同generation，qid/source/reserved为0。kernel从同代不可变状态实际读取并返回32。client核echo、result和close后才复制64个输出字节；失败不改输出、不转入原native以掩盖本后端故障。单项SIZE/READ仍为1B；所有媒体配置和支持字段WRITE拒绝。

成功copyout后才更新 `media_reads/media_bytes`，不混locale计数；fork/exec/owner退出或代次不符拒绝。ioctl底层部分copyout失败仍可能留下用户前缀，不能声明已经撤回该前缀。

## 验收

依次核：模块完整128B/原库守卫 → 原每槽64ID调用真实64B消费 → 原selector0枚举/offset/Info/动态notify注册 → 原Start、通知实际AP消费及senderfree → 原主页/LCD → MENU/方向/返回像素 → 正常QMP退出。源码、host、构建、原AP各自记账。

证据入口：`runtime/research/ui-media-registration/`、`ui-media-config-fields/`、`ui-media-nondev/`、`ui-media-default/`、`appfw-v48-media/`。v46两空表、v48非空表但Slot0=0/错误19及完整RAM原件保留。主另外核了原24B谓词 `app+1953a5c`：保存v48真实页表中原指令一致，model index5、原表值0；若新实例仍相同值，Slot0后还会执行Slot1 Start/Stop。为避免只修首lookup，本修订预先提供两个独立软件角色。该只读表值不是新的原ARM执行，未来第二分支实际消费仍待验收。
