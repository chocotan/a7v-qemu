# JPEG / EXIF / XMP 解析链只读安全审计（A7M5, libmpr.so）

- 审计对象：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
  - SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
  - AArch64 DYN, partial RELRO, 链接 `libexpat.so.1`（XMP）
- 方式：纯静态、只读。`kuna`（反编译/反汇编/交叉引用）+ `objdump`/自写 capstone 脚本（`evidence/mpr_analysis_helper.py`）。
- 未执行：未运行 VM/真机、未生成测试 JPEG、未修改原件、未动态调试。

## 1. 结论摘要

**未发现「JPEG 文件内容 → 可控写 → 控制流」的可用链。当前证据下该链不足以 root。**

已定性的问题全部落在 **OOB read / DoS** 一侧，或只是「校验被绕过但后果被后续代码吃掉」：

| # | 问题 | 地址 | 分类 | 置信度 |
|---|---|---|---|---|
| F1 | TIFF entry `elemsize*count` 32 位乘法回绕，负 size 使上界检查失效 | `0x33d07c` + `0x33d0fc` | 校验绕过（无写原语） | validated |
| F2 | 边界检查**只有上界没有下界**，`value < base_off` 时数据指针落到缓冲区之前 | `0x33d0a4`–`0x33d0fc` | OOB read（负方向） | validated（机制）/ candidate（可达偏移） |
| F3 | 所有 tag 取值经 `0xe9e00` 裸 32 位 load，无任何边界检查 | `0xe9e00` | OOB read 原语 | validated |
| F4 | `app1_exif::get` 把缩略图 offset/length 原样写入 `get_if_t`，无 `offset+len<=total` 校验 | `0x3479dc`–`0x347a3c` | OOB read（指针/长度外泄到上层） | validated |
| F5 | JPEG marker 循环在读段长前先读 2 字节 + memcmp 6 字节签名 | `0x33e130`,`0x33e144`,`0x33e1b8` vs `0x33e1c4` | OOB read（≤10 字节，无回显） | validated |
| F6 | XMP 在 `a2 < off+size` 检查之前就用段内声明长度调 `XML_Parse` | `0x34c1bc`/`0x34bf4c` | OOB read（进入 expat） | candidate |
| F7 | MakerNote / SubIFD / GPS / Interop 子 IFD 偏移有校验 | `0x34b21c` | 排除（无绕过） | validated |
| F8 | Exif 区域长度取自**实际读取字节数**而非段声明长度 | `0x342fd0`–`0x342ff0` | 削弱上述问题 | validated |

关键否证：对 `0xecf8c / 0xecffc / 0xed0f4 / 0xed1c0 / 0x345248 / 0x346464` 六个消费者逐一验证，
`count` 只用于「与调用方上限取 min」的循环次数，**没有任何一处 write 的地址或长度由文件的 count/size 决定**。

## 2. 调用链与边界合同

```
播放/缩略图/元数据
  └─ mpr::stillplay::getRecordInfo   0xeb158
       ├─ sub_35015c(0x40000)        堆缓冲 256 KiB
       ├─ Fsys_Read(...)             实际读取长度 = len（文件长度，>0）
       └─ libstill::ana_if           0x341740  → vtable+0x30 = analyze
            └─ sub_33e0f4  (JPEG)    0x33e0f4  a1 = {+8: size(u32), +0x10: buf, +0x18: buf?}
                 ├─ 0x342fc8  APP1 Exif ctor
                 │    └─ 0x34b1f0 base ctor: size = size - 0xa - app1_off   ← 用实际长度
                 │         └─ 0x34b324  Exif parse → 0x3427d0
                 │              ├─ 0x33bf34 IFD 对象 (base=buf, ifd=buf+off, total)
                 │              │    └─ 0x33d174 IFD walker → 0x33d014 entry parser
                 │              ├─ 0x34b21c 子 IFD / MakerNote 偏移校验
                 │              └─ 0x927c MakerNote → "SONY DSC " + 子 IFD
                 └─ 0x34b4b8 XMP ctor → 0x34c1bc → 0x34bf4c XML_Parse (expat)
            └─ sub_34168c = ana_if::get → 0x341598 memcpy 0x400 字节到 get_if_t
```

`still::get_if_t` 为固定 0x400 字节结构；`0x341598` 用固定长度 `memcpy(a1, a0+0x648, 0x400)`（VAL `0x3415d4`），
不存在「结构体整体按文件长度拷贝」的问题。

## 3. 详细分析

### F1 32 位乘法回绕 + 有符号判 4 → 上界检查被绕过（validated）

`0x33d014` 是 TIFF entry 解析器。输入：12 字节 entry `{tag u16, type u16, count u32, value/offset u32}`。

```
0x33d058  bl 0xe9e00          ; w20 = load_u32(reader, entry+4)   ← count（文件可控 u32）
0x33d060  ldrb w0, [x23]      ; 端序字节
0x33d064  add x1, x19, #2     ; &type
0x33d070  bl 0x33bee8         ; type
0x33d078  bl 0x33c0a8         ; elemsize(type) ∈ {0,1,2,4,8,...}
0x33d07c  mul w20, w0, w20    ; ★ 32 位乘法，无溢出检查
0x33d098  cmp w20, #0x4
0x33d09c  b.le 0x33d0b8       ; ★ 有符号比较：size<=4（含负数）→ 不做偏移解析
0x33d0a4  ldrsw x1, [x21, #0x50]  ; base_off
0x33d0a8  mov w19, w0         ; value 截断为 u32
0x33d0b4  add x19, x19, x1    ; data_ptr = base + (u32)value - base_off
0x33d0e0  sxtw x20, w20       ; ★ 负数 size 符号扩展成巨大无符号数
0x33d0ec  ldr x0, [x21, #0x30]    ; base
0x33d0f4  add x20, x3, x20        ; end = data_ptr + size - 1
0x33d0f8  add x0, x0, x1          ; base + total - 1
0x33d0fc  cmp x20, x0
0x33d100  b.ls 0x33d124           ; ★ 仅无符号上界比较，无下界
0x33d124  bl 0x33c95c             ; 接受该 entry，压入 vector
```

构造：`type=4 (LONG), count=0x20000001` → `size = 0x80000004`（负）。
`b.le` 使偏移解析被跳过，`data_ptr` 保持 `entry+8`（仍在缓冲区内）；
`0x33d0fc` 因 `sxtw` 后 `ptr+size-1` 回绕成小值而通过。

**后果（关键）**：被接受的元素并不是一个越界指针。`0x33d124` → `0x33c95c` 拷贝的是
`{raw_entry_ptr, data_ptr}` 两个 u64（`0x33c96c ldp x4,x5,[x2]`），语义为「原始 entry 指针 + 已解析数据指针」。
`count` 没有被存进元素，消费者需要用 `0xe9e00(reader, raw_entry+4)` 自行重读，因此**回绕的 size 不会落库**。

对消费者的逐一核对：

| 消费者 | 地址 | 行为 | 是否写 |
|---|---|---|---|
| `0xed0f4` | `0xed118`–`0xed130` | `addr = data_ptr + 4*idx`；`bl 0xe9e00` 读 u32 | 只读 |
| `0x345248` | 同构 | 同上，返回 u32 | 只读 |
| `0xecf8c` | `0xecfd0`–`0xecfd4` | 返回 `data_ptr + u32 byte_off`；out 参数回填 **count** | 只读 |
| `0xecffc` | `0xed030`–`0xed050` | `n = min(count, caller_max)`；`a4[i]=src[i]`, i<n | 写 dst，长度受 caller_max 限制 |
| `0xed1c0` | `0xed210`–`0xed250` | `n = min(caller_max, count)`；写 n 个 u16 到 caller buf | 同上，受 caller_max 限制 |
| `0x346464/0x3464c8` | — | 读 rational（2×u32） | 只读 |

`0xecffc` 的调用点全部带小常量上限：`0x346778` 内为 `2`、`9`；`0x347xxx` 内为 `0xb`。
因此 F1 单独**不构成写原语**，最坏是把一个「逻辑长度巨大」的 tag 交给下游，而下游仍按自己的容量截断。

### F2 边界检查缺下界（validated 机制）

`0x33d0fc` 只比较 `data_ptr+size-1 <= base+total-1`。
当 `value < base_off` 时 `data_ptr = base + value - base_off < base`，上界检查**更**容易通过，
于是指针落在 0x40000 堆缓冲**之前**。`base_off` 来自 `0x33e138 sub x26, x21, x26`（`a1[0x18]`），
即「缓冲区指针 − 文件偏移基准」；若 `a1[0x18] == buf` 则 `base_off=0`，行为退化为正常 TIFF 语义。
是否需要 `a1[0x18]` 非零才能触发，尚未确认（见未决项 U2）。
任何 tag 读取走 `0xe9e00`（裸 load），所以这是纯 OOB read。

### F3 tag 取值裸 load（validated）

```
0xe9e00  mov x3, x0
0xe9e04  lsl w2, w2, #2
0xe9e08  ldr w0, [x1, x2]     ; ★ 直接解引用，无边界检查
0xe9e0c  ldrb w1, [x3]
0xe9e10  cbnz w1, 0xe9e18
0xe9e14  rev w0, w0           ; 端序转换
```
所有 `sub_ed0f4 / sub_ecf8c / sub_ecffc / 0x345248` 的读都走这里，没有第二次校验。
数据指针本身的合法性完全依赖 `0x33d014` 的一次性检查（即 F1/F2 的绕过点）。

### F4 缩略图 offset/length 未校验即进入 get_if_t（validated）

`app1_exif::get`（`0x347994`）：

```
0x3479d8  mov w1, #0x201          ; ThumbnailOffset
0x3479dc  bl 0xed0f4              ; 读 u32 → [sp+0x40]
0x3479f4  mov w1, #0x202          ; ThumbnailLength
0x3479f8  bl 0xed0f4              ; 读 u32 → [sp+0x44]
0x347a04  ldp w0, w1, [sp, #0x40] ; w0=offset, w1=length
0x347a08  ldr x3, [x20, #0x8]     ; Exif 基址
0x347a10  add x0, x3, w0, UXTW    ; ★ ptr = base + offset，无上界检查
0x347a18  str x0,  [x19, #0xb8]   ; get_if_t+0xb8 = 指针
0x347a1c  stp wzr, w2, [x19, #0xa8] ; +0xac = offset+0xc
0x347a24  stp w1, wzr, [x19, #0xb0] ; +0xb0 = length（原样）
0x347a34  str w0,  [x19, #0x208]
0x347a38  str x2,  [x19, #0x210]  ; offset+0xc
0x347a3c  str x1,  [x19, #0x218]  ; length
```

`offset` 与 `length` 都是文件里的 u32，没有任何 `offset+length <= total` 检查。
后果取决于谁消费 `get_if_t+0xb0 / +0x218`：若上层 `memcpy(dst, ptr, length)`，则是
**源地址、长度双可控的 OOB read**（最多读 4 GiB 窗口内的任意附近内存），可能造成崩溃或信息回显；
目前**没有找到**把它变成写的位置（未决项 U1，这是唯一还可能翻盘的链路）。

### F5 JPEG marker 循环提前读（validated，OOB read ≤ ~10 字节）

```
0x33e130  ldrb w1, [x21]          ; 未检查 size>=2
0x33e144  ldrb w0, [x21, #1]
0x33e180  ldrb w1, [x21, w20, SXTW]   ; marker，循环顶部无 w20<total 检查
0x33e194  ldrb w24, [x23, #1]         ; x23 = buf+w20
0x33e1b8  bl 0x8e930                  ; memcmp(buf+w20+4, "Exif\0\0", 6)
0x33e1c4  add w1, w20, #0xa
0x33e1c8  cmp w1, w22                 ; ★ 段长检查在读取之后
0x33e1cc  b.ls 0x33e210
```
越界读最多约 10 字节，且比较结果只用于选择分支（是否按 Exif 处理），**不回显数据**；
要造成崩溃需要缓冲区正好位于堆末尾。DoS 级别。

### F6 XMP 长度检查顺序（candidate）

`0x34c1bc`：`v4` 来自 `sub_34bcf0(a0,a1,a2,&v5,&v4)`（APP1 的 offset/size），
`if (a2 < v5 + v4)` 的检查只存在于 `a3==1 && !a4` 分支内；随后
`for (v10=0; v2!=v10; v10++) { v1 = a1 + v3 + v10; strncmp(v1,"<?xpacket",9); ... 0x34bf4c(...XML_Parse...) }`
的循环上界是段内声明长度 `v2`。哪一个调用点会以 `a3==1 && a4==true` 进来尚未确认（U3）。
即便越界，进入的是 expat 的解析，`libexpat.so.1` 不在本次审计范围；XMP handler
（`0x34d370/0x34cf88`）只记录 byte offset，`libjpeg::get` 把 offset 写入 `get_if_t+0x338/0x340`。
未发现写。

### F7 子 IFD / MakerNote 偏移校验（excluded）

```
0x34b21c  if (a1 >= 8 && a0 >= 8 && a0 < a1) return a0 <= a1 - 2;
```
`0x3427d0` 对 MakerNote(0x927c)、SubIFD(0x14a)、GPS(0x8825)、Interop(0xa005) 的 u32 偏移
都先过 `0x34b21c(off, total)`；MakerNote 还要求 `memcmp(base+0xc+off-0xc, "SONY DSC ", 0xc)==0`。
因此 MakerNote 无法被指到 Exif 区域之外，`0x3427d0` 不存在任务书怀疑的「32 位 offset 指向 256 KiB 之外」。

### F8 Exif 区域长度来自实际读取量（validated，削弱 F1–F4）

```
0x342fcc  mov w6, w3
0x342fd0  sub w5, w5, w3        ; total - 0xa
0x342fe0  sub w3, w5, w22       ; ★ size = total - 0xa - app1_off
0x342fe4  add x6, x6, w22, UXTW
0x342ff0  add x1, x1, x6        ; Exif 段基址
0x34300c  bl 0x34b1f0           ; base ctor(obj, seg, base_off, size)
```
段声明长度没有被用于限界，`total` 是 `Fsys_Read` 的实际字节数 → 所有 IFD/tag 偏移天然被真实缓冲长度约束。

## 4. 为什么「不足以 root」

1. **没有写原语**：EXIF 侧 `count/size` 只影响「与调用方上限取 min」的读循环；`get_if_t` 是固定 0x400 的
   `memcpy`（`0x3415d4`）；`0x341f10` 的结构拷贝长度是常量 `0x270/0x98`。XMP 侧只写 offset 字段。
   要改写函数指针/返回地址，需要「文件数据 → 目标地址」和「文件数据 → 写入值」两条独立控制，
   当前链一条都不成立。
2. **F1 的回绕不落库**：元素只存 `{raw_entry, data_ptr}`，越界的 size 被丢弃。
3. **F4 的越界是读**：即使上层 `memcpy`，方向是 src→dst 的读，最多造成崩溃或信息回显；
   没有证据表明该指针会被当作写目标。
4. 没有 setuid/seccomp 的前提下「libmpr 内代码执行即 root」这一前提仍然成立，
   但本链没有提供代码执行。

## 5. 未决项（需要下一轮证据，按优先级）

| ID | 事项 | 需要的证据 |
|---|---|---|
| U1 | `get_if_t+0xb0 / +0x218`（缩略图 length）的消费者 | 找到读 `[x+0xb0]`/`[x+0x218]` 的函数，确认是否 `memcpy/Read` 且 dst 容量；这是唯一可能把 F4 升级为「大 OOB read / 潜在写」的路径 |
| U2 | `base_off`（`+0x50`）的真实取值 | 确认 `0x33e0f4` 的 `a1[0x18]` 语义；若恒等于缓冲指针则 F2 不可达，否则 F2 是所有 tag 的通用负向越界读 |
| U3 | `0x34c1bc` 的调用点与 `a3/a4` 实参 | 确认 `a3==1 && a4==true` 是否可达，以及 expat 版本 |
| U4 | `0x33e0f4` 中 APP2/MPF 分支的同类提前读 | 是否还有别的「读在检查前」 |
| U5 | `stillplay` 播放路径是否把 `get_if_t+0xb8` 传给 JPEG 解码器 | 若是，解码器会把缓冲区外的数据当 JPEG 解，属 OOB read 放大器 |

## 6. 证据文件

| 文件 | 内容 |
|---|---|
| `evidence/asm_33d014_tiff_entry.txt` | TIFF entry 解析全量反汇编（含 `mul w20`、`sxtw`、上界比较） |
| `evidence/asm_33c95c_vector_store.txt` | 元素入 vector（16 字节 `{raw_entry, data_ptr}`） |
| `evidence/asm_33d174_ifd_walk.txt` | IFD walker，entry 数上限 0x200、entries 末尾 vs IFD size |
| `evidence/asm_e9e00_rawload.txt` | tag 取值裸 load |
| `evidence/asm_ecf8c_getptr.txt` / `asm_ecffc_copy.txt` | 指针+count 取出 / min 截断拷贝 |
| `evidence/asm_ed0f4_getu32.txt` / `asm_ed1c0_getu16arr.txt` | 两个 tag 消费者 |
| `evidence/asm_347994_app1exif_get.txt` | 缩略图 offset/length 写入 `get_if_t`，无校验 |
| `evidence/asm_33e0f4_jpeg_analyze.txt` | marker 循环、memcmp 先于段长检查、Exif ctor 调用 |
| `evidence/asm_342fc8_exif_ctor_head.txt` | Exif 区域尺寸 = 实际读取量 − 0xa − offset |
| `evidence/asm_34b21c_offset_check.txt` | 子 IFD / MakerNote 偏移校验 |
| `evidence/mpr_analysis_helper.py` | capstone 辅助脚本（只读，可复现上述地址） |

原始反编译文本沿用同目录上级 `evidence/` 中既有的 `tiff_33d014.c`、`exif_3427d0.c`、`xmp_parse.c` 等文件。
