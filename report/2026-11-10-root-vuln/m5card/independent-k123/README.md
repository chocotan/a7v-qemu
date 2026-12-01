# K1/K2/K3 独立复核

K1 ✅；K2 ✅，但“必进 Update 准备路径”与“Update 调用成功并最终落盘”须分别表述；K3 ✅，原来的“六字段全匹配所以静默跳过”模型不成立，但目前证据不足以为会话 N 唯一定因。v1 的正常插卡落盘证据明显削弱“成功 Update 后只因直接拔卡而全部未写回”的解释。Register 与比较分支最终调用的是同一个 Update，参数同为 0,0，未发现 Register 专属的立即 Flush。

这是单个独立 worker 的复核，没有再委派。授权及边界见 [scope.md](scope.md)。原 m5card 文件及前人的结论均未改写，供主会话集成。

## 输入与验证边界

- `libmpr.so`：4,758,576 B，SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`。
- 当前 v5 `DATABASE.BIN`：10,485,760 B，SHA256 `e483fe6dca35f615a0e957e691e78a93eb75a8504d7ccaf12f7b4d9349607bab`。
- 既有 `/tmp/prm4.c`、`/tmp/fm4obj.c`、`/tmp/convw.c` 为解释辅助，判决以 ELF 原始指令及 Unicorn 读回为依据。
- 当前文件是 v5；会话 N 在原 README 中记作更早卡版本。除非有当时完整输入及摘要，不能把本次 v5 Select 的结果直接当作 N 的历史运行收据。下文对 N 的逻辑推导以用户给定的“当时记录 NRT=0、文件 XML 存在、MAIN 无只读”成立为前提。
- 模拟使用 Unicorn 2.1.4，复用已有 ELF 装载/重定位函数，独立实现严格的外部依赖桩。Select 实际调用的外部依赖仅 rwlock lock/unlock、strncpy、strnlen、snprintf、strstr、memcpy。未默认把未知函数返回 0；缺桩即失败。首两次缺 snprintf/strstr 的失败原输出已单独保留。
- `clear`、Select 是真实库函数；PRM4 比较/分支探针是截取的原指令，路径拼接被跳过，GetRemain/完整 Update/完整 PRM4/相机物理落盘未做动态贯通。因此这些探针证明字段及控制流，不证明设备上的完整修复成功。

## K1：✅ 偏移与值均确认

`0xdf0d8: add x23,sp,#0x4b0` 把 x23 定为 ri。MAIN 选择器：

```asm
df10c add x8,x23,#0xd1
df110 add x1,x23,#0xd0
df114 add x4,x0,#0x60
df124 ldrb w4,[x4]       ; map 侧存在标志，保存到 sp+0x98
df12c ldrb w4,[x1]       ; recordInfo 侧存在标志
```

NRT 在 `0xdf3d8` 取 `ri+0x1d7`，THM 在 `0xdf410` 取 `ri+0x2de`，SUB 在 `0xdf450` 取 `ri+0x3e5`，WAV 在 `0xdf46c` 取 `ri+0x4ec`。五者步长为 0x107；`v38` 比 `v35` 晚 0xd0 是伪代码栈变量划分，不能把 v38 内部下标直接作为 ri 偏移。

将 ri 先填 0xcc，单独运行真实 `0xadee0`，再调用真实 `Select(0xffffffff,0x41000001,ri,0)`；返回 0，逐字节读回及写钩子如下：

| 字段 | ri 偏移 | clear 写入指令 | 实际写宽/值 | clear 后 | Select 后 |
|---|---:|---|---|---:|---:|
| MAIN | 0xd0 | 0xadfa4 `strh wzr,[x0,#0xd0]` | 2 B，0 | 0 | 1 |
| NRT | 0x1d7 | 0xadfbc `sturh wzr,[x1,#-0x29]`，x1=ri+0x200 | 2 B，0 | 0 | 0 |
| THM | 0x2de | 0xadfc4 `strh wzr,[x0,#0x2de]` | 2 B，0 | 0 | 0 |
| SUB | 0x3e5 | 0xadfc8 `sturh wzr,[x1,#-0x1b]`，x1=ri+0x400 | 2 B，0 | 0 | 0 |
| WAV | 0x4ec | 0xadff4 `str wzr,[x0,#0x4ec]` | 4 B，0 | 0 | 0 |

clear 连路径开头一起清零；WAV 这一笔还覆盖其后 3 B。Select 自身也再次调用 clear，随后 `0x1ef1dc/0x1ef1e8/0x1ef1f4/0x1ef200/0x1ef208` 分别写入 1/0/0/0/0。片段号读回 62，只读位 `ri+0x24=0`。原 flagdump 读取的 0/0x107/0x20e/0x315/0x41c 是另一批字段/路径内容，不能作为这五个标志的证据。

证据：`results.json` 的 clear_writes、select_writes、clear_values、select_values；`disassembly.txt`。

## K2：✅ 存在标志不匹配是独立入口

对五字段循环的语义完整归纳：

- `0xdf0e0 mov w28,#0`：在每个编号相等的记录开始比较前清零。
- 文件存在且记录不存在：`0xdf138` 不跳，`0xdf140` 置记录标志 1，拼路径后 `0xdf250 ldr w28,[sp,#0x98]`。这里装入的是文件侧非零标志。
- 文件不存在且记录存在：`0xdf4a8` 不跳，清记录标志和路径首字节，`0xdf4bc mov w28,w4`。w4 是清前记录侧非零标志。
- 双方都存在、双方都不存在，直接走 `0xdf254`，不修改 w28。故后续匹配字段不会清掉先前差异。
- 五轮循环内只有上述两处置非零点；没有每轮清零，也没有其它隐藏的清零点。
- `0xdf874 ldr w28,[sp,#0xa0]` 是第三处相关置值点：只读不等且 a2 非零时强制加载 a2=1，再进入 GetClipInfo 验证路径。它不影响 a2=0 的本题路径。
- 其它 x28/w28 写入是生命周期外复用：如 `0xdf090` 的 map 指针、`0xdf5ec` 的临时地址、`0xdf7ec` 的末尾扫描记录 ID，以及序言保存/尾声恢复，不能算作五字段差异状态的清除。

只读相等、a2=0 的逐指令路径：

```asm
df270 ldrb w1,[sp,#0x4d4]  ; ri+0x24
df274 ldrb w0,[x26,#0x5c]  ; 文件侧只读
df278 cmp w1,w0
df27c ldr w0,[sp,#0xa0]    ; a2
df280 b.ne 0xdf870         ; 相等，不跳
df284 cbz w0,0xdf2d8       ; a2=0，跳
df2d8 cbz w28,0xdf4dc      ; 有差异，不跳
df2dc ...                 ; Update 准备：*a4=1，拷时间与只读，设字段
...
df324 bl GetRemain
df32c cbnz w0,0xdefa4      ; GetRemain 错误则退出
df334 cbnz w1,0xdf4c4      ; 剩余非零才继续
...
df4c4 add x1,sp,#0x4b0
df4c8 mov w3,#0
df4cc mov w2,#0
df4d0 mov w0,#-1
df4d4 bl sidb::Update
```

Unicorn 分别实跑 `w28=0/1`：得到 `df284→df2d8→df4dc` 和 `df284→df2d8→df2dc`；四个差异锁存测试也验证新增/移除置非零，随后的匹配保持非零。

结论：**只要该记录和存活 map 项来到编号相等分支，NRT 记录 0/文件 1 就必进 Update 准备路径，即便只读匹配、a2=0。实际调用 Update 仍依赖 GetRemain 成功且非零，Update 本身还有状态/保护/位图等错误出口。** “只读是唯一 Update 入口”明确错误。

## K3：✅ 旧模型被推翻；历史事件仍不能唯一归因

### v1 证据对 Register/Update 刷新机制的约束

用户提供的更早真机结果：同卡 v1，正常插卡、直接拔卡，无弹出；DB 从 10 MB 扩至 1,887,469,568 B，新增 101440..101451 共 12 条。此为用户提供的现场事实，本 worker 没有拿当时前后原件重算摘要。

Register 并不直接 Flush：`RegisterM4RecordInfoOnSidb@0xd8f88` 发 UniqueId、组 recordInfo，结尾：

```asm
d92b8 mov x1,x20
d92bc mov w3,#0
d92c0 mov w2,#0
...
d92c8 mov w0,#-1
d92cc bl sidb::Update
```

与 `0xdf4c4..0xdf4d4` 的比较分支同一个 API、同一组 bool 参数。新增与更新在 Update 的 onmem 新记录标志处区分（`0x211180`），但最后汇入同一转换及 SetFlushArea/SetFlushAreaHeader。Update 的末尾 `0x211288/0x211290` 只登记脏区，不执行 Flush，也不因 Register 调用而选择另一套 Fsys 回写接口。Register 的 IssueUniqueId 会另改分配元数据，但没有独立的“注册立即 Flush”。

Register 在 PRM4 的入口 `0xdf618` 置 `*a4=1`；Update 准备路径 `0xdf2ec` 也置同一输出标志 1。_Load 从 `[sp+0xb7]` 取它：`0xdfeb8..0xdfee8` 决定 SetHeaderParam；`0xdfff0..0xdfffc` 将它装入 movie load finished 参数；`0xe00a4..0xe00c4` 再并入总 load finished 的修复标志。

因此，v1 证明“当时存在某个正常插卡期间的实际写回触发”，并否定“直接拔卡一律导致不落盘”。它没有证明每条 Register 立即 Flush，也没有证明 N 的等待时间、上层消费者、保护状态相同。高偏移 dirty block 的 Fsys_Seek+Write 本身即可扩长文件，不必假设先完整写出整个媒体池。

### Flush 谁调用、什么时候写、拔卡是否兜底

完整的本库直接调用点见 `static.log` 首部。包括：

| 调用者 | 调用 Flush 位置 | 可确认触发语境 |
|---|---:|---|
| mpr::SidbFlush | 0xc1888 | Edit 的队列任务，完成后 cond_signal |
| mpr::Edit | 通过 SidbFlush，安排处 0xcd2f8 | 编辑完成阶段；入队并 cond_wait 等待刷新结果，不是任意 dirty 自动触发 |
| mpr::file::flushDB | 0x12dd6c | 外部同步请求刷新指定媒体 |
| mpr::file::_FlushDB | 0x12e4d8 | 以 slot 转 mediaId 的任务入口 |
| ReConstruct / ReConstructFixContent | 0xdb9d4 / 0xe23f0 | 显式重建/修复流程 |
| stillrecord::_write_db / _write_db_from_grouping_end | 0x112904 / 0x112b28 | 正常拍摄/分组写数据库阶段 |
| FileQueueStopCmpPostVpgExit | 0xfcd40 | 视频录制结束相关队列阶段 |
| FilecueWriteWav / CopyDstCancel | 0xbcd08 / 0xc459c | WAV 写及复制取消 |
| 两个 stripped local | 0xc4218 / 0x1543f0 | 未给未恢复函数名；后者紧邻 Update 后显式 Flush |

额外只读查看发现 appFw.so `0x3adbb94` 调 `file::flushDB`（包装函数从 `0x3adbb80` 开始）；libInfraRemote.so `MtpwIfDbWrapper::FlushDataBaseToMedia@0xe947c` 的 `0xe94a0` 也调用它。本次没有继续恢复 appFw 的 load event→Flush 请求完整条件，**不能冒称已找到 v1 那次插卡写回的唯一上层发起者**。_Load 和 Register/PRM4 本身都没有直接调用 Flush。`sidb::Thread@0x1e8bbc` 消费 record-changed 回调队列，并非周期 Flush 线程。

Flush 原指令的关键边界：

- `0x2214b4..0x2214b8`：媒体等于 g_pseudoMediaId，则走 `0x221910` 返回 0，不做 Fsys 写。
- `0x2214d8` 检查 g_dbStatus==3，不符返回 0x409；`0x2214f0` 的 gb_protected 非零返回 0x408；无效媒体映射返回 0x403。
- 正常锁是阻塞获取；代码没有“锁忙则静默丢弃本轮”的 trylock 分支。主张锁竞争造成无落盘，需要未完成/被移除等额外证据。
- `0x221684..0x2216c0` 把 dirty set 转到 FlushInfo 队列并清理原登记；后续 `0x221798` Fsys_Seek、`0x2217d8` Fsys_Write、`0x221858` Fsys_Flush 真正持久化。I/O 出错会返回 0x401，此轮脏项已经从源登记取出，不能假设自动重试恢复。
- `sidb::Unload@0x1eb5e8` 不调用 Flush；`0x1eb75c` 只 Close，之后 DB status 归零。Close 不能保存尚未提交给 Fsys_Write 的内存数据库修改。故拔卡前仍 pending 的改动可以丢失，拔卡没有这层库级兜底承诺。

### 解释排序

排序是依据当前静态证据的排查优先级，不是统计概率。若进一步有“PRM4 已成功完成”的运行证据，第 2 项应上升为首个具体模型。

1. **N 没有在预期 DB/媒体上跑到本记录的比较，或在首次修改前提前退出。** _Load 的 `0xdfe24..0xdfe38` 只有 sb_sidbLoaded 与 sb_mediaProLoaded 同时非零才到 PRM4；否则跳到 `0xdff24`。PRM4 的 MakeM4RootSubFolder、GetRootSet、FindM4Object、sort 和 Select 都有错误出口（`0xdef7c/0xdefa0/0xdefd8/0xdf014/0xdf088`）。这与 DB 原样兼容；“相机识别了卡”不等同“此媒体 M4 修复完整成功”。旧 N 输入与当前 v5 不同、读了另一个 slot/数据库、实际固件/目录前缀不同，都属于需要先核历史证据的同一类，不能用本次 host Select 排除。

2. **(b) 前缀污染导致目标 map 项被清洗，随后只有 Delete；Delete 的上层修复标志遗漏使刷新通知与 v1 不同。** fm4obj `0xde468..0xde4b0` 表明同编号前缀首个接纳者胜出；后来的不同前缀跳过。若异常长 MAIN 文件先被接纳，后来的普通 XML 可能被拒；`0xde200/0xde208` 必须 MAIN、NRT 同时非零，否则 `0xde708` erase。不要把文件系统枚举顺序当成名字序的已证事实。**但 map 消失本身不足以解释 DB 不变**：root 存在时 PRM4 会从 `0xdf5bc` Delete，或从 `0xdf570` 删除较小 root；Delete 在 `0x1f2154/0x1f2160` 也登记 header+record dirty。新的区别是：这些成功 Delete 分支没有像 Update/Register 一样置 `*a4=1`，且 Delete(...,0,0) 在 `0x1f2168` 跳过 record-changed callback。故它可能只留下内存删除，却没有与 v1 相同的“修复了”load 通知。如果上层依该通知请求 Flush，DB 可以原样。后半句是待核 appFw 消费条件，不能冒称已证实；一旦普通拍摄等公共 Flush 发生，删除理应变成卡面证据。

3. **已进 Update 准备/调用，但没有成功完成持久化所需的修改。** GetRemain 错误或剩余为零会挡在调用前；Update 的无效 ID/位图 0x403、status!=3 的 0x409、gb_protected 的 0x408 在 `0x211034/0x21146c/0x211474/0x21147c` 可见，转换非零也在 `0x2111c0` 提前转清理。这些出口的“可运行相机 UI”不能等同修复成功。由于成功 Select 同样要求有效映射/位图/状态，若已确认 Select 成功且无状态变化，其中几种解释会被压低。不能笼统说所有 converter 失败都没写过内存：它可能已部分改内存，只是未到最后的 root dirty 登记。

4. **(a) Update 已成功并登记 dirty，但公共 Flush 未及时发起，或 Flush 的 guard/I/O 失败，拔卡丢了 pending。** 代码上仍可能，但 v1 明显削弱它；Update 与 Register 同 API、同 bool、同修复输出标志，不能以“Register 独有落盘机制”作理由。需补充 N 特有的过早移除、错误状态、pseudo/protected 媒体或未发起刷新等证据。普通锁等待不是已经确认的解释。若当时已稳定等待足够久且同媒体随后完成一次会强制 Flush 的正常拍摄，这项会进一步降低。

5. **(c) 单独的 root 缺失/编号不等，不是一个完整的成功无写回模型。** 当前 v5 的 bitmap bit1=1、rec[0]&0xf=0、rec[7]&0xf=2；GetRootSet(type5) 的 `0x20e20c` 条件集就是 {2,3}，在真实媒体 status=3、映射正确的前提下它应入 root。只缺 root 而 map 存活，会走 Register；只缺 map 而 root 存在，会 Delete；编号不等的成功 merge 也不会凭空无副作用。要保持无改动，需 root 与目标 map 都被排除、或中途失败、或与第 2/4 项组合。故 c 不能单独顶替此前“六字段全匹配”。

6. **其他低证据解释**：修改发生在另一个数据库/分区，取证比的是另一版本；运行后又被别的流程恢复成输入；现场所称“正常识别”其实是另一媒体/静态显示。没有历史摘要、实际播放和分区路径记录时这些不能逻辑排除，但没有代码或现场证据支持它们优先于前项。对于当前相同输入，“成功 Update、NRT 从 0 成为有效链接、成功写回，但所有 DB 字节恰好相同”没有支持；dirty 标记不等于完整成功，但这里不能用无变化泛指更新成功。

最稳妥的裁决：**N 的证据更支持“没有完成预期的有效更新并写回”，不能再把它解释成全部字段匹配，也不能从正常 UI 推出已执行目标命令。** 若要求在“PRM4 确实完整跑完”的条件下选一条具体解释，先查“枚举污染→纯 Delete→修复标志仍 0→未触发上层刷新”；若未证明 PRM4 跑过，则先查入口/输入/早退。当前证据不允许唯一选定。

## 下次插卡仅观察卡面/相机的区分方案

每轮从同一已备份起始卡内容开始，固定固件、slot、文件属性、供电和开机模式，记录 DB 全长+完整 SHA256、所有关联文件的 SHA/长度/时间/属性，以及原目录项顺序。把“正常识别”细化为电影模式中的片数、C0062 能否完整回放、时长/缩略图、是否提示修复、活动灯何时熄灭；不要仅看主界面或卡容量。

按三个观察条件对比：①不拍摄，等待相机完全空闲后正常关机再取卡；②同起点，更长等待后正常关机；③同起点，完成一次普通拍摄（同一媒体）并等保存结束、正常关机后取卡。这里只提出方案，不执行真实卡写入。若需对照历史“直接拔卡”，优先用已有收据，不在活动灯亮时重现实验。

读回不只看文件长度或总 SHA，要解释变化落在哪：root 记录清零/bitmap bit1 清除支持 Delete；原记录仍在但 NRT 链接非零支持 Update；多出新 unique ID/root 支持 Register；仅时间/校验变不足以单独证明目标记录更新。若直到普通拍摄强制 Flush 后才出现删除，显著支持第 2 项；若出现 NRT 补齐，支持 pending Update；所有条件目标记录始终原样，则入口/早退/不同输入优先。拍摄本身也可能改变媒体状态或触发其它维护，故观察仍是区分证据，不能替代运行跟踪做唯一证明。

## 证据链与复现

| Evidence | source_ref | repro_command | content_hash |
|---|---|---|---|
| E1 | 原 libmpr.so + 原 DATABASE.BIN | 见下命令 | 完整 SHA 见本文输入和 results.json |
| E2 | results.json / run.log | review.py | 见 storage.json |
| E3 | disassembly.txt / static.log | review.py / static_review.py | 见 storage.json |
| E4 | 用户的 v1 真机前后描述 | 当前用户补充 | n/a，本 worker 未获当时原件 |

| Finding | severity | evidence_ids | confidence | location | status |
|---|---|---|---|---|---|
| F1 K1 偏移修正 | n/a_re | E1,E2,E3 | high | 0xdf110 / 0xadee0 | confirmed |
| F2 K2 第二入口 | n/a_re | E1,E2,E3 | high | 0xdf284 / 0xdf2d8 | confirmed |
| F3 Register 与 Update 共用回写核心 | n/a_re | E1,E3 | high | 0xd92cc / 0x211288 | confirmed |
| F4 纯 Delete 不置修复输出标志 | n/a_re | E1,E3 | high | 0xdf570 / 0xdf5bc | confirmed |
| F5 N 历史原因及 Delete 通知影响 | n/a_re | E1,E3,E4 | conditional | _Load / appFw 消费边界 | unresolved |

P1 (callflow)：E1→clear/Select→F1；map+record 比较→F2→Update 准备（未执行写侧）；Register→同 Update→SetFlushArea→公共 Flush→Fsys_Seek/Write/Flush→F3。P2 (callflow)：前缀不等→map erase→Delete→dirty，缺 *a4 置位→F4→上层是否 Flush 尚待核→F5。

执行时间线：读取原输入/原缓存；Capstone 核对指令；两次依赖缺口失败（各保留原日志）；补正确依赖桩后 clear/Select/分支断言通过；静态核对 Flush/Register/Delete/root set；生成本报告。未回填或改写既有失败记录。

从项目根目录复现：

```sh
PYTHONDONTWRITEBYTECODE=1 \
PYTHONPATH="$PWD/final/a7m5-re2/report/2026-11-10-root-vuln/dynamic/work/.venv/lib/python3.12/site-packages" \
TMPDIR="$PWD/final/a7m5-re2/report/2026-11-10-root-vuln/m5card/independent-k123" \
python final/a7m5-re2/report/2026-11-10-root-vuln/m5card/independent-k123/review.py

PYTHONDONTWRITEBYTECODE=1 \
python final/a7m5-re2/report/2026-11-10-root-vuln/m5card/independent-k123/static_review.py
```

保留本目录小型脚本、日志、失败收据和报告作为下一消费者（主会话/后续审查）的可复核证据；没有生成镜像/VM/后台进程/socket，未执行回收。逐文件实占、SHA 和文件系统可用空间见 storage.json。
