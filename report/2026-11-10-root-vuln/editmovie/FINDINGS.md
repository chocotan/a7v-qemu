# A7M5 EditMovie / _TransferStillFile 生命周期闭合（主会话依据子代理证据整理）

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
  SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
- 方式：只读静态分析；子代理到回合上限未落 FINDINGS，本文件由主会话按其结论与 `work/` 脚本（`globdat_refs.py`、`xref.py`、`full.dis`、`edit_dis.txt`、`edit.c`）整理。未运行 VM/真机。

## 0. 结论

**EditMovie 链是用户多步触发，不是插卡自动；未发现新解析面或 infoleak-to-card。**
与 NRT 审计（`../nrt-klv/FINDINGS.md` §2）的"repair 链媒体加载期自动解析"是两条独立链，分别记账：

| 链 | 触发 | 状态 |
|---|---|---|
| `mpr::_Load → ProvisionalRepairM4 → … → GetRecordInfoFromNrtMeta`（NRT XML 解析） | **媒体加载自动** | 已审（NRT 报告）：expat+std::string，无写原语 |
| `mpr::Edit → EditMovie → ClipStatusMovie → UpdateNrtFile → ParseNrtFileFromMp4` | **用户编辑/剪辑操作** | 本文件：闭合 |

## 1. EditMovie 线程生命周期（闭合）

- `0x4272f0` 是纯 `R_AARCH64_GLOB_DAT → mpr::EditMovie 0xd1fb4`（动态链接器加载时写入）；
  库内对它的引用**仅 1 处**：`mpr::Edit 0xcc7f8` 内 `0xccfb4 ldr x0,[x0,#752]`。
- 线程创建：libmpr 无 pthread_create 导入，统一走 `osal_create_waitable_thread`：
  `mpr::IntegEditInit 0xc2098` 创建 `execqueue<execEdit_t>::thread 0xcaa88`。
- 生产者：`mpr::EditEnqueue 0xc5a7c` 构造 0x48B 请求（+0x40 = &mpr::Edit）入队；
- 消费：`execqueue::_thread 0xca9a0 → blr [req+0x40]` 调 `mpr::Edit 0xcc7f8`（帧 0x2140）。
- `mpr::Edit`：栈上建 6120B 广播请求（`add x0,sp,#0x950`，+0x17e8=6120 恰抵 canary 区），
  按记录类型（`[sp,#552]` ∈ {4,8} → EditMovie；1 → EditStill）把函数指针存 `req+0x17e0`，
  `broadcast_queue::post 0xa6d54` 复制 6112B 入队并 `pthread_cond_wait` 等待。
- 执行：每 slot 广播线程 `broadcast_queue::exec 0xa5f90` 在 `0xa687c..0xa6888 blr [msg+6112]` 真正执行 EditMovie。
- `EditMovie 0xd1fb4` 按 `a0[6]` 分派：0=DeleteMovie、1=ProtectMovie、2=RotateMovie、5=ClipStatusMovie、其它=Rating；
  `memcpy(v7, a0[6], 0x728)` 取参数；完成后 `pthread_cond_signal` 唤醒。

## 2. 触发条件：用户操作，非自动

`EditEnqueue` 的 5 个调用点全在对外编辑 API 内：`mpr::Delete 0xc5bb0`、`Rotate 0xc5d34`、
`Protect 0xc86fc`、`ClipStatus 0xc88bc`、`Rating 0xc8a9c`。`appFw.so` 导入这些 API
（调用点如 `0x3af38d8 bl mpr::ClipStatus`），对应回放 UI 的删除/保护/旋转/评级/剪辑操作。

⇒ **卡内容不会在插卡/加载时自动进入 EditMovie；NRT 读解析（经 EditMovie）是用户多步可达。**

## 3. UpdateNrtFile 写回卡：初步不构成 infoleak-to-card

`mpr::UpdateNrtFile`：`new[](0x200000)` → `sub_31b850`（**序列化器**）→ `Fsys_Open(a3, mode 2)` →
`Fsys_FTruncate(0)` → `Fsys_Write(v11, v5)` → `Fsys_Flush`。写入长度 `v5` 由序列化器返回（≤2MiB），
**不是**把解析缓冲原样落盘。未核完：`a3` 目标文件名来源、序列化器是否可能输出未初始化字节（`sub_31b850` 未审）——
按 candidate-negative 记账，不宣称安全。

## 4. _TransferStillFile（部分）

`mpr::file::_TransferStillFile 0x12d210`（180B）、`TransferStillFile 0x12ddc0`（548B）已定位；
`_TransferStillFile` 无 PLT JUMP_SLOT，上层 sequence/UI 调用者与 `recordInfo+0xd1` 路径来源**未闭合**。
其下游 `stillplay::_read_data 0xeddac` 已在第一轮审计（JPEG/ARW/HEIF 解析面结论沿用）。

## 5. 与 root 结论的关系

本轮未新增写原语；EditMovie 链把已审的 NRT/still 解析面以"用户多步"方式复用，
自动触发面仍以第三轮 NRT 报告的 repair 链为准（无写原语）。

## 6. 证据

`work/globdat_refs.py`（GLOB_DAT 引用扫描）、`work/xref.py`、`work/edit_dis.txt`、`work/edit.c`（EditMovie 反编译）、`work/full.dis`（全库反汇编 35MB）。
