# A7M5 原 UI 的最小软件 GPE / LZ backend

当前补充：v40已实际显示原拍摄HUD，但正常MENU绘制出现mode2/byte73=137，旧guard拒绝并真实停止receiver，原失败不回填。原 `mpgpe::BitBlit` 的mode2先把RGBA4444源乘RGB常数、alpha常数255生成workimage，再递归mode1做原缩放/clip/混合；0/137/255三组原代码控制转换已经执行，实际两次提交、常数和第二次参数已核，硬件和外部资源等待为明确cut。软件功能模型现在直接消费原源像素，按byte73缩放RGB并量化到4444中间精度，保留源alpha，再按原几何clip/nearest和已有source-over输出；不写ready、不假完成，也不生成替代菜单。0/137/255与透明/半透明/不透明像素向量、未知mode3、A8模式及原alias/bounds/map/free守卫随同一批检查。硬件舍入和物理ASIC仍未验证；下方旧“mode2仍拒绝”仅属于历史阶段。

> 2026-11-10：原AP已经实际走到Sprite→GRM→GPE生产者，绘制/flush原消息已成功入80820884；原GPE线程实际停在LIRO启动等待，尚未进入worker。新增**显式**`software-owned-queue-v1`，从原OSAL队列消费真实消息，调用下方已有软件栅格和原SendDrawComp，不发送LIRO type1或更改原等待/ready。源码/host/交叉构建/原AP像素状态由新收据分账，原旧说明和旧失败收据仅保留历史；真实LCD通过前保持false。主线证据见 [RENDER-PRODUCER.md](../../report/2026-11-06-a7m5-bringup/RENDER-PRODUCER.md)。

## 显式常驻软件队列

默认不创建消费者。隔离QEMU验收需精确设置`A7M5_ACCEPT_SOFTWARE_GPE=software-owned-queue-v1`，bootstrap才传`A7M5_UI_SOFTWARE_GPE`，并在真实GPE/display attach与DMM/MP/LCD reservation校验后调用`a7m5_ui_start_queue`。该新profile只在原liro模块确实不存在、80820884无队列消息/消费者/广播/sync callback时启用，只有一个自持消费者。它是**虚拟软件接收线程，不是原LIRO或原Gperm::Main已运行**；原LIRO等待仍保留，physical LIRO/ASIC均false。

原libosal_uipc.so全SHA、长度、anchor、实际mapped-RX逐字节/inode/device和五个queue ABI入口经与既有原库相同的verifier核定，才允许native receive/size/source/free/stat。每笔真实native allocation须16B原header加精确payload，opcode只支持已有0/1/2/3/4/7，reserved0、实际OSAL source同队列，完成source仅原82动态队列或0。body完整复制/metadata双读/原free成功后才交已有worker执行；free失败保留原指针且不写像素，未知/畸形命令不回ACK，首错锁存使后续barrier失败。

Fill/Blit等真实写DMM的MAP_SHARED页，Flush排在已同步消费的同队列任务之后，只有实际工作成功才发原4B完成。沿用已有callback/physical range/map/plan验证，不造bitmap或图像文件。opcode5/6、GPE1、AP重启和物理LIRO后启不在该profile支持范围。若以后启用真实LIRO，须先设计互斥移交，不能并启两个消费者。

功能DMM启动现在显式开启`-machine ...,a7m5-gpe-ram=on`：QEMU独立RAM backing精确覆盖`0x3fe000000..0x3ff000000`，对应既有DTB的`sony-sram2`地址类，主DDR仍为4GiB。原Bitmap的`0x3fe557000/0x3fe4c1000`由保存页表证明是真实物理地址；此前该类仅有iomap声明而没有QEMU backing。此新增bank是`virtual-gpe-ram-v1`、**not Sony data**，不证明物理Sony SRAM。bootstrap要求精确虚拟bank启动token，RAM/DMM白名单加入同一有限范围，原DmmConfig和Bitmap分配地址不改。失败保全另存完整16MiB `failure-gpe-ram.bin`及SHA，保留原4GiB主RAM文件合同。

另有显式 `software-owned-queue-panel640-v2`，在上述原队列消费基础上建模一个固定640×480、仅output0的虚拟面板。它只在实际非flush绘制和后续flush均成功、display资源pin有效、原目标828809be接收者已注册为单个async consumer且无广播／sync时，沿原OSAL分配→复制→source9080003b/size/全字节读回→发送到828809be的输出信息数据事件。无接收者时延后，不报已发布；分配／metadata／send／free异常严格失败并保留不确定指针。事件是256B用户接收buffer，body+4为五份20B：仅output0的两项使能标志1、原raster字段640×480，其余为该显式虚拟模型的0；这不声称Sony物理CP包尺寸或未知字段原厂值已恢复。只发一次，不支持热插拔、改分辨率或AP重启。

该数据合同由固定原 `libObj19def0/19d864/19b2a0` 的复制／payload／cache链以及 `libMpApp19328/4b958` 的设备表消费约束；事件不写原cache、MP状态或LIRO/GPE ready。宿主验收要求同轮owned VDF source也精确为640×480／aspect1／无EVF，尺寸不符在启动前拒绝。host原AArch64有界reducer、真实heap所有权与故障注入另记；原CP事件消费、原Bitmap→最终scanout与LCD/主页/MENU尚须原AP验收，不能把发送返回0算作完成。完整链见 [MP-OUTPUT-NOTIFICATION.md](../../report/2026-11-06-a7m5-bringup/MP-OUTPUT-NOTIFICATION.md)。

后继显式 `software-dual-gpe-panel640-v3` 另消费原GPE1/core0队列80820885。原libObj的mpgrm::GraphicsDraw把自身两u32 engine/core传给原Gperm；保存的真实MP renderer已读回为1/0，最终帧的两片Bitmap真实分配但旧GPE0-only运行读回全零。两engine在同一已验证软件栅格mutex上处理实际原参数，分别真实收包／free／完成，日志保留engine；原物理双engine调度未验证。panel输出信息仍只由GPE0真实draw+flush触发一次。旧v1/v2不启GPE1，未知engine／core、未知opcode保持拒绝；第二线程创建失败须常驻保留已存在receiver与handles，禁止回退清理仍被消费的资源。本阶段不发送最终帧scanout1101或释放原OSD信号量，必须先独立证明原GPE1实际像素消费。首nativeGPE1 Fill已消费，但后继Blit的mode1／byte73ff被旧guard拒绝，原失败保留。原libgpe normalblend路径只使用field70的00ff00ff掩码，byte73仅在未支持的mode2 darker分支消费；对真实144B请求执行原mode1字节0/ff的CME控制转换，全部控制字相同（硬件提交／logger为显式cut，不算硬件像素）。仅新增mode1且byte73=ff的已观测形式，其他未知非零值与mode2仍拒绝；独立软件像素向量核透明／半透明／不透明的实际RGBA4444源覆盖结果。

新增 `A7M5_ACCEPT_MP_SCANOUT=software-mp-scanout640-v1` 只有和上述dualGPE profile同时指定才可启用；默认off。显示模块消费原828009b6/source828809bd的2176B／1100帧请求，严格匹配原同owner memoryspace／unit handle／Bitmap两次快照，限定output0／640×480／RGBA4444／无未知完成flag。先核真实GPE1任务与flush成功和无排队任务，持已有raster mutex双映射复制原physical payload／读回一致，再真实free原请求、用现有LCD原子双slot发布器复制并核digest，最后才分配和发送原16B1101完成给828809bd/source828009b6，让原callback正常释放传输。没有直接signal原OSD信号量，没有从GUI对象挑另一个地址替代final资源，也没有发送空ready。任何资源／消息／映射／像素／LCD／回复异常都停止消费并保留不确定pointer，发送失败不记完成。原请求opaque余量不作新语义；非output0、其它格式／尺寸、capture／expectflag与热重启继续拒绝。该线程/原handles常驻，display uninstall拒绝。

该profile的线程和DSO/原库handles为整个AP进程期常驻；启用后uninstall拒绝，不能dlclose或强行析构。宿主正常QMP退出结束独立VM；错误/原消息所有权/输入/输出及原失败RAM都留证。`A7M5_UI_QUEUE_CONSUMED`记录received/freed/applied，线程已创建与实际像素消费分别记账。host测试使用真实heap消息和真实栅格写入、原shape的flush/4B完成，OSAL exports仅在host fixture模拟；原AP实际消费另验。

当前交付是可构建、host 已测的 backend 切片，供主线恢复原拍摄主页面和 MENU 使用。**本轮没有启动原 VM，没有原 AP 绘图、原完成接收或 LCD 验收。** `framebuffer / proxy / Dataflow` 消费、Backup seed 和原 AP 启动由主线处理。这里不增加这些服务，也不提供完成 ACK 代用品。

## 构建和检查

从 `final/a7m5-qemu/` 执行：

```bash
make -C source/ui test all
```

所有 DSO、host binary、临时编译对象、失败日志和机器结果放在 `runtime/research/ui-build/`：

| 文件 | 内容 |
| --- | --- |
| `liba7m5-ui.so` | AArch64 DSO，109,040 B；SHA256 `c7440a71bdcc3ae55ba976c692fdc8e30b91096947c4e18b760140c540d1a16b` |
| `aarch64-build.json` | 实际 artifact/source/link input 摘要及版本检查 |
| `abi-validation.json` | 8 GOT、3 resource reloc、35 原字节 pins、3,932 条保留 asm 机器字节读回 |
| `test-results.json` | 最新 host 结果；独立 `host-*/test-results.json` 保留每轮原件 |
| `combined-v3.log` | 最终集中 host + AArch64 构建输出 |
| `first-failure-*`、`combined-v2.log` | 首轮失败与后继修正记录 |

交叉编译使用 `clang --target=aarch64-linux-gnu -fuse-ld=lld -nostdlib -mno-outline-atomics`、`/usr/aarch64-linux-gnu/include`，直接链接本项目 prepared/root 内 glibc 2.31 的 `libc.so.6 / libdl.so.2 / libpthread.so.0 / ld-linux-aarch64.so.1`。DSO 的四个 NEEDED 和全部 `GLIBC_2.17` symbol versions 已实际检查，未链接宿主新 glibc 或引入新依赖。

本机新交叉头文件会选择 `fstat` / `__isoc23_sscanf`，旧 libc 没有这些入口。薄 ABI 层改用原 `__fxstat(0,...)` 和 `__isoc99_sscanf`，对 AArch64 `stat` 的大小及关键偏移作编译期断言。原 libc `+c3380` 的 `cbnz w0`、`+c3388` 的 syscall 80 是 version=0 的字节依据；原 loader 提供 stack guard。首轮链接失败保留在 `first-failure-aarch64.json`。

## 原库身份与接入

[abi.json](abi.json) 和 [firmware-abi.c](firmware-abi.c) 管理 M5 地址、完整 ELF SHA、原字节和 slot 校验；[backend.c](backend.c)、[gpe-raster.c](gpe-raster.c)、[gpe-sprite.c](gpe-sprite.c) 不含 M4/C2 固件绝对地址。

- 原 libgpe：`8940a5bc3f969d8c522a5f546e63cb5894a3daa03d126596975862a34418b8ae`。
- 原 libObj：`80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768`。
- GPE anchor 是本库 `GpermFillRect +a1dc`，8 GOT 按 manifest 对应 `2f6c0/2f588/2f6d0/2f188/2f338/2f178/2f130/2f208`。
- worker 原型完整保留五参：`(int gpe, int core, uint32_t sequence, uint32_t source, const void *parameters)`；首版只支持 gpe/core 均 0。
- LZ 仅替换 `libObj+2be3a8 → 原169c94`，原 PNG `2beef0 → 174460` 和 parser 保留。

主控在 `RTLD_NOW` 装载两个原库之后、原 AP 绘图线程启动之前调用 `a7m5_ui_install(profile, gpe_handle, obj_handle)`，API 见 [backend.h](backend.h)。**仅 preload 这个 DSO 不会自动挂钩**，没有 constructor 或 dlopen interposer。两个原 handles 和本 DSO 必须持有至成功卸载。

profile 必须显式提供：

1. 实际 guest RAM 区间和 DMM payload 区间，各最多 32 个、端点 4 KiB 对齐、末端 exclusive。每个 DMM 区间必须完整处于一个 RAM 区间，不能跨洞。本轮主线提供 DDR `0x200000000..0x300000000`、上述实际独立backing的virtual GPE bank及按同一启动配置生成的memrsv/DMM范围；每个范围仍须完整归属已声明RAM，不能跨洞。
2. 可选的已独立核对 callback **精确入口**列表，最多 16 个。NULL callback 总是允许，非 NULL 必须在列表中且 native attach 时地址实际可执行。列表缺失时未知 callback 在映射/写入前拒绝。
3. 错误 log fd；负数使用 stderr。首个错误的原参数、op/seq/source/item/reason 同时可经 `a7m5_ui_last_error()` 读取，读取时须停止 workers。

attach 核完整文件 SHA、实际映射 inode/device、完整原 RX 段逐字节相同、anchor 和所有原 relocated slots；GOT 未绑定或已有其他修改会拒绝。随后真实打开 `/dev/mem` 并对每个显式 DMM 区间的首个页做只读 map/unmap 探测，才安装 hooks。实际像素路径使用 payload 的物理地址 `mmap(MAP_SHARED)`，不是自建 UI 缓冲区。

主控停止全部调用后，用 `a7m5_ui_uninstall()` 核 replacement slots 再恢复原 slots 与原页面保护。返回 5 是拒绝；**返回 6 是页面保护恢复待处理，必须保留 DSO、原库 handles 和进程状态，不能启动 AP 或卸载 DSO**，应在相同静止状态重试卸载。没有修改磁盘上的原 ELF 文件。

## 明确支持的切片

| 操作 | 支持内容 | 明确拒绝 |
| --- | --- | --- |
| Fill | RGBA4444 overwrite / straight source-over；RGBA8888 逐 RGBA byte overwrite；原 stride/x/y/w/h | 其他 format/mode、RGBA8888 blend、无效 geometry |
| BitBlit | 同格式 16/32 bpp 无转换 row copy；RGBA4444 source-over；A8 tint → RGBA4444 | 未实现的转换、变换、mode/flag、危险 overlap |
| Stretch | 无旋转 RGBA4444/A8 的 nearest；已有限制的 power-of-two tile；scale 字段为 1.0 | 旋转、未知 scale / filter / flags；不承诺 ASIC 舍入一致 |
| Multi | 原 0x318 参数，signed count **1..20**，32B destination/source rectangles + 公共0x288；目标/源宽高须相等 | count 0/负数/>20、任意不合法条目、任意 map/capacity 失败 |
| Frames | 原 0xf0 参数，count **1..8**；format0、style1/2 的真实 2px 矩形边框，四边逐条写像素 | count0/>8、style0/3/其他、其他 format、退化或越界矩形 |
| Flush | 在同一原 worker 队列上等待既有同步软件写完成，再走原 completion | 之前任一失败已锁存时拒绝，不能给失败绘制补成功 |
| LZ | 原 descriptor stream+8/image+10/format+18/width+1c/height+1e/input_size+20；format1/7/8 → 4/2/1 bytes；align16(width) | 无效格式/尺寸、输入容量不足/坏 token、输出超过16MiB、stride/bitmap尺寸/容量不匹配 |

每次 multi **先验证全批 plan，再取得全批全部 maps，最后写像素**；后项验证或映射失败时整个批次没有先写入的条目。公共 callback 和 source 只完成一次。Frames 的 style1/2 从原 `ef38` 路径的四条 2px 边及原 RGBA4444 pack 复用；原 worker 不处理 W2/W3，因此不发自己的完成，而依赖后续有序 Flush/Finish。

顺序是：实际 raster → 全部 unmap → 释放本次软件写 mutex → 16B callback `{u32 sequence,u32 zero,u64 argument}` → 原 `SendDrawComp(source,&status_zero,4)`。后者按 **非零成功 bool** 判断。async 且无 callback/source 的合法绘制不会制造 completion。未知参数不回退原硬件 worker，不忽略 callback，不清原序列标志。

post-write unmap 或原 SendDrawComp 失败会锁存错误并返回失败，不回滚已经写的像素；callback 按原顺序发生在 SendDrawComp 之前，后者失败不能撤回已发生的 callback。成功条件严格要求 map/lock 释放及原 sender 接受。原调用队列须保持串行；API 不另建异步队列。

LZ 输入先做私有只读快照并完整预验证，再调用原 image lock；目标 bits/stride/尺寸来自原对象。MemoryStream 原 vptr/getter、image 已用 slots 及函数所在原库地址会检查。原 bitmap 成功进入 lock 路径后必配对原 unlock；输出逐字节来自复用的 `source/native/sony-lz77.c`，未替换资源 parser、bitmap 分配器、PNG 或 libpng。

## 集中验证与证据链

O2 和 ASan/UBSan 两配置实际通过，各 `1,117,546` assert（大部分为失败后逐字节不变检查，不是独立用例数量）。测试包含非均匀颜色/stride、RGBA4444 pack、nearest/glyph 像素、1/20条 multi、最后条目非法和最后 map/短容量原子拒绝、公共 callback 一次、16B payload 全字节/顺序、mutex 与 map 释放、SendDrawComp 的 7/0 返回值、8框与有序 Flush、LZ 三格式/容量/尺寸/坏流/overlap token。另有14个 SHA padding/长度向量、2个原 ELF 正例、8个错误库/文件变异反例、旧 M4 ELF 与非 file-backed VA 拒绝、9槽 patch/undo 及保护恢复的 host 检查。测试源码在 [tests/ui](../../tests/ui/)。

首次 host 失败发现：非法 copy 几何从 copy planner 回落 sprite 后变成空裁剪成功。现在无 transform 的 overwrite copy 不进入这种回退，最后条目越界测试实际通过；失败日志未删除。

范围/授权（Scope）：只读本项目原 ELF 和指定 A7M4 参考，写 `source/ui/`、`tests/ui/` 与指定 ui-build 产物；无网络、无 VM、无真机、无原件写入。无单独 case 目录，范围与本节时间线随此自包含目录记录；flavor=null。

| Evidence | source_ref / 复现 | content_hash |
| --- | --- | --- |
| E-identity/imports | [原报告](../../runtime/research/display/REPORT.md)、survey/readelf；本目录 gen-abi.py + check-build.py | 原 SHA 见上；实际依赖及源码摘要在两份 JSON receipts |
| E-ABI | [port-map](../../runtime/research/display/port-map.json)、原 asm；`make -C source/ui abi` | 35 pins / 3932 原4B字逐条对固定 SHA ELF 读回 |
| E-host | `make -C source/ui test`，`ui-build/host-*/test-results.json` | 每轮命令、stdout、stderr、源 SHA 完整保存 |
| E-cross | `make -C source/ui all`，`aarch64-build.json` | DSO SHA 见上；所有原 link input SHA 在 receipt |

| Finding | severity / evidence_ids | confidence / location / status |
| --- | --- | --- |
| F1 M5薄适配与业务raster分离，八GOT及LZ单槽有严格身份guard | n/a_re / E-identity,E-ABI,E-cross | high / firmware-abi.c,native.c / source+host+build通过，guest未执行 |
| F2 有界批次实际写像素，拒绝不产生完成，原16B+bool契约保留 | n/a_re / E-ABI,E-host | high / backend.c / host通过，原AP接收未验 |
| F3 原LZ parser/lock链保留，解码和容量边界可host复现 | n/a_re / E-ABI,E-host | high / resource-lz.c,native.c / host通过，原资源样本与AP未验 |

P1（path_type=callflow）：原 AP 请求 → 原 libgpe 队列/五参 worker → 本目录实际物理 payload raster → 释放映射/写锁 → 原 callback/SendDrawComp。LZ 则为原 parser → 原虚表单槽 → 原 locked bits。以上前半 backend 已完成源码/host/交叉构建；原队列、原 sender 的接收端、真实原 bitmap 内容和最终 LCD consumer 仍待主线实测。

时间线：先完整读原报告/port-map/相关 asm 与 reloc并核SHA → 仅复用四个纯raster文件和已有LZ → 集中实现guard/worker/LZ/测试 → 首次host/cross失败保全 → copy回退与旧glibc绑定修正 → 最终集中检查与AArch64构建通过。

未检查：原 VM / AP / 主页面 / MENU / LCD、实际压缩资源流、framebuffer/proxy/Dataflow lease；物理 ASIC 等价与完整 GPE 格式均未验收。此交付不把这些项目标成完成。
