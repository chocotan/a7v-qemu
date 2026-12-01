# libexpat 1.6.11（banner `expat_2.2.9`）补丁状态二进制差分

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libexpat.so.1.6.11`
  （157,760 字节，AArch64 DYN，导出 `XML_ExpatVersion` = `expat_2.2.9`）。
- 方式：把上游补丁引入的**判定指令序列**在固件二进制里定位并核对；参考构建用于对照函数边界（FDE 290 个函数）。
- 子代理给出结论，主会话对下表标注 ✔ 的项做了独立反汇编复核。

## 0. 结论

**M5 的 expat 虽报 2.2.9，但绝大多数相关 CVE 已回补；唯一未回补的是 CVE-2023-52425（O(n²) 重解析），只构成 CPU DoS，不构成内存写。**

因此：**Expat 不是当前 root 链的可行入口**（在本轮已核查的 XMP / MEDIAPRO 路径上）。

## 1. 逐 CVE 判定

| CVE | 判定 | 关键证据（VA） | 复核 |
|---|---|---|---|
| 2022-25235 名称起始字符缺 `IS_INVALID_CHAR` | **已回补** | `0x135b0 ldr x2,[x21,#440]`（vtable+0x1b8 = isInvalid2）→ `blr` → `0x135c0 cbnz w0,<invalid>`；随后 `0x135c4 ldr x2,[x21,#416]`（+0x1a0 = isNmstrt2）→ `blr`。即 `IS_INVALID_CHAR \|\| !IS_NMSTRT_CHAR`。`0x133c8/0x133dc` 为 3 字节版同形 | ✔ |
| 2022-25236 命名空间前缀校验 | **已回补** | `addBinding 0x4398`：`0x4480/0x4484` 取 `m_ns`/`m_namespaceSeparator`，命中进入 `0x44ec–0x4554` 的 `is_rfc3986_uri_char` 位掩码校验；失败 `w19=2`（XML_ERROR_SYNTAX） | 子代理 |
| 2022-25313 `storeRawNames` 整数溢出 | **已回补（等效）** | 全库 290 函数无自递归（原 `build_node` 必自递归）；`doProlog 0x8944 umaddl x0,w3,#0x20,x2` + `0x8960 add x13,x0,x13,lsl#5`（destLimit）+ `0x8964 cmp/b.hs`，为 2.4.5 迭代版内联 | 子代理 |
| 2022-25314 `copyString` 整数溢出 | **已回补** | `copyString 0x6c08`：长度计数用 64 位 `x3`（`0x6c2c add x3,x3,#1`），`0x6c38 add x20,x2,#2` 后 64 位分配 | ✔ |
| 2022-23852 `XML_GetBuffer` 有符号溢出 | **已回补** | `0xc6cc mov w4,#0x7fffffff` / `0xc6d4 sub w4,w4,w1` / `0xc6d8 cmp w21,w4` / `0xc6dc b.gt <error>` = `keep > INT_MAX - neededSize` | ✔ |
| 2022-40674 / 2022-43680 DTD 早销毁 | **已回补** | `0xba60 cbz x22,0xba68` / `0xba64 str xzr,[x19,#672]`（`m_dtd`）→ 再 `bl XML_ParserFree 0xb580`；`0xb870 str x22,[x19,#672]` 佐证偏移 672 | ✔ |
| 2024-45490 `XML_ParseBuffer` 负长度 | **已回补** | `XML_ParseBuffer 0xc4bc tbnz w1,#31 → 0xc56c`（拒绝）。注意：`XML_Parse 0xc8f0` 的负长度检查是 2.2.9 原生行为，不是补丁点 | ✔ |
| 2024-45491 `dtdCopy` `int` 截断 | **不适用** | LP64 下 `nDefaultAtts*sizeof` 为 64 位；上游补丁在 `#if UINT_MAX >= SIZE_MAX` 下，aarch64 编译期消除 | 子代理 |
| 2024-45492 `build_model` `int allocsize` | **不适用** | `0x8944 umaddl` 为 64 位乘加，无 32 位截断 | 子代理 |
| 2023-52425 重解析 O(n²) | **未回补** | `XML_Parse 0xc958 ldr x4,[x19,#528]` → `0xc968 blr x4` **直接调 m_processor**；`0xc998 ldr x4,[x0,#96]` → `0xc9a0 blr x4`。无 `callProcessor` 包装、无 `have_now >= 2*had_before`、无 `XML_SetReparseDeferralEnabled` 导出 | ✔ |

## 2. 可达性（决定“未回补”是否有意义）

固件里导入的 Expat API：

| 库 | 导入 |
|---|---|
| `libmpr.so` | `XML_ParserCreate/Parse/ParserFree/SetUserData/SetElementHandler/SetCharacterDataHandler/GetCurrentByteIndex/GetCurrentByteCount/GetErrorCode/StopParser` |
| `libmintx.so` | 上述 + `XML_ParserReset/SetDefaultHandler` |

**两者都没有** `XML_SetParamEntityParsing`、`XML_SetExternalEntityRefHandler`、`XML_SetEntityDeclHandler`、`XML_SetDoctypeDeclHandler`。
Expat 默认 `XML_PARAM_ENTITY_PARSING_NEVER`，因此：

- DTD / 外部实体 / 内部实体声明相关路径（25313、40674、43680、45491、45492）在**卡上 XML 路径不可达**；
- 实际暴露面只有 **核心分词（25235/25236）** 与 **属性存储（25314）** —— 三条都已回补；
- **52425 可达且未回补**，但后果是解析长实体时 CPU 时间放大（O(n²)），属 DoS，无内存破坏。

## 3. 与 root 结论的关系

- 没有可利用的写原语来自 Expat；
- 52425 可用于让 AP 进程长时间占用 CPU（配合卡上 `MEDIAPRO.XML` 自动解析，可做无交互 DoS）；
- 若后续发现 Expat 之外的写原语，Expat 仍可作为“解析期间可控堆布局/时序”的辅助，但不是入口。

## 4. 未决

- `25313` 的迭代栈写入点（`0x8978–0x8dcc`）未逐指令复核栈/数据区不重叠；
- 参考构建用本机 GCC（非固件原编译器），判定依赖**结构特征**而非逐字节等价；
- 未审 `libmintx` UPnP 路径的 SOAP 处理（不在本任务“SD 卡”范围）；
- 未做运行时 fuzz。

## 5. 复现

```bash
cd final/a7m5-qemu/runtime/original-usr/lib
aarch64-linux-gnu-objdump -d --start-address=0xc6c0 --stop-address=0xc6e0 libexpat.so.1.6.11   # 23852
aarch64-linux-gnu-objdump -d --start-address=0x135b0 --stop-address=0x135d8 libexpat.so.1.6.11  # 25235
aarch64-linux-gnu-objdump -d --start-address=0xba60  --stop-address=0xba70  libexpat.so.1.6.11  # 40674/43680
aarch64-linux-gnu-objdump -d --start-address=0xc950  --stop-address=0xc9a8  libexpat.so.1.6.11  # 52425 未回补
LC_ALL=C readelf -sW --dyn-syms libmpr.so | grep -o 'XML_[A-Za-z]*' | sort -u                     # 导入面
```

证据目录：`evidence/libexpat-1.6.11.dis.txt`、`exports.txt`、`ref-2.2.9.dis.txt`、`work/`（参考构建与 `arm.py`/`fdes.py`/`match.py`）。
