# A7M5 NRT 元数据解析链只读审计（主会话依据子代理证据整理）

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
  SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
- 方式：kuna/objdump/capstone 只读静态分析；子代理到回合上限未落 FINDINGS，本文件由主会话按其证据目录（`evidence/`：`nrt_3022a0.c`、`nrt_31c3a8.dis`、`p301720.c`、`xml_backend.c`、`kv_handlers.c`、`handlers_all.c`、`map_build_308bdc.c`、`consumers.c`、`getters_count.c`、`bnrt_GetLensProfile.c`、`full.dis`、`functions.txt`、`upwalk.py`）与其结论整理落盘。未运行 VM/真机，未改固件。

## 0. 结论

**NRT 路径未发现"文件内容 → 可控写 → 控制流"的链。** 且两个关键更正：

1. **`sub_3022a0` 不是 KLV 解析器**（上一轮 mp4-xml 报告的结构判断有误）。它是三层 pimpl 的虚派发：
   `0x31c3a8 → 0x3022a0 → 0x30b700 → impl[2]->vptr[+0x3d8]`。
   NrtMetaWrapper 布局 `{vptr=0x426450, obj@+8 (0x10B, vptr=0x4257e8), +0x10, ...}`；
   obj+8 = 0x48B impl（vptr 0x425c40），impl+0x10 为当前 backend。
2. **NRT 元数据是 XML（Sony `NonRealTimeMeta` schema，字符串 0x38c031），不是 KLV**。
   真实解析入口 = `0x301720`（vtable `0x4253f0` slot `+0x3d8`）——正是上一轮标为"无 xref"的 `sub_301720`，
   它调用 `0x306b34` = expat `XML_Parse`（即第二轮 expat-diff 已判定补丁状态的同一库）。
   其余 5 个 backend 的 `+0x3d8` 全是 `0x2f1c18`（`return 3` 桩）。
   KLV 面（`KlvConverter::KlvParser 0x24d290`，71 处 xref）全在 `ExecuteSerialize_*` 写路径（相机→文件），不是读路径。

## 1. 解析器结构与边界

- `0x301720`：0x1f8B 状态机 + `.data` 静态表 `0x4970d0`（36 条 `{key, handler, offset}`）+
  `std::map` key→handler 派发（`0x30928c`）。值全部走 `std::string`/`operator new`，**无固定缓冲拷贝**。
- backend 索引 `sub_30b2a0(idx)` 的 idx 只可能取 {0,1,2,3,4}（`0x30928c`/`0x3095bc` 只写常量 1/2/3/4），
  不构成 `impl[3+idx]` 越界派发。
- 有意的边界检查存在：
  - `sub_2f3c44`：`if (0x800 <= len) return 8`；
  - `sub_2f7944`：`0x7f < a1[0xb] || 0x3f < a1[1]` → 2；
  - `bnrt::GetLensProfile 0x34da1c`：对 `char(&)[8000]` 有 `v10<=4000 && v10+v9<=0x1f40` 才 `memcpy`（正确校验）。

## 2. 可达性（重要更正：不是 dead code）

上一轮"`ParseNrtFileFromMp4` 库内 0 xref ⇒ 可能死代码"被推翻（它经 PLT 调用）：

- `ParseNrtFileFromMp4@plt 0x950c0` ← 调用点 `0xd128c` ∈ `mpr::UpdateNrtFile` ← `mpr::ClipStatusMovie 0xd1704` ←
  `mpr::EditMovie`（GLOB_DAT `0x4272f0`，线程入口）。
- 更直接的链：**介质加载期 repair 扫描自动解析 NRT**：
  `mpr::_Load 0xdf8a8` → `ProvisionalRepairM4 0xded48` → `RepairM4Inconsistencies 0xd8694` →
  `mpr::GetRecordInfo 0x110b3c` → `GetRecordInfoFromNrtMeta 0x1108d8` → `0x31c3a8`。
  即卡上含 NRT box 的 MP4 在媒体加载（无用户交互）时进入该解析器。
- `stillplay::_read_data 0xeddac`（← `file::_TransferStillFile 0x12d210`）读 `recordInfo+0xd1` 路径文件后同样进 `0x31c3a8`。

## 3. 发现清单

| ID | 地址 | 问题 | 分类 | 置信度 |
|---|---|---|---|---|
| N1 | `GetRecordInfoFromNrtMeta 0x1108d8` 内 `malloc(size)` | 无 NULL 检查且 size 无上限；大 `.NRT` → `sub_309d48(NULL, huge)` 空指针写 | **DoS（崩溃）**，非可控写 | 高 |
| N2 | `GetMovieSignatureNrtInfo 0xebb58..0xeb9b8` 一带（`nrt_info_t+0x48` 指针写 13 字节） | 该指针来自调用方结构而非文件 | 排除 | 高 |
| N3 | XML 值拷贝 | 全部 `std::string`/`new`，无固定缓冲 | 排除 | 高 |
| N4 | backend 派发索引 | 常量 0..4，无越界 | 排除 | 高 |

**canary**：`0x31c3a8/0xd1038/0xc4ac8/0xed948` 均有 `__stack_chk_fail`；未找到可覆盖栈 canary 的路径（无栈溢出可用）。

## 4. 未决

- `_TransferStillFile`/`EditMovie` 的**外部**上层触发未闭合：`appFw.so`/`libIMDB.so` 均不导入任何 NRT/KLV 符号
  （appFw 导入 75 个 `mpr::` 符号但无 NRT），外部入口未证实；但 §2 的 `_Load→ProvisionalRepairM4` 链在库内已闭合，
  卡上 MP4 的 NRT 解析可达性成立。
- Expat 本体补丁状态见 `../expat-diff/FINDINGS.md`（结论：内存破坏类 CVE 已回补，仅 52425 CPU DoS）。

## 5. 证据

`evidence/`：`nrt_3022a0.c`（pimpl 派发反编译）、`p301720.c`（XML backend）、`map_build_308bdc.c`（36 键表构建）、
`consumers.c`、`getters_count.c`、`bnrt_GetLensProfile.c`（边界检查正例）、`nrt_31c3a8.dis`、`full.dis`（全库反汇编，35MB）、
`functions.txt`、`upwalk.py`（调用链上溯脚本）。

复现：

```bash
kuna decompile <libmpr.so> 0x301720    # XML backend
kuna decompile <libmpr.so> 0x3022a0    # pimpl 派发（非 KLV）
aarch64-linux-gnu-objdump -d --start-address=0x31c3a8 --stop-address=0x31c460 <libmpr.so>
```
