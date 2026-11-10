# A7M5 共享失败出口误判、ADF path 状态与首设 ID 更正

2026-11-09；普通固件逆向，flavor=null。范围仅限本机隔离 QEMU，原始固件只读，不接真机或物理 SD。目标仍为原 AP 拍摄主页、MENU 和真实原 LCD 帧；本文的 host 检查不代表显示目标通过。

**关键更正：`35d7208` 是多个错误分支共享的 fatal 尾部，不能用其相邻日期代码认定日期失败。原日志行号 1799 对应 `35d9338→3a533f4→3a779b4` 的 `adf_sys_set_path`，原失败分支 `35d94a0..950c→35d76b4→35d71dc` 最终复用相同出口。此前日期阻塞的判断错误，以下日期探针与缓存候选只作为被否定的调查记录保留。**

原 `3a77c20..60` 构造 ADF tag `2004`/command `0202`/inner12B，写四个配置字节，再在 inner+8 读取返回状态。实际 seq72 的配置为 `07 00 00 00`，旧 echo 回复使 AP 将 7 转换为业务错误 2。新功能模型把配置存入既有同代 u32 authority，读回比对后返回零状态；不声称物理像素链已执行。分配或发送失败时恢复原位置、条目数量与写入计数；同时修复原 generic rollback 总是写最后一个条目的错误。原 AP 越过该点以新的实际运行结果为准。

## 已证实的更正

首设 ID 的 v86/v87 变更把读取频率误当成了字段身份。同一固定 M5 `appFw.so`（SHA256 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`）的原指令明确显示：

| 原功能 | 原位置 | 完整 Backup ID |
| --- | --- | --- |
| 首设请求读取 | `3b27004..14`，MOVZ/MOVK 后尾调 `Backup_nread` | `02cf0014` |
| 首设镜像写入 | `3b27018..70`，双 `Backup_write` | `01070140` |
| 触控教学记录注册 | `352ae80..b4`，原长度寄存器为 1 | `02cf136b` |

`source/bootstrap/ui-setup.h` 与 `source/services/backup-memory/core.c` 已恢复这三个 ID。原 `02f90021/23/1d` 的业务含义不能由读取次数证明，不再作为首设字段拦截或播种。原版本记录仍保存在 `validation/original-modules-no-isolation.json`，本文更正其解释，不回填旧运行结果。

`tests/test_ui_setup.py::test_setup_ids_match_original_instructions` 从固定原 ELF 的三对实际 MOVZ/MOVK 解出 ID，并核对 kernel seed；monitor 进程/错误/跨 fork 夹具改用同一公开宏。首次完整回归因 12 个夹具还留有无前导零的旧 ID 而失败，原记录保存在 batch history；修正后完整组为 **417 passed，30 subtests passed**。

Backup 模块此前未列入 `a7m5_batch.py` 的源码重建列表。新增最小 builder 复用既有 kernel prepared 身份和普通 export 审核；统一批次现在重建源码并保存 receipt，不再在修改源码后静默使用旧 `.ko`。两个模块原 ABI、vermagic 和 undefined export 均检查后交付给原 AP 验收。

## 日期不是同一份状态

独立静态调查已逐项绑定 `93f4208/220/238/250/268/280` 到 `accurate_date_time_server_sync_*`。这是网络准确时间的缓存年月日时分秒，不能当作当前 RTC。`93f4298` 为 signed 64-bit `accurate_date_time_calc_diff_sec`；`93f42b8` 为缓存 exists；`93f4358` 为未更新警告标志。

原当前时钟同步 `0090013d` 已返回显式虚拟的合法 2026-11-07 日期。原 `load_accurate_date_time=2a74ab8` 则读 `/setting/acctime1.bin` 或 `acctime2.bin` 的 24 B 记录；缺失/短读/无效日期经原失败分支处理。其启动调用点为 `2b3c9e4`，受 bootfactor 与 exists gate 控制。静态消费、写者及候选记录见 `runtime/research/date-setting-source/2026-11-09_date-setting-source-report.md`，主会话已核关键原 objdump 窗口。代理达到轮次上限后已停止，补充结论仅为静态调查，不算原 AP 通过。

在 `ap-batch-v79-20261109-195918`，改正首设 ID 后仍出现原 `appFw+35d7208` 中止，无显示完成帧。手工 frame-chain 日期和全局快照存在矛盾，不能据此填日期、清 flag 或把缓存加载认定为未执行。增加原 `.eh_frame` 展开 CFA 与运行时代码字节观测，用于先核对实际现场。

## 无效路线与保留边界

- PRELOAD `date_time_add_seconds` 只记录到 `im.elf+2fa0`，未证明拦截了 appFw；相关输入不用于 AP 结论，主动实现已移除。
- `A7M5_UI_TRACE_DATE` 的 Backup 后轮询和批量轮询未给出实际 writer，已移除；原源码快照在 `runtime/research/date-probe-history/`。
- gdbstub 多次停在内核态/陈旧中断或未命中，未得到目标寄存器。保留脚本与日志，不再把 gdbstub 暴露为默认运行选项。
- `sequence_boot` 原 prologue 为 `x29=sp+0x40`，旧 `fp+0x100` 不是所声称的 `sp+0x100`。曾输出的 `BOOT_OBJECT vtable` 同样缺少对象身份依据，已删除该解释。现手工读回仍须由原展开信息核对，不能作为有效日期模型输入。

## 显式虚拟缓存候选未通过

`ap-batch-v79-20261109-200845` 使用 opt-in `A7M5_ACCEPT_ACCTIME=virtual-clock-cache-v1`，在 guest 的两个 `acctime*.bin` 路径写入 24 B 显式虚拟记录；calendar 与同实例初始虚拟 clock 共用 `(2026,11,7,12,0,0)`，diff=0，未消费字节明确置零。两个原路径原本均不存在，存在则拒绝覆盖；写后 host 与 guest 摘要核定。该记录不是 Sony 数据，也不声称实际网络同步。没有观察到原 `fopen` 打开缓存，仍在同一地址中止；`original_loader_consumed=false` 保持不变，不能把文件存在提升为修复。

手工 frame-chain 与 libgcc 展开已记录，两个返回地址附近的运行时代码字节均与固定 ELF 相同。但日期栈读回与全局读回仍不能闭合。下一项诊断在原 `Application_System_Init` 查找边界安装显式 date import observer：固定 PLT 原字节、目标模块/符号与原页权限先核定，只读取原函数会读的 7 B 输入并原样转发三参、结果及 errno。它只在原 TRACE_PINS opt-in 下启用，不清缓存标志、不修改日期、不抑制原错误；实际消费以新的原运行记录为准。

## Evidence → Finding → Path

| Evidence | Finding | 后续路径与限制 |
| --- | --- | --- |
| 固定 ELF 的 `3b27008/10`、`3b27044/4c`、`352ae80/88` | 首设三个 ID 可由原指令唯一恢复 | 共享宏、kernel seed、monitor fixture 和原指令回归一致；仍需原 AP 消费 |
| `runtime/research/date-setting-source/date-dispatch-map.json` 与原 getter/loader 指令 | 当前 RTC 与准确时间缓存分属两条数据链 | 保留原校验；先确认现场与加载顺序，不发送伪通知 |
| `runtime/research/ui-batch-build/history/` 与 `date-probe-history/` | 12 个旧夹具失败及后继 417 项 host 通过 | 不把 host 成功提升为主页/MENU 成功 |
| 原运行目录的 console、abort、failure metadata | 改正 ID 后仍无原 LCD 完成 | 显示/主页/MENU 均保持未完成 |

## 存储清理

本轮后段停止删除失败 RAM，转为清理可由原 `root.cpio` 完全恢复的旧展开构建目录。每次删除前比较完整 newc 路径集、普通文件字节、符号链接目标，并排除当前 receipt 和活 QEMU 引用。初次 host 60 秒时限在最终 receipt 落盘前中断；已删除 46 份展开副本，对应归档全部保留，事后摘要目录为 `runtime/research/ui-batch-build/expanded-cache-cleanup-1794225268089875201.json`。原固件、完整 dump、失败 RAM 与运行日志均未在这次清理中删除。

## 复现

```sh
cd final/a7m5-qemu
python3 -B tools/a7m5_batch.py build
A7M5_ACCEPT_TRACE_PINS=1 python3 -B tools/a7m5_ui_accept.py
```

acceptance 继续检查原 AP、实际 LCD 内容与正常 QMP 收尾。`capture_verified` 与物理硬件兼容性保持 false。完整 UDATE 初始化/通知、网络准确时间缓存的实际动态顺序、主页和 MENU 尚未验收通过；UDATE/cache 均不能继续当作本轮 line1799 的已证根因。
