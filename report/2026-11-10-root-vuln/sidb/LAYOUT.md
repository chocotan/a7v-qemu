# SIDB 写原语运行时布局测量（M1/M2/M3）

- 依据：12 个既有 4 GiB guest RAM 保全样本（`final/a7m5-qemu/runtime/tmp/pytest-*/test_failure_ram_short_save_no0/`），
  **未启动任何新 VM**；离线页表读回（`evidence/exploit/recover-root-batch.py`）+
  五重校验（ELF header、`.rodata` magic、`.text`、`GOT[0x4275e0]==base+0x506040`、`g_macAddr`）。
- 工具：`evidence/exploit/layout_batch.py`（基址+gp_db/gp_onmem/g_dbStatus+delta）、
  `slotmap.py`（msidconv/paramBoard 转储）；原始输出 `work-layout/{roots-all,layout-all,slotmap}.json`。
- 本文件由主会话按子代理结论落盘（子代理到回合上限）。

## M1：delta 判定 = (b) 近恒定 + 约 40 MiB 离散方差

| 项 | 值 |
|---|---|
| 样本数 | 12/15 恢复出 pgd（另 3 个 owner/PC/指纹断言失败；2 个 RAM 文件已不存在） |
| **主簇** | **10/12 样本 `delta = 0x61de8000`（1.53 GiB）**，含 gp_db[1]=0x7f6e893000 与 0x7f6e895000 两簇 |
| 离群 | 0x612e3000（065839）、0x63aee000（131601）各 1 例 |
| 极差 | 0x280c000 ≈ **40.0 MiB** |
| 方向 | 全部向上（libmpr 在 gp_db[1] 之上），`.got.plt`（+0x428fe8）**恒在 4 GiB 窗口内** |
| sidb 内部 | `gp_onmem[1] = gp_db[1] − 0x3bff0` 12/12 恒定 ⇒ 方差全部来自 libmpr 装载位置（ld.so/ASLR） |
| 伪槽 | `gp_db[0]=malloc(0x17d00)`（非页对齐）距 libmpr ≈170 GiB，永远不可达 |

**含义**：单次写需要 `recsize×idx` 精确等于目标偏移；40 MiB 方差 ⇒ 不能纯预计算。
~83% 样本命中同一 delta ⇒ 退化为"崩一次（SIGSEGV=DoS）重启再试"的重复攻击；
要稳定命中需 infoleak 或找到 delta 与可观测量的相关因素（未做）。

## M2：卡恒为 `gp_db[1]` —— 不是阻塞项

- `gp_db` 索引 = `sidb::g_msidconv` 表下标：`sidb::Init` 按 `initParam+0xc` 列表顺序填充，
  `g_pseudoMediaId`（0x7f4d0001）固定占 index 0（其池为 `malloc(0x17d00)` 伪池）；真实媒体经
  `GetSlotID(mediaId)` 懒分配 → **单卡（无论物理 slot1/slot2）恒为 index 1**（10 MiB 页对齐池）。
- 动态佐证（12/12 一致）：`sidb::g_msidconv = {0:'_'/0x7f4d0001, 1:/0x7f4d0002, 2:/0xffff, 3:自由}`，
  `gp_db=[堆小块, 0x7f6e..10MiB, 0,0,0]`。
- 双卡时第二卡用 index 2（delta 无样本，未验证；单卡场景已闭合）。

## M3：crafted DB → 写 的逐跳通过条件（前十跳指令级闭合）

1. `GetRootSet(1,&mediaId,5,0,1,0,set)==0` — 位图/分块校验和自洽（可离线构造）；
2. 每条记录 `Select(0xffffffff,id,recInfo,0)==0` — `payloadsize` 处 `sum mod 5` 自洽；
3. `recordInfo+0x722 != 0` ⟸ 记录字节 `rec[6] bit3`（`0xd879c`）；
4. **`mpr::GetRecordInfo==0` ⟸ `GetRecordInfoFromMp4(recInfo+0xd1)` 且 `GetRecordInfoFromNrtMeta` 均成功
   ⇒ 记录路径必须指向卡上一份真实、可解析的 MP4（含 NRT meta）——纯 DB 无法自足（关键阻塞点）**；
5. `recInfo+0x2de != 0` ⟹ `stillplay::getRecordInfo` 也须成功（否则转 `sidb::Delete`）；
6. `recInfo+0x71c==1`（类型 2）⟹ `sub_187830(mediaId, u16@recInfo+0x1a)` 须成功；
7. `sidb::Update(0xffffffff,recInfo,0,1)==0` → `ConvRecordInfo2RecordStructure`
   → `0x210c90/0x210cb0/0x210cd0/0x210ed0` 四处 `sub_1f2a78`
   →（SearchStringRecord 失败时）`CreateStringRecord` = **148 B 无掩码写到 `gp_db[1]+0x10000+(u32)(idx×recsize)`**。

第 4 跳的媒体文件要求不高：任何一台本机录制的合法 MP4 即可（不是要恶意媒体文件，只要"存在且能解析"）。

## 武器化剩余缺口（诚实边界）

- **写内容约束**：`strncpy` 写"路径字符串"（去盘符后 ≤148B，内容=媒体文件名/路径字节）。
  NUL 终止 ⇒ 内容不能含 0x00；FAT 文件名还排除 `/`、`:`。
  ⇒ 不能直接把完整 AArch64 用户指针（高两字节为 0）作为内容写入；
  但**部分覆盖**可行：字符串长度 L 时，目标处字节 [0..L-1]=内容、[L]=NUL、[L+1..]保持旧值——
  例如 L=6 可写满低 6 字节（byte6=NUL、byte7=旧值 0x00）得到完整 canonical 指针；
  L=2/3 可做同 16 MiB 窗口内的低字节重定向。**具体可用的重定向目标（哪个 GOT 槽/旧值可利用）未分析。**
- **地址知识**：无 infoleak 时不知 libmpr 绝对基址；已知量只有 delta（M1，83% 稳定）。
  需要证明"存在一个 GOT 槽，其旧值与可写值组合后指向有用代码"，否则武器化不成立。
- **失败模式**：偏移落在未映射页 ⇒ 第一条 `strb` 即 SIGSEGV（进程崩溃=DoS，无更坏后果）。

## 与总判定的挂钩

第四轮 FINDINGS 的 blocker（"越界偏移即踩未映射页；读写在同一公式"）已被**双重推翻**：
1. 写走 `CreateStringRecord` 的**新 FindNextIndex 槽**，与目标处是否存在合法记录解耦；
2. 实测几何：卡槽池 → libmpr `.got.plt` 仅 1.53 GiB，恒在 32 位回绕窗口内。

⇒ **SIDB 路径升级为：插卡自动触发 + 任意偏移（窗口内）+ 内容文件名可控的堆写原语；
距离 root 还差"写什么值到哪个槽"的武器化论证（见上）。**
