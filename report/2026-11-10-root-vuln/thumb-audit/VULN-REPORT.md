# Sony A7M5 (ILCE-7M5) XavcsMovieReader 环形缓冲区堆溢出漏洞报告

## 摘要

在 Sony A7M5 相机固件 (35020_04.2026041302) 的媒体处理库 libmpr.so 中发现一个可利用的堆缓冲区溢出漏洞。攻击者可通过在 SD 卡上放置特制 MP4 视频文件并在相机回放界面点击播放来触发，导致 root 权限的媒体进程发生堆溢出，写入完全受攻击者控制的数据。该漏洞由 `XavcsMovieReader::_read_stream_from_file` 函数将文件声明的采样大小直接用作环形缓冲区写入长度而未与缓冲区容量比较导致。

**严重性**: 高 (root 进程代码执行潜力)
**攻击向量**: 本地 (SD 卡) + 一次用户交互 (播放视频)

> **勘误（2026-11-26，以[复核专题](../../2026-11-26-ringbuf-mmap-recheck/README.md)为准）**
> 本文的缺陷定位（`_read_stream_from_file` 不比较环容量）成立，但以下内容已被推翻：
> - "无任何容量钳制" 不准确：`stsz` 解析器 `0x2a2a58` 限制 `sample_size < 16 MB`；
> - "溢出大小最多 ~4GB" 错，应为 12–15 MB；"溢出阈值 `sample_size > ring`" 错，主阈值是 `> 2×ring − wptr_off`；
> - "溢出分两阶段，阶段 1 即使文件很小也越界" 需修正：seg0 的 `memset` 在界内，越界的 `memset` 与 `Fsys_Read` 都在 seg1；
> - §2.3 "RingBuffer 大小待确定 (典型 256KB-1MB)"：确认为 2 MB，独立 `mmap`；§2.4 "覆盖相邻 C++ 对象 vtable / 堆喷射" 不成立；
> - 定级改为 "已确认堆越界写，可利用性待定"。
**影响的库**: libmpr.so (SHA256: 23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a)

---

## 1. 漏洞描述

### 1.1 受影响组件

`XavcsMovieReader` 类是 Sony 相机用于读取 XAVC S 格式 MP4 视频文件的核心组件。在视频播放或缩略图提取过程中，该类从 MP4 文件的 `stsz` box 读取每个采样(sample)的大小，然后将采样数据从文件读入预分配的环形缓冲区(RingBuffer)。

### 1.2 漏洞机制

MP4 文件的 `stsz` (Sample Size) box 包含 `sample_size` 字段（32 位大端整数），声明每个采样的字节大小。该值从文件读出后经过以下链路到达 `Fsys_Read` 系统调用，**全程无任何容量钳制**：

```
stsz box → sample_size (32-bit, 攻击者完全控制)
  ↓ [1] sub_2a2970 (stsz 解析器): rev w2 (大端→小端), 无钳制
  ↓ [2] track node tn+0x110: 原值存储, 无钳制
  ↓ [3] sub_297468 (采样服务): 仅钳制 count/index, 不钳制单个 size
  ↓ [4] VideoSampleInfo: 原值传递
  ↓ [5] 请求队列 entry[+8]: 原值存储
  ↓ [6] _read_stream_data: ldr w3, [entry, #8], 仅检查 !=0, 无钳制
  ↓ [7] _read_stream_from_file(param_4 = w3):
       w20 = round_up_512(param_4 + offset_in_block)  // 仅对齐取整, 更大!
  ↓ [8] RingBuffer::ConvertToBaseList: 分割为环内段, 不拒绝超额
  ↓ [9] Fsys_Read(file, ring_write_ptr, w20) ← 无容量比较!
  → ★ 堆溢出
```

### 1.3 溢出的两个阶段

**阶段 1 — memset 越界（零字节写入）**:
当请求长度超过环形缓冲区剩余空间时，`ConvertToBaseList` 将请求分割为两段。第二段的 `memset(base, 0, seg_len)` 使用回绕计算出的长度，该长度未经验证，**即使文件不包含任何数据也会越界写入零字节**。

**阶段 2 — Fsys_Read 越界（可控数据写入）**:
`Fsys_Read(file, base, remaining)` 从环形缓冲区起始地址写入文件内容。当声明大小超过约 2× 缓冲区容量时，写入越过缓冲区末尾，**溢出内容为 MP4 mdat 段的原始字节，完全受攻击者控制**。

---

## 2. 技术细节

### 2.1 关键代码位置 (libmpr.so 虚拟地址)

| 组件 | 地址 | 说明 |
|---|---|---|
| stsz 解析器 | 0x2a2970 | 读取 stsz box, sample_size 无钳制 |
| 采样大小服务 | 0x297468 | 索引钳制但大小不钳制 |
| 请求队列消费 | 0x15a4b0 (_read_stream_data) | ldr w3,[entry,#8] 无钳制 |
| **溢出函数** | **0x152e10** (_read_stream_from_file) | **param_4 无容量比较** |
| 环形缓冲区 | 0x144da0 (ConvertToBaseList) | 分割但不拒绝超额请求 |
| Fsys_Read 调用 | 0x152fd0 | 长度 = round_up_512(sample_size) |

### 2.2 触发条件

1. 构造 MP4 文件，包含:
   - 合法的 `moov/trak/mdia/minf/stbl` 结构
   - `stsz` box: `version=0`, `sample_size = 环形缓冲区容量的 2-4 倍`
   - `mdat` 段包含足够字节数的攻击者控制数据
2. 将文件放入 SD 卡，插入相机
3. 在回放界面播放该视频（一次点击）

### 2.3 溢出参数

- 环形缓冲区大小: 待确定 (典型值 256KB-1MB)
- 建议声明的 sample_size: 4× 缓冲区大小（避开 32 位对齐回绕）
- 溢出量: sample_size - 2×缓冲区大小
- 溢出内容: MP4 mdat 段原始字节（100% 攻击者控制）
- 需要的实际文件大小: ≥ sample_size 字节

### 2.4 利用路径

```
堆溢出 (root 进程)
  → 覆盖相邻 C++ 对象的 vtable 指针
  → 引擎调用虚方法时跳转到攻击者控制的地址
  → ROP chain: 设置 x0 = 命令串地址 → 跳转 system@PLT
  → root 命令执行
```

利用优势:
- 无 ASLR (库地址跨启动可预测)
- 无 seccomp/SELinux
- 无堆 canary (堆无 canary)
- 溢出大小和内容完全可控
- 可用 "heap spray" 式 payload 提高命中率

---

## 3. 验证状态

### 3.1 静态分析验证 — ✅ 四重确认

| 验证方 | stsz零钳制 | 队列零钳制 | Fsys_Read无容量检查 | 溢出可达 |
|---|---|---|---|---|
| GLM-5.3 | ✅ | ✅ | ✅ | ✅ |
| Grok-4.7 | ✅ | ✅ | ✅ | ✅ |
| Deepseek | ✅ | ✅ | ✅ | ✅ |
| 主会话独立验证 | ✅ | ✅ | ✅ | ✅ |

### 3.2 动态验证 — ⚠️ 未完成

- **Unicorn 仿真**: 函数执行到内部调用链深处（通过 GOT 修复 + 2027 个内部 PLT 正确解析），但在依赖完整运行时的位置停止（构造函数/vtable 初始化/线程锁）。未到达 Fsys_Read。
- **QEMU 全系统**: 测试二进制无法通过串口控制台注入（行长度限制）。
- **结论**: 动态验证需要真机测试。

### 3.3 验证中的关键发现

**GLM 补充**: 溢出分两阶段 — memset 零字节越界（无需文件内容）先于 Fsys_Read 可控数据越界。
**Grok 补充**: 溢出条件精确为 `sample_size + offset > 2×ring_size`（非简单的 >ring_size）；32 位对齐回绕使极端值（≈0xFFFFFFFF）不可靠。
**Deepseek 补充**: 触发需要播放（非插卡自动触发）；文件必须包含真实数据字节。

---

## 4. 攻击场景

### 4.1 共享 SD 卡
```
攻击者在 SD 卡放入恶意 MP4 → 受害者插卡 → 回放界面点击视频 → root 溢出
```

### 4.2 社会工程
```
"帮我看下这段视频" → 受害者在自己相机上播放 → root 溢出
```

### 4.3 出租/共用设备
```
多人在同一相机上使用不同 SD 卡 → 恶意卡触发 → root 溢出
```

---

## 5. 修复建议

### 5.1 直接修复
在 `_read_stream_from_file` 中，将 `param_4` (sample_size) 与环形缓冲区容量比较:

```c
// 修复前 (当前代码):
w20 = round_up_512(param_4 + offset);

// 修复后:
if (param_4 > ring_buffer->capacity) {
    return ERROR_SAMPLE_TOO_LARGE;
}
w20 = round_up_512(param_4 + offset);
```

### 5.2 纵深防御
1. 在 stsz 解析器中对 sample_size 设置合理上限（如 16MB）
2. 在 ConvertToBaseList 中拒绝超过缓冲区总容量的请求
3. 在 Fsys_Read 调用点验证长度不超过 BaseList 段长
4. 启用堆 canary
5. 启用 ASLR

---

## 6. 结论

| 项目 | 值 |
|---|---|
| 漏洞类型 | CWE-122: Heap-based Buffer Overflow |
| CVSS 3.1 (估计) | 7.8 (High) — AV:L/AC:L/PR:N/UI:R/S:U/C:H/I:H/A:H |
| 攻击复杂度 | 低 (构造 MP4 文件) |
| 权限要求 | 无 (SD 卡内容) |
| 用户交互 | 一次点击 (播放) |
| 影响范围 | root 进程完全控制 |
| 修复紧迫性 | 高 |

---

## 附录 A: 验证证据

### A.1 stsz 解析器零钳制 (sub_2a2970)
```asm
0x2a2a44  rev  w2, w2          ; sample_size 大端→小端
0x2a2a48  rev  w0, w0          ; version/flags
0x2a2a4c  stp  w0, w2, [sp,#88] ; 原值存储
0x2a2a58  cmp  wzr, w0, lsr #24 ; 仅检查 version==0
; ★ 无任何 cmp/csel/min 作用于 sample_size
```

### A.2 请求队列零钳制 (_read_stream_data)
```asm
0x15a674  ldr  w3, [x0, #8]    ; x3 = entry[+8] = sample_size
0x15a678  cbz  w3, skip        ; 仅检查 != 0
0x15a694  bl   _read_stream_from_file  ; x3 原值传入
; ★ ldr 到 bl 之间无任何钳制
```

### A.3 Fsys_Read 无容量检查 (_read_stream_from_file)
```asm
0x152fc8  mov  w2, w20          ; w2 = round_up_512(sample_size)
0x152fd0  bl   Fsys_Read        ; 长度 = w20, 不比较 ring capacity
; ★ 无 cmp x2, [ring, #8] 类的容量检查
```

### A.4 ConvertToBaseList 分割不拒绝 (0x144da0)
```asm
0x144dfc  cmp  w2, w20          ; remaining vs requested
0x144e00  b.hs single_seg       ; 够了 → 单段
; 不够 → 双段, 第二段长度 = requested - ring_size + offset
; ★ 第二段长度不与 ring_size 比较
```

## 附录 B: 相关文件

- 漏洞发现: thumb-audit/FINDINGS.md
- 四路验证: 三路子代理报告 (glm/grok/deepseek) + 主会话
- 分析脚本: thumb-audit/verify_ringbuf.py (unicorn 测试)
- 目标库: libmpr.so SHA256 23a1cdbc...

---

*报告日期: 2026-11-12*
*发现者: 自动化安全审计 (多模型对抗验证)*

## 附录 C: 缓冲区分配机制与堆布局分析 (2026-11-18 追加)

### C.1 RingBuffer 分配点确认 — 直接 operator new[](2MB)

辅助函数 @ **0x15b07c**（独立函数, 早前误标为 _read_stream_data+0xc14）:

```asm
0x15b0c4  mov  x0, #0x200000
0x15b0c8  bl   _Znam             ; operator new[](2MB) ← glibc malloc(2MB)
0x15b0cc  mov  w26, #0x200000
0x15b0d0  mov  x22, x0           ; ring base
0x15b0dc  bl   0x309a4c          ; 用 buffer 初始化
0x15b0ec  bl   Fsys_Stat         ; stat 文件
```

被播放主流程调用 **6 次**（0x15ba60/0x15bfb4/0x15c104/0x15d5b4/0x15d87c/0x15d9ec）。

**结论: 播放路径的环形缓冲是普通 glibc malloc(2MB)。**
- 2MB > 默认 mmap threshold (128KB) → 正常走 **mmap 独立映射**
- 例外: 若运行时 threshold 已被抬到 >2MB（大块 mmap 释放后动态调整, 上限 32MB）→ 走 brk 主堆

排除的备选:
- DMM 物理内存 (DmmMemInfo::SetMemTbl 表中虽有 0x200000 区域, 但 AllocDmmMemory 在 libmpr 内 **0 调用者**, 属编解码 carveout 子系统)
- 共享内存/跨进程代理 (0x15d3a4 的 0x31b850 三层虚函数代理是**编辑/写入**路径, 伴随 Fsys_FTruncate/Fsys_Seek, 与播放读路径无关)

### C.2 Fsys_Read 无长度上限 (libInfraFsys.so 0x35c1c)

```asm
0x35d28  tbnz w22, #0x1f, error  ; 仅拒绝 bit31 (≥2GB)
; 无其他长度检查, 全尺寸下发 0x32004 → IOQueue
```

### C.3 真机 ladder 实测结果 (2026-11-18, C0508.MP4 原地改 entry[59])

| 测试 | entry[59] | 越过环尾 | 真机现象 |
|------|-----------|---------|---------|
| 基线 | 8645 (原始) | 0 | 60 帧完美播放 |
| T1 | 0x200000 | 0 | 仅最后一帧解码错误, 无杂音 |
| T2 | 0x210000 | ~64KB* | **音频杂音 + 二次播放中途卡住** (暂停/播放恢复) |
| T3 | 0x400000 | ~2MB | 杂音反而变轻, 不卡, 相机功能正常 |
| T5 | 0x800000 | ~6MB | **瞬时报错** (无传输) |
| T4 | 0x3000000 | ~46MB | **瞬时报错** (无传输) |

*seg2 从环基址写"剩余总量", 实际越过环尾的量取决于当时写指针位置; entry[59] 起点固定 0x7869AC, 尾部 56.7MB 可读, 早期"短读"理论不成立

**动态确认**:
1. **T2 音频杂音 = 攻击者可控字节写入邻接活跃内存的实证** (T1 零溢出无杂音, +64KB 即有) — 相邻内存含音频消费路径数据 (音频环形缓冲或待解码音频)
2. **IO 层存在传输上限**: 4MB 有实际效果, 8MB+ 瞬时拒绝 → 拦截点在 4~8MB (Fsys_Read 代码层无钳制, 拦截在更底层 IOQueue/驱动)
3. 可控最大越界写入 ≈ 2~4MB, 落点为相邻数据 arena
4. 未观察到控制流影响 (无崩溃/死机/重启, T3 后功能完全正常)
5. 会话级破坏可自愈 (暂停/播放重置)

**结论**: 内存破坏原语动态实证成立; 邻接区域为数据缓冲 arena, 无指针/控制结构命中迹象; RCE 未证明, 武器化需 mmap 相邻映射枚举情报。

### C.4 Ladder 实验协议 (ringbuf_ladder.py)

| 测试 | entry[59] | 溢出量 | 观察点 |
|------|-----------|--------|--------|
| T1 | 0x200000 | 0 | 基线: 最后一帧乱画面或错误 |
| T2 | 0x210000 | 64KB | 最小溢出是否出错 |
| T3 | 0x400000 | 2MB | 中等溢出 |
| T4 | 0x3000000 | 46MB | 重复+计时 |

关键观察:
1. 报错延迟 (秒级 = SD 读取真实发生; 瞬时 = 前置校验拒绝)
2. 报错后立即播放其他片段 → 播放器进程是否存活
3. 缩略图/后续操作是否异常 (延迟性崩溃)
