# M5 UI setup native 服务实现与验证报告

2026-11-07，普通固件逆向 / flavor=null。授权和改动边界见 [scope.md](scope.md)。

已把既有 `ui-setup.c/.h` 接入一个匹配原5.15.179-scel-rt84 ABI的 resident kernel module，并由显式功能 profile 下的 monitor 访问同一 authority。三个 Backup ID、原32B时钟 callback、业务错误槽、实际 monotonic走时、写后读回及失败回滚均有源码与host检查；产物通过AArch64构建与普通exports审核。原件保持只读，现有 input-config 为320B/QID807a0060。没有启动 VM；native module加载、原AP消费、主页/LCD/MENU仍为未验。

## 原合同与实现

- `Backup_write`：原 `libbackup.so+21d8` 接 `W0 subsystem / W1 full_id / X2 input`，`+21f4`只取subsystem低16位。`backup.ko+1fbc`取固定数据尺寸、`+1f7c`真实复制、`+1f94`返回该字节数；`+8be4`写reply+4。用户 `backup_sync_msg+1a8c`把reply带回，`Backup_write+2224`返回reply。因此成功值是1B复制数1，不能返回空status0。原setter忽略返回值不免除适配层独立读回。
- direct-sync：原 `udate.ko+18a4..18cc`自身构QID0090013d，X1=handle、X2=.text+16a0、X3=NULL，注册API四参。原 `osal_uipc.ko+2e2c..34`从callback record+20/+28取body callback/context，以原消息头+24为body调用；这不是从输入status服务类推的ABI。
- 用户native桥：原 `libosal_uipc.so+3d38`发ioctl80000006；原kernel `.text+27c8..2b34`复制16B envelope header，取size-16分配原消息，复制source、调用原 `osal_snd_sync_msg`，再copy-back/free。M5原AP `3c79128..150`把完整48B清零后写size48/op2，因此source是0。
- callback只用32B body；通过原API取得size/source，不从payload指针减16读 metadata，不free、换source、分发或回队。core非零返回时显式写原s16 `body+2=-1024`；NULL或小于4B没有可写业务槽，模块panic阻止启动，不在void callback之后留下零ACK。
- 注册前核四字段queue全0；原注册本身拒绝sync冲突。self-pin在publish前取得；原注册失败归还pin并deregister chardev。注册成功后保留pin和唯一原im task引用，不提供unregister或module exit。成功但NULL handle隔离为fatal设备，不能继续原启动。
- 模块资产guard为原kernel/OSAL/UDATE/Backup/AppFw/im九原件。actual im首次admission通过`/proc/self/exe`完整SHA核定，再绑定tgid/group-leader/start/boot/mm/exec；thread admission另核pid/start_time。未知qid不由monitor接管；同low16原queue alias因无精确admission拒绝成功消费。
- `virtual-clock-v1`用普通导出jiffies/jiffies64_to_msecs；原CONFIG_HZ=1000。GPL-only ktime函数不引用。显式初始合法时间/zone与`{0,0,1}`由模块参数传入，没有Sony默认或原bank声明。

实现、接口、准确未来probe参数和加载顺序见 [README](README.md)。原`udate.ko`不能加载，且本模块须在既有probe移走原ko文件之前加载，原im启动之前完成。原input/dmm/cp-capid/display/provider/probe未改。

## 验证与失败保留

统一复现命令（只编译和运行host程序）：

```sh
python3 -B source/bootstrap/build.py
PYTHONDONTWRITEBYTECODE=1 python3 -m pytest \
  tests/test_ui_setup_native.py tests/test_ui_setup.py \
  tests/test_bootstrap.py tests/test_virtual_input.py -q --color=no
```

| 层 | 证据与边界 |
| --- | --- |
| core/native adapter | O2与O2+ASan/UBSan分别84断言，包含三字段实际修改/读回、32B边界/周围哨兵、错误槽、reason/op/type拒绝、真实host monotonic前进、失败restore |
| 实际device.c主机执行 | O2与ASan/UBSan，init参数/原udate冲突/asset失败/四queue字段/注册失败pin和misc回滚/copy-out恢复/actor与TID复用/admission/无callback/不可表示错误fail-stop；SHA、kernel I/O、OSAL明确用替身，不能当native加载 |
| monitor | 实际LD_PRELOAD宿主程序和fork；三字段共用文件authority替身，所有未知ID/QID原返回及errno保持；独立write/readback、错误reply、open/ioctl/close/身份错回包与native transport失败均不假成功 |
| AArch64 | ELF ET_REL/ARM64、原vermagic、module/current布局、72B ioctl/16B queue；全部UND按原kernel和osal的真实ksymtab/namespace判为EXPORT_SYMBOL；无cleanup_module/unreg/Backup依赖 |
| 合并构建 | monitor统一链接ui-setup.c、client；module、generated asset header、sources和artifact receipt并入bootstrap/build.json；input-config integration原检查继续执行 |
| native/原AP | module_loaded=false / callback_executed=false / original_AP_consumed=false / vm_started=false |

第一轮native build已过。首轮preload组20通过/1失败：测试替身CLOCK_BEGIN提前return，漏identity注入，导致预期错误未产生；修替身并把真实client的非零result分支固定报EPROTO。该失败是测试实现边界，不回写成原运行故障；`failure-host-v1.json`保存原tool transcript的命令/rc/原因（明确不是伪造raw stdout）。随后90项相关回归通过。最终ABI复核纠正了文档曾把MOVN立即数解读为8000fffa的错误；原组合实际得到`ffffffff80000006`，kernel清高位后index6对应rodata+3f0→text+27c8。`failure-abi-ioctl-v1.json`保留原错误与改正；builder现真实解码两条指令、核table relocation，并对关键BL记录并校验原callee重定位。运行代码始终调用原transport，未发过手写的错误ioctl。新增device lifecycle检查后，最终完整组与最终产物摘要以 `runtime/research/ui-setup-native-impl/final-validation.json`、`build-receipt.json` 和 `runtime/research/bootstrap/build.json` 为准；重叠host/core检查不累加为独立功能数。

## Evidence → Finding → Path

所有 source_ref 都相对项目根，content_hash字段在对应JSON中，完整原件与每窗口raw/SHA可读回复核。

| Evidence | Finding | Path |
| --- | --- | --- |
| E1 `runtime/research/ui-setup-native-impl/original-contract.json` 的Backup六段窗口，`build.py`可重提；完整/窗口SHA已记录 | F1 n/a_re/high/source-closed；location libbackup21d8/2224、backup1fbc/1f94/8be4：真实三参及字节数返回 | P1 callflow：monitor精确ID→同generation chardev WRITE→core实际写/读回→monitor独立READ→返回1；故障返回-1/errno，不把内核errno当Sony码 |
| E2 同JSON udate18a0、uipc2e08/27c8/4da4及lib3d38窗口，AP3c79128原bytes | F2 n/a_re/high/source-closed；四参注册、32B payload、source0、s16错误槽 | P2 callflow：完整qid admission→原direct ioctl→原sync wrapper→同代kernel core→业务错误或真实时钟→原copy-back/free→END核实际消费 |
| E3 `export-audit.json`、`actor-abi.json`、`build-receipt.json`，repro统一build；actual `.ko`SHA记receipt | F3 n/a_re/high/host-cross-only；module ABI与普通exports满足静态加载合同 | P3 solve：固定原资产/结构→private prepared外部模块→真实ksymtab审核→产物供主管后续统一native验收 |
| E4 `logs/*-test.stdout`、最终pytest log、`final-validation.json`及测试源码SHA | F4 n/a_re/high/host-only；共享authority client、错误/回滚/真实host走时已验 | P4 solve：O2/ASan/UBSan→实际preload/fork→input-config集中回归；native/AP/LCD状态继续false |

时间线：读原ui-setup报告与核心→补核M5 Backup返回链和原UDATE注册/用户ioctl→单kernel authority与同线程admission→module/monitor集成→首轮host替身失败留存并修→device.c生命周期故障注入→统一build、集中回归及receipt读回。技能附带tool-index/field-journal在本环境缺失，沿用既有Capstone/pyelftools、GNU交叉工具及clang/lld；没有另启分析服务或安装依赖。

## 未完成与风险

禁止VM，本次没有原加载或实际actor/clock消费证据。“可加载产物”只表示原kernel身份/ABI/依赖普通exports/结构的cross gate通过，必须由主管后续原guest实际insmod才可提升该层。物理RTC、op3默认日期、reason4/8、notify分发、完整Backup bank及原AP主屏/MENU均未实现/未验证。永久pin服务不能在同实例卸载/替换或重启原im；采用新实例做下一代实验。不可表示的坏callback将停止guest；这是显式fail-stop策略，不宣称支持所有原硬件UDATE业务。
