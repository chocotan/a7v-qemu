# A7M5 卡上配置/资源文件解析面只读审计（主会话依据子代理证据整理）

- 目标：`final/a7m5-qemu/runtime/original-usr/`（appFw.so 为主）
- 方式：只读静态（字符串→ADRP xref→函数→kuna 反编译流水线）；子代理到回合上限未落 FINDINGS，
  本文件由主会话按其结论与 `work/`（`adrp_xref.py`、`calls.py`、`bounds.py`、`fninfo.py`、
  `functions.json`（356,256 函数边界）、`dec/*.c`）整理。未运行 VM/真机。

## 0. 结论

**卡上配置/资源文件读取点全部有界，无写原语；且除 MEDIAPRO.XML 外均需用户菜单操作，非插卡自动。**

| 卡上路径 | 解析函数 | 触发 | 边界检查 | 写原语 |
|---|---|---|---|---|
| `<drv>:/PRIVATE/M4ROOT/GENERAL/LUT/<名>`、`/Sony/PRO/LUT`（.cube 文本） | `0x358c7c4`（`LUT_3D_SIZE`/`sscanf %lf`） | 选 LUT 后读（用户菜单） | size 必须 17/33；`size³` 先判后写；分量 clamp | 无 |
| 同上 `.LUT` 二进制 | `0x358d258`→`0x358bafc` | 同上 | lutNo ≤0x31；fread 固定 0xbc00/0xc000 | 无 |
| `<drv>:/Private/Sony/PRO/GRIDLINE/*.*` | `0x2b9aa20`（仅枚举目录名） | 构图辅助列表 | `0x3b<count`；名 ≤63 且拒 `/ \ :` | 无 |
| `…/GRIDLINE/GRIDLINE.DAT` | `0x2b9b0dc`(写)/`0x2b9b2c0`(stat)/`0x2b9b218`(读) | — | 内容不被解析 | 无 |
| `<drv>:/[PRIVATE]/SONY/PRO/SCENE/*.SCN` | `0x33eb0dc`（仅枚举名字+元数据） | 场景列表 | 同上固定槽位 | 无 |
| `…/SONY/SETTING/<x>/CAMSET|FTPSET/<名>.DAT`、`…/PRO/CAMERA/<model>/<名>.ALL/.USRF` | `0x3513994`/`0x3504fec` → `0x33e8584`(读,上限 0x40000) → `0x34a1f40`（通用 TLV 落地器） | 菜单「载入设置」 | 头 0x3c/0x2c；每条 elem_size ≤ descriptor `+0x30`、elem_count 被 `+0x2c` 钳制、步长 `+0x50` | 无 |

## 1. 最强 finding（仍非 root）

`0x358c338` LUT 行读取器：`memset(a1,0,0x100)` 后 `memcpy(a1,src,0x100)`，256B 缓冲**无 NUL**，
后续 `sscanf("%lf %lf %lf")` 越过缓冲继续扫描栈（上界即 canary）。后果：**栈 OOB 读 / 解析错误 / DoS**；
数值被 clamp，无回显通道。另 `0x358c338` 末行 `v7+1` 有 1 字节越界读。

## 2. 反误判（重要否证）

`0x3513994` 表面看"1032B 缓冲读 256KiB"，实际反汇编为 `sub sp,sp,#0x10000`×4，缓冲真实跨度
`sp+0x148..sp+0x40150` = 0x40008B，读上限 0x40000——**尺寸正确，非溢出**。

## 3. 可达性总评

- `.cube`/`.ALL`/`.USRF`/设置导入：**用户菜单多步**，非插卡自动；
- GRIDLINE/SCENE：仅自动枚举**目录名**（有界），内容不自动解析；
- appFw 侧媒体加载即解析的卡入口只有 `M4ROOT/MEDIAPRO.XML`（已由 `../mediapro/` 覆盖：无写原语）。

## 4. 未决

- `0x34a1f40` 的 1,590 条 descriptor 声明尺寸未逐条与真实全局对象比对（单条写错即真溢出；本轮只验证机制边界）；
- `camera_setting_file::*` 的 `ds_parser` 执行体未逐条审计。

## 5. 证据

`work/`：`adrp_xref.py`（ADRP+ADD/LDR xref 扫描）、`calls.py`、`bounds.py`、`fninfo.py`、`functions.json`、
`xref-*.json`、`dec/*.c`（逐函数反编译）。
