# SIDB→GOT→system 关闭结论对抗性重审报告 (2026-11-18)

审查员: 独立逆向工程安全审查 (GLM, work-review2 第二轮)
对象结论: v21/v21.1/v21.2 的 "SIDB 写原语受 read-before-write 结构保护, GOT 覆写不可达, ~95% 置信关闭"
目标库: `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
SHA256: `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` (本轮复核一致)

## 方法与工具

- python3 + capstone 5.0.7 (`PYTHONPATH=/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps`),
  脚本: `scripts/mprlib.py` (ELF/PLT/GOT 解析), `n1_scan.py`, `n1_refined.py`
- `readelf -lSW/-dW` RELRO/BIND_NOW 核查
- 全部结论基于本轮亲自反汇编, 未沿用证据包文字; 历史文档 (FINDINGS/LAYOUT/DEVLOG) 仅用于定位实验观测
- 只读诊断; 未运行 VM/真机, 未改任何文件

---

## 一、新反证 N1–N5 逐条裁定

### N1. 池是固定 10MiB, 无扩张代码 — **确认 (指令级)**

`sidb::Init @ 0x1f3a9c` 槽循环内 (0x1f3cdc–0x1f3dcc, 最多 5 槽):

```asm
0x1f3d1c  cmp  w22, #3            ; 槽号 >3 (即第 5 槽) 走大池
0x1f3d84  mov  w0, #-1            ; (槽>3 分支)
0x1f3d30  cmp  w1, w0             ; 全局机型 id vs -1
0x1f3d34  b.ne 0x1f3d8c           ; 机型≠-1 → posix_memalign 大池
0x1f3d8c  mov  x0, x27            ; &pool_ptr
0x1f3d90  mov  x2, #0xa00000      ; ★ 10 MiB 硬编码立即数
0x1f3d94  mov  x1, #0x1000        ; 4K 对齐
0x1f3d98  bl   posix_memalign
```

本轮全库扫描 (capstone 线性反汇编 [0x8c840, 0x40e6e8) 全部 BL, 按 .rela.plt 建 PLT 符号映射, 2406 个 PLT 桩):

- **posix_memalign 全库唯一调用点 = 0x1f3d98** (sidb::Init 大池)。
- sidb 区域 [0x1e9000, 0x223000) 内全部分配调用仅 6 处:
  `0x1e9a6c malloc / 0x1e9ad0 realloc` (sidbhash::regist 小哈希表),
  `0x1f3d3c malloc(0x17d00) / 0x1f3d70 malloc(0x3aa00) / 0x1f3d98 posix_memalign(10MiB)` (Init 的三档池),
  `0x221580 malloc(0x4000)` (flush 16KiB 暂存)。尺寸全是硬编码立即数。
- **mmap PLT(0x91040) 在 sidb 区域 0 次调用**; **mremap/brk/sbrk/mprotect 根本未导入** (PLT/未定义符号均无)。
- realloc 仅 sidbhash 一处, 与池对象无关。
- `sidb::Reallocate @ 0x1eb784` (名字疑似扩池, 已反汇编全量): 实为 `msidconv::GetSlotID + rwlock + 状态数组[idx]==3` 的状态查询, 无任何分配/池操作。
- 槽≤3 用小池 (95KiB/240KiB), 槽 4 用 10MiB 大池; Init 重入时 free 旧池后按**同样固定尺寸**重分配 (0x1f3d14/0x1f3da8), 不是增长。

**结论: 不存在任何代码路径能把池变大。v21 "池总能扩到覆盖写入" 的机制解释无代码依据。** 10/12 QEMU 样本实测单卡恒用 gp_db[1] = 10MiB 页对齐池 (LAYOUT.md M2, 与 Init 逻辑一致)。

### N2. sidb::Load 的 Fsys_Read 长度无池大小校验 — **确认 (指令级)**

`sidb::Load @ 0x20e65c`, state==2 再载入分支 (arg5 w24==0, 即 `mpr::_Load` 自动路径, FINDINGS §1.1: `0xdfc40 mov w4,#0`):

```asm
0x20e8cc  ldr  w25, [x19, #0x2c]      ; w25 = [pool+0x2c] ← DB 头部总长字段, 来自卡上文件
0x20e8d4  mov  x1, #0x10000
0x20e8dc  bl   Fsys_Seek              ; seek(fd, 0x10000, 0)
0x20e918  sub  w25, w25, #0x10, lsl #12  ; w25 -= 0x10000
0x20e91c  add  x1, x19, #0x10, lsl #12   ; buf = pool + 0x10000
0x20e920  mov  w2, w25                ; len = 文件字段, ★无与 0xa00000/池容量的任何比较
0x20e924  bl   Fsys_Read              ; read(fd, pool+0x10000, [pool+0x2c]-0x10000)
0x20e92c  cmp  x1, w25, uxtw          ; 事后要求读满
```

- 附近唯一涉及池尺寸的常量是记录分发表里 `0x20ea9c csel x26, 0x10000, 0xa00000` (区分小池/大池 DB 的**遍历**上限), 与本读长无关。
- 事后校验 (0x20ec00–0x20ec08): `ldrsw x0,[x19,#0x2c]; cmp x0,x3` 仅要求 `[0x2c]` == 累计实际读入量 —— 一致性检查而非上界, 两者都由攻击者文件控制。
- EFAULT 语义 (Q2 详述): 内核 read 对越过未映射页的用户缓冲返回已拷贝字节数 (partial) 或 -EFAULT; Fsys_Read 包装层 (libInfraFsys 0x35c1c, v22 已反汇编) 只拦 bit31(≥2GB), <2GB 长度原样下发。
- 若 `[0x2c]` > 0xa00000+0x10000: 线性溢出 10MiB 池, 溢出字节 = 卡上文件字节 (全可控), 落点是池上方**已映射内存** (同 N3 几何) → 读满成功、DB 正常载入、溢出静默驻留; 若中途遇未映射页: partial → 0x404 拒载, 但截至故障页的溢出字节已写入。
- 触发条件注记: 该无界读在 state==2 (DB 已打开) 的再载入分支; 首开分支 (0x20eb48) 读长钳在池容量。state==2 是否在插卡自动流中出现需运行时确认——但 v10 系列真机实验已实证写原语经自动路径触发, 说明 Load 自动分支可达。

### N3. read-before-write 只防未映射目标, 不防 libmpr 自身 — **确认 (指令级 + 几何)**

`CreateStringRecord @ 0x1f2248` 写路径 (本轮逐条核对):

```asm
0x1f23c0  ldr  w0, [x25, #0x30]     ; R = recsize ← 文件
0x1f23c4  add  x1, x25, #0x10, lsl #12  ; x1 = pool + 0x10000
0x1f23d0  mul  w0, w24, w0          ; (u32)(idx*R), w 写入自动零扩展
0x1f23d4  add  x27, x0, x1          ; rec = pool + 0x10000 + (u32)idx*R
0x1f23d8  ldrb w2, [x0, x1]         ; ★先读 rec+0 (read-before-write)
0x1f23e0  strb w2, [x0, x1]         ; 写类型字节
0x1f23f0  add  x26, x27, x26
0x1f23f8  add  x0, x27, #0xa
0x1f23fc  bl   __strncpy_chk        ; 写 rec+0xa..rec+0xa+len, len≤0x94
0x1f2408  strb wzr, [x26, #0xa]     ; NUL at rec+0xa+len
0x1f2414  strh w0, [x27, #8]        ; flags at rec+8
```

- 零扩展支柱成立: `mul w0` 结果零扩展, 偏移 ∈ [0, 4GiB), 不能为负 —— 但这**不构成关闭**: M1 实测 (12 QEMU RAM 样本, 五重校验) libmpr 恒在池**上方** +0x61de8000 (1.53GiB), `.got.plt` 尾 (+0x42db30) 绝对偏移 0x62215b30 < 4GiB, **整个库窗都在零扩展窗口内**。
- read-before-write 的语义: `ldrb` 仅当 rec+0 **未映射**时 SIGSEGV。libmpr 的 RW 段是已映射页 → `ldrb` 成功 → 后续 strb/strncpy/strh 全部落进 libmpr 映射。支柱 2 只排除"未映射目标", 对"库目标"无保护。
- 原关闭论证 "目标必须已映射 → 池要么已覆盖要么 READ 先崩" 的隐含前提是"池上方无已映射页"——该前提被 M1 (libmpr 在 +1.53GiB)、v21 自己的 flush 观测 (500MiB 处 OOB 读回成功, 见 N5) 双重否定。
- `CreateArrayBinaryRecord @ 0x1f2dcc` 同构: 0x1f3068 `ldrb` 先读, 0x1f3070 `strb`, 0x1f2f30 `memcpy` 写 —— 同样只防未映射。

### N4. FindNextIndex 位图延伸 + idx×R 命中 GOT 的算术 — **确认 (指令级 + 精确复算)**

`FindNextIndex @ 0x1e9cd0` (本轮独立反汇编, 与证据包一致):

```asm
0x1e9cd0  ldr  w4, [x0, #0x44]     ; count ← 文件, 无上界
0x1e9cf8  add  w2, w9, w3          ; word = (hint>>6 + i) mod ceil(count/64)
0x1e9d04  add  x5, x5, #0x800
0x1e9d08  ldr  x8, [x0, x5, lsl #3]; 位图字 = pool + 0x4000 + 8*word ← 超出 0x10000 头部即记录区
0x1e9d3c  udiv w0, w2, w4          ; 返回 = bitpos / count
0x1e9d40  msub w0, w0, w4, w2      ; idx = bitpos % count ∈ [0, count)
```

- 位图字下标由 count 决定 (count/8 字节跨度), count 是文件字段无上界 → 大 count 时位图**必然延伸进记录区**; 记录区 = 文件字节 (见 Q4) → "位图自由位"可由攻击者在任意 word 植入, FindNextIndex 返回值完全可控。
- 精确复算 (本轮脚本 `n4` 运算, delta=0x61de8000, R=64, 写窗 = rec+[0, 0xa+len+1], len≤0x94):

  | GOT 槽 | 绝对偏移 | idx (×R=64) | rec 偏移 | 距槽 |
  |---|---|---|---|---|
  | .got.plt 起点 0x428fe8 | 0x62210fe8 | 25,722,943 | 0x62210fc0 | **40 B** |
  | **system@got 0x42C368** | 0x62214368 | 25,723,149 | 0x62214340 | **40 B** |
  | strnlen@got 0x42D4B0 | 0x622154b0 | 25,723,218 | 0x62215480 | 48 B |
  | .got.plt 尾 0x42db28 | 0x62215b28 | 25,723,244 | 0x62215b00 | 40 B |

  全部 ≤ 0x94+0xa 窗口; 需 count > idx (≈25.7M) → 位图跨度 = count/8 ≈ 3.2MiB (0x315021) + 0x4000 **< 10MiB 池** ✓; idx×64 = 0x62214340 < 2^32 **无回绕** ✓; SetBitmap(idx) 写 pool+0x4000+(idx>>6)*8 = pool+0x314FB0, 落在伪造位图区内 ✓。hint=[pool+0x7c44] (文件) 控制扫描起点。
- EVIDENCE.md 示例数字 (idx=25741588, 差 40) 与本轮复算同向, 本轮给出的是对每个具体 GOT 槽的精确命中解。

### N5. 原实验解释矛盾 ("池扩张" vs 无扩张代码) — **确认矛盾成立, 并给出新解释 (flush 越界读回)**

v21 关闭的机制支柱 "hint=16000→144.8MiB, 22111→200MiB, 55284→500MiB — 池总能扩到覆盖写入" 与 N1 (无扩张代码) 直接矛盾。本轮反汇编 flush 链找到了统一解释:

**flush 暂存/写盘函数 (含 0x221580/0x2217d8 调用点)**:

```asm
0x221568  ldr  w1, [x25, #0x20]      ; FlushInfo 的 area 索引 (由 SetFlushArea: R×idx>>14 派生)
0x22156c  cmp  x28, #0x100, lsl #12  ; area 偏移 > 4MiB ?
0x221570  lsl  w23, w1, #0xe         ; off = area << 14
0x221574  b.hi 0x221604
0x221578  ...  malloc(0x4000) ; memcpy(暂存, pool+off, len)   ; ≤4MiB: 池内暂存拷贝
0x221604  ldr  x0, [sp, #0x68]
0x221608  add  x26, x0, w23, uxtw    ; ★ >4MiB: 直接裸指针 pool+off, 无边界检查
...
0x221798  bl   Fsys_Seek             ; seek(fd, off, 0) ← 文件偏移 = 同一公式
0x2217d8  bl   Fsys_Write            ; write(fd, pool+off, len) ← 从池外内存读回写盘
```

解释链 (对 v15–v21 全部观测自洽):
1. CreateStringRecord 写 `pool+0x10000+idx×R` (idx×R 可达 144–500MiB) —— **越界写**, 落在池上方已映射的大块区域 (真机上媒体/缓冲 arena; 未映射则早已 SIGSEGV, 与"相机存活"矛盾)。
2. flush 对 >4MiB 区域**直接从 pool+off 读回**并 Fsys_Write 到**同一数值的文件偏移** —— 写与读回公式恒等, 所以攻击者标记 "MAGIC 精确落位 0x8F1B4B0" 是构造性必然, **不能**推出"该页是文件支持的池页"。
3. 文件长到 watermark = 最高已分配 area×16KiB —— 这就是 "hint→144.8/200/500MiB" 的真相: **长的是文件, 不是池**。
4. 这正是 v15.1 四模型审查提出的 **E 变体 (越界写 + flush 读回落盘)**; v21 用无代码依据的"池扩张"否定了它, 属误判。
5. v15 观测 "全跨度 flush 泄出旧会话残页 (ILCE-7M5×160/0xffff 指针簇)" 同一机制, 且构成**只读信息泄露原语**: flush 把池上方数百 MiB 内存内容落盘 → 攻击者可从落盘文件中指纹识别 libmpr 页面 → **测出真机 delta** → 第二张卡精确打 GOT。这直接填补 LAYOUT.md 承认的 "无 infoleak → 40MiB 方差" 缺口。

---

## 二、Q1–Q6 逐答

### Q1. 全库确无池扩张代码?
**是。** 见 N1: posix_memalign 全库唯一 (0x1f3d98), 尺寸硬编码 0xa00000; sidb 区 mmap 0 调用; mremap 未导入; 池对象无 realloc; Init 重入按同固定尺寸重分配。"池扩张" 不存在于代码中, v21 的观测须由 N5 的 flush 越界读回解释。

### Q2. Load 的 Fsys_Read 长度无池大小校验? EFAULT 语义下落点?
**无校验, 确认。** 真机/内核语义: read() 越过未映射页时返回已拷贝字节数 (partial, >0 时无 errno) 或 -EFAULT (一字节未拷)。攻击者可期待两种落点:
- `[0x2c]-0x10000` 使 read 终点落在**已映射**区域 (真机池上方是大片映射): 全量读满 → 0x20e92c `cmp` 通过 → DB **正常载入**, 10MiB 池之后的映射被完全可控的文件字节线性覆盖 (比记录写原语更强的原语: 任意长度、任意字节含 0x00)。
- 终点遇未映射页: partial 读 → 0x404 拒载, 但截至故障页的字节已写入, 进程存活。
- 注意 `sub w25,w25,#0x10000` 无下溢检查: `[0x2c]<0x10000` 时 w25 回绕成 ~4GB 请求 (Fsys_Read 只拦 bit31, 0xFFFF0000<2^31? 0xFFFF0000 的 bit31=1 → 会被包装层拦截; 取 0x80000000~0xFFFF00xx 附近可绕, 收益有限, 仅记录)。
- 本分支需 state==2 (DB 已开) 的再载入路径; v10 系列已实证自动路径可达写原语, 该分支可达性待运行时最终确认 (见"剩余缺口")。

### Q3. idx/R/w4/hint 有无载入时校验? R>43 说法来源?
载入时 (Load 0x20ec34–0x20ecc4) 仅有: 16B magic memcmp (常量 0x377484)、u16@0x28==1、4 段头部 CalcChecksum (sum mod 5 / mod 0xfff1, 可离线计算, FINDINGS §2 已列全表)。**recsize@0x30 / payloadsize@0x34 / 块大小@0x38/0x3c / count@0x44 / hint@0x7c44 均无范围校验**——它们只被校验和覆盖, 攻击者重算校验和即可放任意值。写路径上的真实约束只有: `__strncpy_chk` 的对象尺寸 0x94 → len≤0x94 且 `[pool+0x38]-1 ≤ 0x94`; idx<count (FindNextIndex 构造性满足)。**"R≤43 使 DB 无效" 不是代码检查**: 本轮在 sidb 区扫描 `cmp #0x2b/#43` 零命中; 它是 DEVLOG v21 表格里对某条"池内跨槽写"路径的前提推断 (该路径需小 R 而小 R 与记录布局矛盾), 对 N4 路径无约束——N4 用 R=64, 大 R 合法且被 v10 真机实验 (R=4MB+1) 实证可载入。

### Q4. 位图延伸进记录区的前提: 记录区载入后是文件字节吗?
**是 (对满 10MiB 文件)。** 载入读链: 首开 `Fsys_Read(fd, pool, 0xa00000)` (0x20eb48) + 再载入 `Fsys_Read(fd, pool+0x10000, [0x2c]-0x10000)` (0x20e924), 且 `[0x2c]` 必须 == 实际累计读入。构造 `[0x2c]=0xa00000` 的整 10MiB 文件时, pool+0x10000..0xa00000 全部 = 文件字节 → 位图延伸区 (0x10000–0x315021) 与"记录区"都是攻击者字节。若 `[0x2c]` 只给到 0x10000+ε: 记录区其余是**陈旧池内容** (上一会话残留; v21 在"崩溃带"发现旧 DB MAGIC 正是此故), 位图字=0=全空闲, FindNextIndex 从 hint 起扫返回第一个 0 位——攻击者用 hint 仍可锚定返回值, 但精确 idx 控制需要文件字节铺设, 故实战取满文件方案。

### Q5. RELRO 状态: .got.plt 可写吗?
**可写 (Partial RELRO, 惰性绑定)。** 本轮 `readelf` 核对:
- `PT_GNU_RELRO` 覆盖 [0x41ebe0, 0x429000) — 含 `.data.rel.ro`(0x41f100)、`.dynamic`、`.got`(0x426ff0–0x428fe8) → 这些只读。
- **`.got.plt` = [0x428fe8, 0x42db30), 其中仅前 0x18 字节 (3 个保留槽) 落在 RELRO 内; 全部函数槽 ≥ 0x429000 可写**。
- 动态段无 `DT_FLAGS/DT_BIND_NOW` → 惰性绑定, .got.plt 本就必须可写。
- 本轮从 .rela.plt 精确解析: `system@got=0x42c368`、`strnlen@got=0x42d4b0`、`Fsys_Read@got=0x42b138`、`memcpy@got=0x429170` 等, 全部在可写区。
- **GOT 目标有效, 无需替代目标**。次级可写目标同窗可得: `.data`(0x42db30)、`.bss`(0x4994a8, 含 gp_db 指针数组所在全局)。`.data.rel.ro` 内 vtable 已被 RELRO 保护 (正确关闭的那部分)。

### Q6. 综合裁定
见下节。

---

## 三、最终裁定

### 原结论四大支柱重估

| 支柱 | 原判定 | 本轮裁定 |
|---|---|---|
| 1. 零扩展限制偏移≥0 | 关闭依据 | **成立但不关闭**: 目标库窗 (+1.53GiB, GOT 尾 +1.535GiB) 恰在 [0,4GiB) 窗内, 支柱反而佐证可达 |
| 2. read-before-write | "目标必须已映射→池外必崩" | **前提为假**: libmpr 自身即池上方已映射页 (M1 10/12; flush 500MiB 越界读回成功), ldrb 通过 → 写直达 GOT |
| 3. 池自扩张覆盖写入 | v21 核心机制 | **推翻 (N1)**: 无任何扩张代码; 观测由 flush 越界读回解释 (N5), 且该机制本身就是 infoleak 原语 |
| 4. 几何 (M1 delta) | 佐证关闭 | **佐证可达**: delta 近恒定 (10/12 同值), GOT 恒在 4GiB 窗内 |

### 裁定: **推翻原"95% 关闭"结论**

- SIDB→GOT→system 链**未关闭**, 且比 v21 认知的状态显著前移:
  - 写原语真实、自动触发、偏移/内容文件可控 —— v10 系列真机实验已实证 (落盘标记即越界写+读回的签名);
  - GOT.PLT 全函数槽可写 (Q5), 命中算术精确成立 (N4: system@got 差 40B);
  - v21 依赖的"物理上不可能"论证 (池封闭/扩张) 无代码依据, 已被 N1+N5 否定;
  - 原承认的 "无 infoleak" 缺口被 flush 越界读回填补 (可测真机 delta)。
- 新置信度 (本轮赋值):
  - **"QEMU 几何下越界写到 .got.plt 页可达": ~85%** (机制全指令级闭合 + M1 实测几何; 扣 M3 链第 4 跳需卡上真实可解析 MP4、delta 离散 2/12);
  - **"真机几何可达 GOT 窗": ~55–65%** (池上方 ≥500MiB 已映射被 flush 实证; v3/v10 挂死事件与"命中库区随机页"签名一致; 但真机 pool→libmpr delta 未直接测量);
  - **"完整 root (GOT 值锻造→控制流)": ~30–40%** (剩余: 写内容=路径字符串字节集约束下的可用指针锻造——L=6 部分覆盖+隐式 NUL+byte7 原值 0x00 可成完整 canonical 指针, 需找到字节集兼容的 GOT 槽/目标对; strh@rec+8 与 NUL 落点的共污染)。
- 对原结论的修正表述: "未证明不可能" → 应为 "**未关闭; 机制链闭合, 武器化剩内容锻造与真机几何两缺口**"。

### 决定性下一步 (供后续验证)

1. **真机 delta 测量**: 利用 flush 越界读回 (N5) 构造只读探测卡——落盘文件扫 libmpr `.rodata` 指纹 (如 magic 常量 0x377484 处 16B) → 得真机 delta 分布, 直接判定 QEMU 几何是否迁移。
2. **GOT 槽/值对枚举**: 在 0x429000–0x42db30 全部 2406 槽 × 惰性绑定旧值 (PLT 桩尾地址, 可静态算) 中, 枚举"6 可写字节 (exFAT 文件名字节集) + 00 + 原byte7"能指向的下一跳 (如 strnlen→相邻 PLT 桩、system 调用点可达性)。
3. N2 无界读的 state==2 分支触发条件运行时确认 (QEMU 下 gdb 断 0x20e8cc 观察 insert 流)。

### 风险与边界诚实声明

- 本轮为纯静态 + 历史观测复核, 未运行任何动态实验; 真机几何、state==2 可达性、内容锻造三缺口未闭合, "推翻关闭"≠"已武器化"。
- M1 几何来自 QEMU 样本; 真机差异 (mmap 布局、glibc 阈值动态调整) 可能改变 delta 但不改变"池上方存在已映射库/缓冲"的结构性事实。
- vtable/.got 已被 RELRO 正确保护的部分维持原判 (仅 .got.plt 面重新打开)。

---

## 附: 本轮产出与清理

- 产出: 本报告 + `scripts/mprlib.py`、`scripts/n1_scan.py`、`scripts/n1_refined.py` (共 ~12KB, 留作复现工具)。
- 全程只读诊断 (目标库未修改), 按约定**未执行回收**; 无 /tmp 材料, 无后台进程。
