# UI locale English v1 数据与诊断 API

`ui-locale-english-v1` 是只服务原主页/MENU 的显式虚拟 UI 配置，默认 `disabled`。它扩展现有 `ui-setup-functional-v1` / `virtual-clock-v1` 的同一个 kernel state、actor、generation 和 mutex；不建立 Sony bank，不声明工厂地区、原机保存值或非易失存储。moduleVersion=4，pointer-free ioctl ABI=1、72B 保持。新增只读模拟媒体接口见 [MEDIA.md](MEDIA.md)。原 AP 消费、主页/MENU、WBI/fullboot 均须由主会话另行验收。

## 启用与初态

仅在主会话的隔离实例中使用。旧 guide/date 参数和加载顺序不变：先原 OSAL，原 udate 不加载，原资源仍可见时加载此模块，之后启动原 bootin/im。构建本身不执行以下 guest 命令。

```sh
/sbin/insmod /tmp/a7m5-ui/ui-setup.ko \
  ui_memory_only=1 profile=ui-setup-functional-v1 \
  clock_model=virtual-clock-v1 generation=7 \
  initial_fields=0,0,1 \
  initial_date=234,7,11,7,12,0,0,0,0,0,0,0,1,0,0,0 \
  initial_zone=0,0,0,0,0,0,0,0 \
  locale_profile=ui-locale-english-v1 locale_summer_name=1
export A7M5_UI_SETUP_PROFILE=ui-setup-functional-v1
export A7M5_UI_SETUP_CLOCK=virtual-clock-v1
export A7M5_UI_SETUP_GENERATION=7
export A7M5_UI_SETUP_LOCALE=ui-locale-english-v1
# 把以上环境加入原 bootin/im 的既有环境与 preload 组合。
cat /dev/a7m5-ui-setup
```

`locale_profile` 只接受 `disabled` 或 `ui-locale-english-v1`。启用时必须显式传 `locale_summer_name=1` 或 `2`；默认0无效。关闭时忽略此参数。raw1→原 logical0，raw2→logical1，与语言 destination 的映射相反；本轮选1的 metadata 为 **explicit virtual logical0 selection**，文本标签和工厂地区含义 unknown。

client 也必须显式选择同名 `A7M5_UI_SETUP_LOCALE`，且原 base profile/clock/generation 合法。client 未选择或值不同，新增38个 ID 的全部 Backup 调用继续原 `RTLD_NEXT`，包括 SIZE。client 选择但 module 关闭时得到拒绝，不以 fallback 掩盖后端错误。

| 数据 | ID / 初态 | 访问 |
| --- | --- | --- |
| English destination | `010d008f` = raw1 | 1B，只读 |
| 其余35个 destination | `010d0090..010d00b1`、`010d0189` = raw2 | 1B，只读 |
| current language | `02cf03ff` = raw0 (English；raw1 是 Japanese) | 只允许写 raw0；真实 write/readback/revision |
| summer-time-name | `010d00bf` = 显式参数1或2 | 1B，只读 |
| 原 guide3 | `02cf0014` / `01070140` / `02cf136b` | 旧 bool 读写、complete/restore 不变 |

locale38 + guide3 = 41字段。`02cf0004`、`02cf0005`、`02cf000e`、其它未知 ID 不支持，不造0值或成功 ACK。locale destination/summer 的写即使值相同也拒绝。English-only profile 拒绝 current 的1..255。成功读、写、SIZE 返回1；错误不修改 caller 输出或设置状态。

## AP 前只读诊断

设备 mode0600；root shell 可以 open/read/close，无需 im 身份。read 不绑定 im owner，不经过 Backup，不增加 locale read/write/revision。每次 read 在同一 mutex 下取得快照；AP 前状态不变化，可分段读到 EOF。运行中跨多个 read 的快照不保证跨调用一致，严格初态检查应在启动 AP 前执行。

诊断是两行 ASCII、空格分隔的 `key=value`，各行结尾 LF；第一行为locale，第二行为默认关闭的media域（见MEDIA.md）。启用locale且 summer=1、generation=7 时第一行精确字段如下：

```text
locale_profile=ui-locale-english-v1 locale_enabled=1 locale_count=38 locale_current=0 locale_english=1 locale_summer_name=1 locale_raw_hex=0102020202020202020202020202020202020202020202020202020202020202020202020001 locale_asset_guard_expected=11 locale_asset_guard_passed=11 locale_reads=0 locale_writes=0 locale_revision=0 generation=7
```

`locale_raw_hex` 顺序是数值递增的35项 `010d008f..010d00b1`，随后 `010d0189`、`02cf03ff`、`010d00bf`，共38B/76个小写hex字符；它不是原 AP 的调用顺序。summer=1 摘要为 `059a9f125cf313023aee37b70bb984c7aca1b83fb2012c702277cf2984f1f9f4`。关闭时 enabled/count/asset_expected/asset_passed 均0，raw 为38个00，仅表示未启用内存，不能当作可读资源。

`locale_asset_guard_passed` 只统计 locale 的11个文件成功核尺寸/整文件SHA，不包含旧9项 guard。`locale_reads/writes` 只统计成功 copy-out 的 Backup READ/WRITE：SIZE、诊断、拒绝及 copy-out 失败不计。`locale_revision` 是同 state 的总 revision，guide/date 的合法写也会增加它；初态为0。

## C 与 ioctl 边界

- `a7m5_ui_setup_init` 仍建立原三字段/时钟，locale 初态关闭。
- `a7m5_ui_setup_locale_init(state, profile, generation, summer_name)` 进行首次显式选择；同代同选择幂等，换选择拒绝。错误 profile/gen/summer 不改 state。
- `a7m5_ui_setup_object_size(state, generation, id)` 是 authority 的实际 SIZE；无状态的旧 `a7m5_ui_setup_size(id)` 仍只列原 guide3，不能对 disabled locale 假报支持。
- shared header 的 `m5_setup_locale_index` 是纯静态 inline ID 白名单，standalone mwf 不需要链接新 helper；它本身不是 availability 判据。
- read/write 精确1B，拒绝与 authority state 重叠的 caller buffer；native adapter 也拒绝 request 与整个 native state 重叠。
- locale ioctl 与旧 date 共用已核 im actor：首次实际 locale 请求核 `/proc/self/exe` 的完整 im SHA，同 tgid/mm/leader/start/boottime/exec 才可继续，fork/exec/退出拒绝；诊断例外仅为只读 snapshot。旧 date 的 exact QID/source/32B/body/thread admission 原样保留。
- kernel current 写入后同锁读回，copy-out 失败恢复字段和 revision；计数仅在成功 copy-out 后提交。client 继续同 fd 再发独立 READ，比对后返回1。底层 copy_to_user 若部分失败，不能承诺已复制的用户前缀被撤回；authority 的写入会回滚。
- 没有每进程静态 setting store、新 authority、注册框架或异步服务。三字段旧 Backup 访问行为保持，locale 才新增 im 身份门。

## 资源与构建

builder 直接读取固定 SHA 的 `runtime/research/appfw-v43-backup-fault/fault-contract.json`，采用其中11项原路径/尺寸/SHA与已闭合 enum，不反编译、不扫描原语言。现有 `ui-setup-native-impl/original-contract.json` 以完整摘要复用原 ABI 合同；旧9项文件完整摘要仍核对。English 资源存在性、精确尺寸和实际整文件SHA在 build 与启用时 module 两侧检查，全部通过后才 publish；关闭时 kernel 仍只走旧9项 guard。

生成 `assets_generated.h` 只有元数据，运行资源不复制到公开源码。`sourceFreeze` 同时包含代码、README/API、测试、两个固定 JSON 和生成 header；构建结束逐项重核。AArch64 模块仅允许已分类 ordinary exports，不借 GPL license 绕过原 proprietary OSAL 的导出限制。

本轮独立产物在 `runtime/research/ui-locale-english-impl/stage2/build/`；`build-receipt.json` 记录 source/generated/module SHA，`export-audit.json` 记录普通导出，`preservation.json` 核共享树及原件不变。统一 bootstrap 的既有 builder 入口仍写原生产输出，供主会话统一构建。暂停历史和旧 module receipt 保持原样。

## 证据与验收

Evidence：固定 JSON 给出38字段的源数据合同及11资源元数据；C selfcheck、真实 host preload 进程、文件共享 ioctl 替身、kernel lifecycle/crypto/I/O/OSAL 明确测试替身验证实现边界；交叉模块审核结构/版本与 ordinary exports。

Finding：本实现提供有 guard 的显式虚拟 UI 英文数据，不会把 BSS 零值称作语言资产已就绪。host/cross 的最终结果以 stage2 receipt 为准。

Path：固定原资源 → builder 元数据 header → module 启用时11项 guard → 同代 kernel state → 原 client ioctl → 原 AP。v45原38项读取和English raw0写入已实际通过，见 [原运行记录](../../../validation/batch-v45-original-ap.json)。主页/MENU与新增media profile仍待综合验收，WBI/fullboot不在本目标。
