# unit063a 功能音频 allocator（普通 Linux owned pages）

显式 profile 保持 `functional-audio-unit063a-v1`；当前音频模块 **v3 / ABI3**，经 **CP capid v6** 的默认关闭 profile接入唯一 public owner。模块 init 用 `alloc_pages_exact(0x402000, GFP_KERNEL | __GFP_ZERO)` 真正持有一段连续普通 RAM；实际物理地址来自 `virt_to_page` / PFN。本轮仅 source、host 和 AArch64 交叉构建；没有启动 VM，native/AP 消费仍待主整批验收。

ABI2 和固定 reserved-PFN 模型已退出当前源码。v39 的 `request_mem_region` EBUSY、未导出的 conflict API 边界、旧日志和模型仍保留在 `runtime/research/dmm-native-ebusy/`；本次修改前的源码、测试、模块和收据完整前像另见 `runtime/research/dmm-buddy-impl/history/pre-buddy/manifest.json`。普通页分配不宣称 System RAM resource claim 成功，也不借 GPL-only API 或修改 license 绕过原导出边界。

## 构建与部署参数

在项目根执行，均不启动 VM：

```sh
python3 -B source/services/dmm-audio/build.py
python3 -B source/services/cp-capid/build.py
python3 -B -m pytest tests/test_dmm_audio.py tests/test_dmm_resource_claim.py -q
python3 -B tests/cp-capid/test_build.py
```

前置为已通过的原 kernel prepared tree、原资产、stream2 和 display provider。构建各自复制 prepared 小树，不执行 `modules_prepare` 或改共享 kernel。新 audio 输出只在 `runtime/research/dmm-buddy-impl/`；CP 输出在其 `cp-capid-build/` 子目录。原 `dmm-audio-impl/` 和 `cp-capid-build/` 继续保留旧证据，不能把它们的 ABI2/v5 模块直接混入新 batch。

主加载者部署到 `/usr/kmod/a7m5_dmm_audio.ko`，参数准确为：

```sh
insmod /usr/kmod/a7m5_dmm_audio.ko isolated_only=1 model_tag=functional-audio-unit063a-v1
```

这段命令只说明 guest 加载合同，本任务未执行。没有 base/PFN/reservation 参数，不新增固定 audio `memrsv`。原 OSAL/stream2 依赖就绪后，组合顺序为 **dmm-audio → display-control → cp-capid**；即使 CP profile 关闭，普通静态依赖仍要求两个 provider。display 和 CP 的完整参数见各自 README。

## 实际 backing 与两个 slots

| 项目 | 当前合同 |
|---|---|
| 原 CP API / extent / pool | `063a → [0700] → 21`，原数据不改 |
| 原 pool 研究常量 | root `0x222000000` / bytes `0x10d00000`，不限制 buddy placement |
| 连续普通 RAM | `DA_RESERVED = 0x402000`（4 MiB + 8 KiB，1026 个 4 KiB 页） |
| 内核 order | 请求需 order11 的 8 MiB buddy block；原 `CONFIG_FORCE_MAX_ZONEORDER=12` 支持，exact allocator 归还多余页 |
| 实际 base | 原普通 allocator 返回页的 PFN，必须页对齐且全 span 位于 `[0x200000000,0x300000000)` |
| slot0 / slot1 | `state.base + 0*0x201000` / `state.base + 1*0x201000`，共享同一 allocation |
| wire / owned | 每 slot wire `0x200300`，owned `0x201000`，尾部 `0xd00` 独占 |
| CPU / user mapping | kernel direct-map 缓存指针；user 使用普通缓存 pgprot，同一 PFN，无 uncached alias |

init 在发布前核 exact DT model、实际 kernel release、原八项文件 SHA、4 GiB DDR DT node、合法 initrd 边界；分配后按实际 base/span 检查 DDR 范围，逐页核 present/early/valid、**非 PageReserved**、虚拟页与连续 PFN 一致，然后用 `READ_ONCE` 逐字节读回全部 `0x402000` 的零。原 `init/initramfs.c` 在解包后以 `free_initrd_mem/free_reserved_area` 归还页，DT 中的旧 initrd 范围不代表当前占用；v41原日志先释放536744K，再分配到该区，所以不再静态排斥旧范围。仍reserved、坏页、不连续及非零读回继续拒绝，日志单列 `former_initrd_overlap`。无 `ioremap`、`request_mem_region`、资源树插入、`vmap` 或第二份 backing。任一失败在 misc/publication 前以相同 pointer/size 调 `free_pages_exact`，清 state；成功后 self-pin 到整个 VM 销毁，模块没有 exit/unload 路径。高阶 buddy 分配可能因内存碎片或 OOM 失败，返回真实错误。

`map` / `unmap` 只是已持有 slice 的 view 生命周期：claim 不重新分配普通页，不建立影子映射；未发布 lease 的释放清 view，allocation 仍驻留。两个 slot 的 host 检查使用真实 memfd 共享映射、多个显式 DDR 地址标签；这些标签不当作 native 物理地址证据。初始分配/校验、零读回及失败 free 的原函数由 host harness 原样提取后执行，allocator/page 元数据本身是明确的 host fixture。

原 ICDT 的 DDR class `[0x200000000,0x3ff000000)` 能表达整个功能 DDR 区，但这仅是地址分类源证据。buddy allocation 不模拟 Sony pool21 游标/节点放置，不证明 DMA bus alias、物理 ASIC 或 CP RAM/RTOS 历史。

## ABI3 与原0020/002a协议

`dmm_audio_api.h` 的 identity 仍为80B：ABI=3、size=80、非零本实例 generation、实际 `physical` / `span_bytes`、wire/owned、slots、精确32B model 和 flags。flags 必须恰为 `DA_ID_ASSETS | DA_ID_RESIDENT | DA_ID_OWNED_PAGES = 0x0e`；旧 reserved bit1 不设置，CP v6 在 bind 和每事务核完整 identity，拒 ABI2、reserved flags、DDR/对齐/溢出/尺寸错误或 bind 后地址/代次变化。

| 请求 | 严格输入与结果 |
|---|---|
| `9061003c/0020` | AppFw动态 `81cf6000..81cf6fff`，完整40B；unit63a、wait=-1、options=1、其余原 builder 字段含末4B为0。借用实际 slice，清零且全读回；回8020/N1/status0，实际 handle/address、wire200300 |
| `9061003c/002a` | ICDT动态 `82826000..82826fff`，完整40B，handle+8，原 builder 其余为0。查同owner已发布 slot/generation/instance/serial/view，回802a/N1/status0；不重复分配或修改 buffer |
| `0021/0022`、sync、未知/陈旧/未发布 handle | 真实拒绝并留 caller ownership；不发空 ACK |

原消息分配、setsource、高8 send、request/reply free、40B ledger、actor与重入/quarantine规则不改。enqueue前失败回收未发 reply 并回滚新 view；query 失败不释放已有 lease。enqueue成功后 request-free 失败保留已发布 lease/reply，不撤回或重发。published leases 驻留到实例结束。

八个普通导出为 `identity`、`transport`、`send`、`sync_send`、`claim`、`read`、`write`、`release_unpublished`（完整名均以前缀 `a7m5_dmm_audio_` 开头）。CP仅静态导入前两项。claim/read/write/resolve 使用 state 的真实 base/span 和完整 actor+instance+serial+handle+slot+范围检查。

`/dev/a7m5-dmm-audio` 的 read 为只读诊断。mmap要求当前 pinned im actor、O_RDWR|O_SYNC、完整 live lease、全 `0x201000`、精确物理 offset、RW/SHARED且不可执行，另经 `da_resolve` 核实际 owned view。DONTCOPY/DONTEXPAND/DONTDUMP、VMA计数、禁止 mremap 和执行权限等原 guard保留；有VMA时不能unmap。user映射用普通 `vm_get_page_prot`，与 cached kernel slice一致。原AP `/dev/mem` 与原domain0 allocator未修改。

## 原 AP span 更正及后续边界

[AP原表调查](../../../runtime/research/ap-audio-span-batch/README.md) 已证明 P1 **API063a→[extent0700]**，正常成功首片 N=1、size=`0x200300`；两条0700为候选。旧十条 `0x10000` 属于 **API04bd→[extent063a]**，不能套给 API063a。`evidence.py` 直接核原P1的两个API映射、两条0700和十条另一API候选；已撤销“AP只有64KiB、ICDT必因短源拒绝”的错误判断。不需派生P1配置或新AP backend。

继承的 PCM16 写界公式保留：

```text
r = (2 * (L + 0x110)) & 255
actual = 2 * L + 0x320 - r
reported = 2 * (L + 0x110) + (r ? 256-r : 0)
required_AP = max(0x200300, actual)
```

原 AP extent 的已知尺寸可容纳 CP 整片搬运；实际 PCM16 L 尚未取得。对正常偶数 L，原 `0x200300` 写界为 `L <= 0x10006e`；`L=0x100070` 的reported虽为200300，实际写到200400。CP独占页尾不属于AP容量。没有重做codec/Opus调查，也不把该后续L边界用于阻塞当前scratch allocator。

## 证据与验收

`build-receipt.json` / `allocator-api-audit.json` / `export-class-audit.json` / `host-receipt.json` 在新输出目录。build核原配置、普通 exact-pages exports、actor ABI、O2/ASanUBSan核心、AArch64 core和真实module；pytest另核提取后的原init/map/unmap/identity、OOM/越界/非连续/页属性/零读回/失败free及mmap guard；CP host综合保留CAP/HDMI/display组合并核动态双slot/query和旧ABI拒绝。

host launch门核实际原件/kernel文件、精确隔离model、4 GiB DDR、initrd边界、现有reservation语法/不重叠及实际部署module身份，**没有固定audio memrsv要求或预设物理base**。该门不证明运行时页归属；实际模块日志/identity须由主batch读回。DMA、codec、声音终端、播放、physical ASIC、capture和原AP消费均未在本轮验证。
