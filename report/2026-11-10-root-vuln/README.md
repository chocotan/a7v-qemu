# A7M5 整机镜像 root 漏洞排查：SD 卡 JPEG / RAW / HEIF / MP4 / XML

日期：2026-11-10（2026-11-11 补充 SIDB 与隔离 QEMU 结果）  
范围：ILCE-7M5 整机镜像（BODYDATA.DAT 及解包后的 AP 用户态）；QEMU 范围与授权见[scope](../../../a7m5-qemu/report/2026-11-06-a7m5-bringup/scope.md)。  
方式：只读静态反编译、unicorn 原指令 harness，以及本地隔离 M5 QEMU/虚拟 SD 尝试；未接真机、真实 SD 或物理存储，未修改原件，未生成可刷写包。

> **勘误（2026-11-26）**：本目录 `thumb-audit/` 与 `MAIN-VERIFY.md` 之后关于 XavcsMovieReader 环形缓冲溢出的结论，以[复核专题](../2026-11-26-ringbuf-mmap-recheck/README.md)为准。要点：`stsz` 解析器有 16 MB 上限（非零钳制）；溢出量 12–15 MB（非 ~4GB）；只有 seg1 越界；环为独立 `mmap`，旧利用模型不成立。原文保留。

## 0. 结论（先回答“能不能 root”）

**当前证据下，没有证实一条“SD 卡文件 → root 命令执行”的整机链，但“写原语 → GOT 劫持 → system 入口”已在指令级走通。**SIDB 的记录写原语经原指令 harness 验证；用它改写 libmpr **自己的** `strnlen@GOT`（`0x42d4b0`）为目标地址后，经该库 `.plt` 中 `strnlen` 桩（原指令字节）起跑一次分派测试（非原业务调用点），PC 落在目标地址、`x0` 指向可控字符串；落点换成 libc `+0x40598`（`system`）时 PC 进入 `system` 并继续执行。**未证的是整机链**：`Fsys_Mount` 返回 `0x80010002`（MMC）/`0x80000000`（文件后端），卡上的 `DATABASE.BIN` 未被读取，repair 的触发点在真实链上未验证，`system()` 的实际副作用（`uid=0` 输出）需要真内核。因此“任意命令执行已成立”的整机结论仍不成立；当前状态为“写原语与 GOT 劫持成立，整机 RCE 未证”。

| 输入（卡上文件） | 是否到达解析器 | 内存安全结论 | 能否 root |
|---|---|---|---|
| JPEG / EXIF / XMP | 是（回放、缩略图、PTP 属性查询） | 多处 OOB **读**；32 位 `count*elemsize` 回绕可绕过上界检查，但 size 不落库、6 个消费者均按 `min(count,调用方上限)` 循环 | **否**（当前证据） |
| RAW / .ARW | 是（仅按扩展名判型） | 同一 IFD 32 位乘法回绕；未找到用 `count` 重算长度的写消费者；XMP 固定 0x1000 窗口 | **否**（当前证据） |
| HEIF / .HIF | 是（仅按扩展名判型） | **已证栈越界写**：`iref/dimg` reference_count 无上限，按 12 字节/条写固定 460 字节栈缓冲；count≥39 踩 canary | **仅 DoS**；若有 canary infoleak 才可能升级 |
| MP4（XAVC） | 回放/索引时进入 in-tree demux | 已看 `stsz` 有范围检查与 64 位 size 乘法；`stco/co64/avcC/hvcC` 等 count 驱动路径未审完 | **未证**（审计未完成） |
| MEDIAPRO.XML | **媒体加载时自动解析**（`M4ROOT/MEDIAPRO.XML`） | 进入 Expat 2.2.9；XML 元素处理器未审完；Expat 具体 CVE 补丁状态未逐条闭合 | **未证；高优先级候选** |
| SIDB `DATABASE.BIN` + MP4 | 静态自动 repair 路径已定位；虚拟 SD 的原 Fsys Mount 已尝试但失败 | `CreateStringRecord` 任意偏移写原语经指令 harness 验证；整机上 repair、GOT 劫持和 `system()` 均未到达（GOT 槽改写与 PLT 分派仅为主机端指令级，见 E-010） | **未证命令执行** |
| exFAT 文件名/目录 | 插卡/枚举时 | 既有 M5 `PFENT_EXFAT_LoadFileNameFromBuf` 30 字节堆溢出，只破坏 DTA 元数据，无二次内存写；PIE+canary 阻断 | **否**（既有审计结论） |

一句话：**目前没有证实 SD 卡文件可令相机执行 root 命令。**HEIF 存在被 canary 门控的栈写；SIDB 存在经原指令验证的记录写原语，但到 `system()` 的输入约束与 repair 前置条件尚未闭合。

## 1. 目标与身份

| 项 | 值 |
|---|---|
| 整机镜像 | `final/a7m5-re/BODYDATA.DAT`，376,540,720 字节 |
| SHA-256 | `098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6` |
| 系统版本 | `version.txt` = `35020_04.2026041302` |
| 内核 | `Linux 5.15.179-scel-rt84`（AArch64，PREEMPT_RT） |
| AP 主库 | `libmpr.so` SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` |
| AP 框架 | `appFw.so` SHA-256 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472` |
| 启动器 | `im.elf` SHA-256 `722bf6ba4864ddbaa8e6455e9c60d7b412961568b9ce2654f7a680e483290d00` |

## 2. 权限模型：解析器就是 root

`/sbin/init2` 中：

```sh
/usr/bin/bootin.elf &
```

`bootin.elf` 再 `execve("/usr/bin/im.elf")`，`im.elf` 通过 `dlopen` 加载 `libIMDB.so`、`libObj.so`、`appFw.so`、`libmpr.so`。
检查结果：

- `bootin.elf` / `appFw.so` / `im.elf` **没有** `setuid/setgid/setresuid/capset/seccomp` 导入；
- 根文件系统没有 `/etc/passwd`、没有用户数据库；
- 启动脚本没有降权、没有 SELinux/AppArmor 配置、没有 seccomp 过滤器。

因此：**只要在 `appFw`/`libmpr` 进程里拿到代码执行，就是 root，不需要二次提权。**
同时，进程内有大量解析器、C++ 对象和可写 GOT（partial RELRO），一旦有可控写，利用面并不小。

## 3. 可达性：卡上文件怎么进入解析器

### 3.1 静态图像（JPEG/ARW/HEIF）

关键入口：

```text
mpr::ReadStillImage            0xecad4
  └─ mpr::stillplay::_play     0xebe9c
       └─ _read_data          0xeddac
            ├─ stillutil::creater(0xe9e1c)      // 按类型 new 对象
            └─ libstill::ana_if(0x341740)       // vtable+0x30 = analyze
                 └─ format analyze (JPEG 0x33e0f4 / ARW 0x338138 / HEIF 0x33a02c)
```

- `stillutil::creater` 的类型来自 `sub_e9ea8`：**只看文件名末 4 字节**，`strncasecmp` 匹配 `.JPG` / `.ARW` / `.HIF`；
  **不校验文件头、不依赖数据库**。因此任意内容 + 对应扩展名即可进入对应解析器。
- `getRecordInfo`（`0xeb158`）分配 **0x40000 字节**缓冲，`Fsys_Read` 后把实际读到的内容交给解析器。
- `libInfraRemote.so` 的 PTP 路径也会触发：
  - `MtpwIfDbWrapper::getObjProperty` `0xeabc4` → `mpr::ReadStillImage`（PLT `0x79e70`）；
  - `CheckContentsError` `0xeb204` 同样调用。
  也就是说，**手机/PC 通过 PTP 查询卡上对象的属性/缩略图时，会触发解析**，不一定要在相机上手动打开图片。

### 3.2 MEDIAPRO.XML（自动解析）

`mpr::_Load`（`0xdf8a8`）在媒体加载时构造：

```text
<drive>:/M4ROOT/MEDIAPRO.XML
```

存在时：`Fsys_FindFirst` → `sub_224008` / `sub_224198` → `sub_233004` → `sub_2424e8`
→ `sub_243a2c`（`xavcIfo_MediaProfileParserImplXmlReaderBase`）→ `XML_Parse`（`0x95030`，libexpat 2.2.9）。

这是本轮**最强的可达性结果**：卡上放一个构造的 `M4ROOT/MEDIAPRO.XML`，在媒体加载阶段就会被 root 进程解析，
不需要用户点开文件。处理器是虚调用，具体元素/属性拷贝逻辑尚未审完（见 §6）。

### 3.3 MP4

视频容器解析在 `libmpr` 内（in-tree MP4 SDK，约 `0x27xxxx–0x2exxxx`），
`XavcsMovieReader` / `stsz` / `stco` / `trak` 等都在 AP 用户态，不在 CP/硬件。
回放或索引时进入；本轮只完成 `stsz` 与部分 box 定位，未审完 `stco/co64/avcC/hvcC`。

## 4. 各格式结果

### 4.1 JPEG / EXIF / XMP：只有 OOB 读，无写

完整报告：[`jpeg-exif-xmp/FINDINGS.md`](jpeg-exif-xmp/FINDINGS.md)

已验证的关键点：

| ID | 地址 | 事实 | 影响 |
|---|---|---|---|
| F1 | `0x33d07c` `mul w20,w0,w20` | TIFF entry 的 `elemsize(type) * count` 是 32 位乘法，无溢出检查；`0x33d098 cmp w20,#4; b.le` 对负数放行；`0x33d0fc` 只比较上界 | 可让带巨大/负 size 的 entry 通过检查，但 entry 只存 `{raw_entry, data_ptr}`，**size 不落库** |
| F2 | `0x33d0a4–0x33d0fc` | 边界检查**没有下界**，`value < base_off` 时指针落到缓冲区之前 | OOB 读（负方向） |
| F3 | `0xe9e00` | tag 取值是裸 32 位 load，无二次边界检查 | OOB 读原语 |
| F4 | `0x347a10–0x347a3c` | EXIF tag `0x201/0x202`（缩略图 offset/length）原样写入 `get_if_t+0xb8/+0xb0`，没有 `offset+len <= total` | OOB 读；若上层有 `memcpy(dst, ptr, length)` 才可能扩大，但未找到 |
| F5 | `0x33e1b8` vs `0x33e1c4` | `memcmp(..., 6)` 早于段长检查 | ≤10 字节 OOB 读，无回显 |
| F6 | `0x34c1bc`/`0x34bf4c` | XMP 在 `a2 < off+size` 检查之前，用段内声明长度调用 `XML_Parse` | OOB 读进入 Expat；是否可利用取决于 Expat 与 handler |

**否证 write 的关键**：`0xecf8c / 0xecffc / 0xed0f4 / 0xed1c0 / 0x345248 / 0x346464` 六个消费者逐一核对，
`count` 只用于“与调用方上限取 min”的循环次数；`get_if_t` 是固定 `0x400` 字节的 `memcpy`。
没有“文件 → 目标地址”或“文件 → 写入长度”的控制。

### 4.2 RAW / ARW：同一 IFD 缺陷，无写消费者

完整报告：[`raw-arw/FINDINGS.md`](raw-arw/FINDINGS.md)

- 卡上 `.ARW` 走 **libarw** 虚表 `0x4264d0`（不是拍摄侧的 `app_arw 0x426b20`）；
  analyze `0x338138` → `sub_349a00`（0x26f8 对象）→ `sub_34b324`。
- TIFF IFD 核心的硬上限是常量：
  - `0x33bf34` 写 `max_entries = 0x200`、IFD 区域上限 `0x40000`；
  - `0x33d174` 检查条数上限、entry 区上限、下一 IFD 偏移；
  - `0x34b21c` 要求 `off >= 8 && off < total`。
- 同样的 `0x33d014` 32 位乘法回绕存在，但：
  - 越界 entry 会被丢弃（`tag==0x2001` 放行但**不落表**）；
  - `0xCD41` 是唯一“越界仍落表”的例外，但库内**没有消费者**；
  - XMP（tag `0x700`）固定 `0x1000` 窗口，不取文件 count；
  - 缩略图拷贝 `0x339374` 长度是常量 `0x270/0x98`。
- **结论：未找到用 `count` 重算长度的写消费者；当前证据不足以 root。**

### 4.3 HEIF：已证栈越界写，但被 canary 门控

完整报告：[`heif/FINDINGS.md`](heif/FINDINGS.md)（子代理证据 + 主会话按原指令复核）。

链路：

```text
. HIF 文件名 → stillutil::creater(4) → libstill::ana_if
  → HEIF analyze 0x33a02c
     → checkIref 0x330890        // 只检查 refcount*2 <= 剩余，无上限
     → getGridComponentNum 0x331234  // 返回 dimg/reference_count（16-bit）
     → getAreaMultiList 0x336f94    // 栈缓冲 0x1cc，canary 在 a2+0x1d0
        → getImageInfo 0x33448c     // 按 count 循环，每次写 12 字节
```

关键指令：

```asm
; 0x334544
add  x1, sp, #0x9e
bl   0x331234                 ; w0 = refcount
and  w25, w0, #0xffff         ; 无上限
...
memset(a2, 0, 0x1cc)          ; a2 = 0x1cc 栈缓冲
...
; 0x334684
str  w25, [x3], #4            ; 写 count
; 0x334710 循环
ldr  w0, [sp,#0x160]
add  w4, w4, #1
str  w0, [x3]                 ; extent.offset
ldr  w0, [sp,#0x164]
add  x3, x3, #0xc
stur w0, [x3,#-8]             ; extent.length
cmp  w25, w4
b.hi 0x334688                 ; 无容量检查
```

几何：

- 输出记录从 `a2+4` 开始，每 12 字节一条（offset 4B + length 4B + 4B 空洞）；
- `count = 39` 时，第 39 条（i=38）的 length 写到 `a2+0x1d0`，正好是 canary 的前 4 字节；
- `count = 0xffff` 时，可向栈上写约 `0xffff * 12 ≈ 786 KB`，必然先踩 canary，再踩 saved x29/x30/返回地址；
- 二级放大：`count ∈ [10,37]` 时不碰 canary，但会把 `AREA_MULTI_LIST_T` 的 `slot1.num/slot2.num` 覆写成 extent 值；
  `getFixInfo 0x32a158` 再用它作 32 位循环上界，二次溢出 analyze 的 636 字节栈缓冲（canary 在 `a2+0x280`，i=39 命中）。

**为什么不是 root**：

- 写指针单调递增、步长固定 12 字节；canary 在 `a2+0x1d0`，返回地址在 canary 之后；
- 要碰 saved x29/x30（`a2+0x1d8` 起）必须先经过 canary；
- 写值来自 extents 的 offset/length（文件可控 8 字节），但 canary 是随机值，没有 infoleak 时无法写回原值；
- canary 校验失败 → `__stack_chk_fail` → abort；因此当前最高后果是**可靠 DoS**。

**升级条件**：任意 canary/栈/指针 infoleak（例如 PTP 属性回显、日志、OOB read 输出），
再配合 GOT 可写（partial RELRO）与无 PAC/BTI，理论上可做 ROP。当前未找到该 infoleak。

### 4.4 MP4

完整报告：[`mp4-xml/FINDINGS.md`](mp4-xml/FINDINGS.md)

- `stsz` 解析 `0x297468` 已有：
  - `(sample_count - 1) + start <= [x2+0x118]` 的范围检查；
  - `umull` 64 位 size 乘法；
  - 表项循环有上界。
- 已定位但未审完：`stco/co64`（`0x299120`）、`stsd`（`0x28e3d4`）、`avcC/hvcC` 的 `numOfArrays`、`moov/trak` 链。
- **结论：未证写；不能反证 MP4 不存在 bug。**

### 4.5 XML（MEDIAPRO / XMP / NRT）

- `M4ROOT/MEDIAPRO.XML` 在媒体加载时自动解析（见 §3.2）。
- XML 库是 `libexpat.so.1.6.11`，版本字符串 `expat_2.2.9`。
- 既有审计对 Expat 的结论：
  - `XML_GetBuffer` 已有 CVE-2022-23852 的关键整数溢出检查；
  - `XML_Parse` 入口已拒绝负长度（CVE-2024-45490 的入口防护存在）；
  - `CVE-2022-25235/25236/40674/2023-52425` 的补丁状态**未逐条闭合**，不能仅按版本号宣称可利用。
- MEDIAPRO 的元素/属性处理器是虚调用，**尚未逐函数审计**；这是当前最值得继续的 XML 方向。
- NRT 元数据不是 sidecar XML，而是 MP4 内 `jumd/@NRT` + `sony.nrt_meta.v1` box；
  `ParseNrtFileFromMp4 0xd1038` 读前 2 MiB，库内 0 引用，实际调用者未定位。

## 5. 既有 exFAT SD 卡路径（补充）

既有审计已确认 M5 的 `PFENT_EXFAT_LoadFileNameFromBuf` 有 30 字节堆溢出
（18 个 0xC1 名称条目 → 270 chars 写入 256-short 缓冲），真机可复现崩溃；
但溢出落在 DTA 的 flags/DataLength/timestamps，后续 `PFCLUSTER_*`/`ftruncate` 只做文件系统元数据操作，
没有二次内存写；M5 的 PIE + 全 canary 阻断指针劫持。详见
`final/a7c2-re/report/2026-11-06-security-audit/M5-HEAP-OVERFLOW.md`。

因此“插卡即 root”在 M5 上**没有成立**；当前 SD 卡路径最高后果是 DoS。

## 6. 缓解与利用面评估

| 项 | M5 实测 | 对 root 的影响 |
|---|---|---|
| PIE/ASLR | `libmpr`/`appFw`/`im.elf` 均为 DYN | 固定地址消失 |
| Stack canary | `libmpr` 4703/14031 函数有 canary（33.5%），解析器关键函数有 | HEIF 写被门控 |
| RELRO | partial（`GNU_RELRO` 只覆盖部分 GOT） | 若有任意写，GOT 可写 |
| PAC/BTI | ELF 无 GNU property note | 无指针认证/分支目标限制 |
| SELinux/AppArmor/seccomp | 未发现 | 无沙箱 |
| 进程 uid | root | 代码执行 = root |
| 内核 | 5.15.179-rt84 | 比 A7C2 的 4.9 新很多；用户态 root 不需要内核提权 |

## 7. 下一步（按优先级）

1. **HEIF canary 绕过/信息泄露**：寻找能把栈/指针/canary 回显到 PTP/文件/日志的路径；
   若找到，HEIF 栈溢出可升级为 ROP（GOT 可写、无 PAC/BTI）。
2. **MEDIAPRO.XML 处理器**：逐函数审计 `StringAttribute<N>`、元素计数数组、属性拷贝；
   这是唯一“媒体加载自动解析”的卡上 XML 入口。
3. **MP4 表解析**：`stco/co64` 的 entry_count、`avcC/hvcC` 的 `numOfArrays`/NAL 长度、
   `stsd` 样本描述数量；找 32 位乘法/固定数组写。
4. **Expat 2.2.9 补丁差分**：对 `CVE-2022-25235/25236/40674` 做二进制级补丁核对；
   若未回补，评估在 MEDIAPRO/XMP 路径的堆 UAF 可达性。
5. **动态验证**：在隔离 QEMU A7M5 中注入构造的 HEIF/MEDIAPRO.XML，确认崩溃点、canary 命中与栈布局；
   仅静态结论不足以宣称可利用。

## 8. 证据与复现

- 子报告：
  - [`jpeg-exif-xmp/FINDINGS.md`](jpeg-exif-xmp/FINDINGS.md)
  - [`raw-arw/FINDINGS.md`](raw-arw/FINDINGS.md)
  - [`mp4-xml/FINDINGS.md`](mp4-xml/FINDINGS.md)
  - [`heif/FINDINGS.md`](heif/FINDINGS.md)（证据在 [`heif/evidence/`](heif/evidence/)；
    主会话复核了 `0x33448c`、`0x336f94`、`0x331234`、`0x330890`、`0x32a158`）。
- 工具：`kuna 1.892`、`aarch64-linux-gnu-objdump`、`readelf`、`capstone`、`pyelftools`。
- 读取方式：所有地址为未重定位 VA；vtable 通过 `.rela.dyn` 的 `R_AARCH64_RELATIVE/ABS64` 解析。
- 未执行：未运行目标二进制、VM、真机；未构造测试文件；未修改/删除原件。
  原件 SHA-256 在分析前后一致。

## 9. 收尾

- 本轮新增报告与证据约 7 MB（332 个文件），未复制固件/镜像，未产生 >1 GiB 中间物。
- 未修改 `BODYDATA.DAT`、分区镜像或解包树；未触碰用户已有运行实例。
- 未执行回收；临时反汇编已由子代理清理（MP4 子代理报告清理 47 MB）。
- 未完成项已在各子报告“未决”中列明，不能把本报告的否定结论当作“M5 媒体面安全”的完整证明。

---

# 第二轮：五方向深挖结果（2026-11-10 追加）

第二轮启动 5 个并行方向：infoleak、MEDIAPRO.XML handler、MP4 表解析、Expat 补丁差分、HEIF 动态验证。
**全部完成，结论不变：没有打通“SD 卡文件 → 可控写 → root”的链；HEIF 栈写被机器级验证但 canary 门控成立。**

## 2.0 一页汇总

| 方向 | 子报告 | 结果 | root 影响 |
|---|---|---|---|
| HEIF 动态验证 | [dynamic/FINDINGS.md](dynamic/FINDINGS.md) | 写跨度=12×count、canary 命中 count=39、**踩 canary 的值是文件可控的**（iloc extent length） | **仍仅 DoS**；写向上、本帧返回地址不可达，canary 是唯一第一道障碍 |
| infoleak | [infoleak/FINDINGS.md](infoleak/FINDINGS.md) | 两条外发通道最后一跳被挡（日志 AES+RSA 封装、`/tmp/remotelog` 不可达）；`get_if_t+0xb0` 无按长度消费的 memcpy | **无可用 infoleak**，HEIF 升级条件不成立 |
| MEDIAPRO.XML | [mediapro/FINDINGS.md](mediapro/FINDINGS.md) | 计数被硬钳 99/2/5；池对象 0x5e8 与写偏移吻合；blocked 项已闭合（`a1=store->[0]` u32，≤0x3a95 门控） | **无写原语** |
| MP4 表 | [mp4-tables/FINDINGS.md](mp4-tables/FINDINGS.md) | stco/co64 强制 `count==payload/esize`；avcC/hvcC 逐 NAL 校验+按长分配；trak 24× 堆放大 | **无写**；可达不需用户播放 |
| Expat 差分 | [expat-diff/FINDINGS.md](expat-diff/FINDINGS.md) | 25235/25236/25313/25314/23852/40674/43680/45490 全部**已回补**；45491/45492 LP64 不适用；**仅 2023-52425 未回补（CPU DoS）** | **非入口** |
| libSysDef 定向扫描 | [sysdef/FINDINGS.md](sysdef/FINDINGS.md) | `.text` 仅 **404 B**、零文件 I/O、`.rodata` 无路径/格式串；库内 2 处无上界表索引（全是 OOB **读**）+ 消费方 libMWF 3 处同类；最强原语在 libMWF：`InhMgr::ChangeInhFactorStatus` 未校验 factorId → 764 B 堆缓冲读改写 | **无卡文件写原语**；该写仅经调试 monitor CLI（`/dev/mem` 物理共享内存），与 SD 卡无关 |

## 2.1 HEIF 动态验证（最重要更新）

unicorn 跑**原指令**（外部依赖 stub，替换点逐条记录在 JSON `patches` 字段）：

| 项 | 结果 |
|---|---|
| 写跨度 | **12 × count 字节**（offset 在 `a2+4+12i`、length 在 `a2+8+12i`），无容量检查 |
| canary 命中 | count=38 → 456B 不命中；**count=39 → 468B，第 39 条 length 正好踩 `a2+0x1d0`** |
| 写值可控 | A1c 用**真实 extent parser**：踩 canary 的 4 字节 = 文件 iloc 第 38 项 extent length（实测 `0xBB000026`） |
| count 上限 | A1b 用**真实 count parser**：文件 BE u16 refcount 原样成为循环上界，`0xffff` → 写 786,420 字节 |
| 写方向 | **栈向上**；buffer 所属帧的 saved x29/x30 在 `a2` 之下 → 本写原语**碰不到自己的返回地址**，第一个障碍就是 canary |
| 二级缓冲 | `0x33a02c` 的 `a2+0x280` 在 `0x32a158` 输出循环下，命中阈值 **rec0=53 / rec1=40 / rec2=27 / rec3=15**（每记录 0x98 步长 + 12×count） |

结论修正：此前“i=39 命中二级缓冲”的静态推算**有误**，正确值是 rec3=15（动态实测已覆盖）。

**为何仍不是 root**：canary 校验在 `0x33702c/0x337040` 静态可证必触发；踩 canary 的值虽文件可控，
但 canary 真值未知（无 infoleak），无法写回原值 ⇒ abort。要升级必须先拿到 canary/栈泄露，而
infoleak 方向已确认当前所有外发通道不可用。

## 2.2 infoleak（否证性结论）

- 最强结构性缺陷：`get_if_t+0xb8/+0xb0` 保存文件可控指针/长度并被 `memcpy 0x400` 整块复制到栈；
  但全库扫描 210 个触及该结构的函数后，**未找到按 `+0xb0` 长度消费 `+0xb8` 的 memcpy**；
  `_init_get_if_t` + 调用方 memset 双重清零，排除未初始化回显。
- PTP `SDIO_GetDeviceLog` 通道存在但载荷 AES-128-CBC + RSA-OAEP 封装（每次随机 key）→ 不可读。
- `DebugPrint %p` 写 `/tmp/remotelog`（tmpfs，攻击者不可达）且需 `m_DebugMode==3`（默认关）。
- 未闭合：HEIF vtable `+0x50/+0x58` 转发、`GetPartialObject` offset/len 组合、`PublishPublicKey`——保持 candidate-negative。

## 2.3 MEDIAPRO.XML（否证性结论 + blocked 项闭合）

- 真正的 expat 回调落点是 **reader vtable 0x423d40**（`0x241a3c/0x241a78`），不是 ctx `0x422db0`；
  `0x2312bc` 由 Material 结束 handler `0x2421e0` 按名直调。
- 三个池填充计数的**唯一写入点**（`0x243358/0x24332c/0x2433b4`）前置 `cmp #0x62/#1/#4 + b.hi`
  ⇒ 硬钳 **99/2/5**；池对象 0x5e8 与写偏移（108/8/5 槽）吻合 ⇒ 不越界。
- `sub_240e78` 的 32 位加法回绕**存在但不可达**（计数到不了 0xffffffff）。
- **主会话闭合子代理 blocked 项**（见 [MAIN-VERIFY.md](MAIN-VERIFY.md) §4）：
  `0x2421e0` 传给 `0x2312bc` 的第 2 实参是 `0x242220 ldr w1,[x1]` = **store->[0]（u32 字段）**，
  不是指针低 32 位；该字段受 `≤0x3a95` 门控（`0x242244`）⇒ 无野写。
- 剩余：`0x241464` 槽位搬移上界 0x3a94 与 pool 字节数是否匹配（需 `sub_230564` 第三参外层常量，未取到）。

## 2.4 MP4/XAVC 表（否证性结论）

- `stco/co64`：`0x2c6af4 udiv / 0x2c6af8 msub / 0x2c6b00 cmp` 强制 `payload%esize==0 && payload/esize==count`；
  `count=0x40000000` 需要 8 GiB 的 box，不可构造。
- `avcC/hvcC`：`sub_2a3dec` 先校验 `2<=剩余 && len<=剩余-2` 再 `alloc(len)+memcpy(len)`，无固定槽位。
- `stsd`：`0x28e2fc` 硬要求 `entry_count==1`。
- `trak`：无固定数组；但每个 8 字节空 trak 分配 184B ⇒ **约 24× 堆放大 DoS**（`0x2aa144`）。
- 可达性：`mpr::GetMovieProperties` → `IntegPlayGetRecordInfo` → demux，**不需用户播放**（索引/属性查询即触发）。

## 2.5 Expat 2.2.9 补丁差分（重要否证）

主会话独立复核了关键判定（见 [expat-diff/FINDINGS.md](expat-diff/FINDINGS.md) ✔ 标记）：

| CVE | 判定 | 关键指令 |
|---|---|---|
| 2022-25235 | 已回补 | `0x135b0` isInvalid2 先于 isNmstrt2 |
| 2022-25236 | 已回补 | `addBinding 0x4398` 内联 rfc3986 位掩码 |
| 2022-25313/25314 | 已回补 | 迭代版 build_model / 64 位计数 |
| 2022-23852 | 已回补 | `0xc6cc mov w4,#0x7fffffff` |
| 2022-40674/43680 | 已回补 | `0xba64 str xzr,[x19,#672]` |
| 2024-45490 | 已回补（真正补点在 `XML_ParseBuffer 0xc4bc tbnz w1,#31`） | — |
| 2024-45491/45492 | LP64 不适用 | `umaddl` 64 位 |
| **2023-52425** | **未回补** | `XML_Parse 0xc968 blr x4` 直调 m_processor，无 deferral —— **仅 CPU DoS，非内存破坏** |

可达性：`libmpr`/`libmintx` 均未导入 `XML_SetParamEntityParsing` 等 DTD/外部实体 API
⇒ 实体相关 CVE 在卡上 XML 路径本来就不可达。

## 2.6 最终判定（两轮合并）

**SD 卡构造 JPEG / ARW / HEIF / MP4 / XML，当前证据下均无法获得 root：**

1. **唯一已证写原语**是 HEIF 栈溢出（动态级验证、写值可控），但：
   - 写向上，本帧返回地址不可达；
   - canary 是第一道障碍且必触发；
   - 无 infoleak ⇒ 无法写回 canary ⇒ abort（可靠 DoS）。
2. 其余方向（JPEG/EXIF/XMP、ARW、MEDIAPRO、MP4、Expat）均无写原语，只余 OOB 读/CPU DoS/堆放大。
3. **升级路径只剩一条**：找到能回显栈/canary/堆指针的通道（infoleak 的三个 candidate-negative 项），
   或在 HEIF 写循环与 canary 之间找到不受保护的中转数据。两者本轮均未找到。

## 2.7 仍未做（下一轮候选）

- infoleak 三项未闭合：HEIF vtable `+0x50/+0x58` 转发、`GetPartialObject 0xe14cc`、`PublishPublicKey 0x3585b8`。
- `0x241464` 槽位搬移与 pool 常量匹配。
- MP4 `stsz payload==0` 缺口的下游消费证明。
- 完整 VM 内注入 `.HIF` 走到 `getRecordInfo`（本轮无脚本化注入路径，未执行）。
- NRT parser `sub_3022a0`（KLV）未审计。

---

# 第三轮：闭合剩余候选（2026-11-10 追加）

三个并行方向（infoleak 三项闭合、NRT/KLV、MP4 stsz 下游）+ 主会话两项自查（MEDIAPRO 槽位表、DMM 写候选）。
**全部闭合，结论不变：无 root 链；HEIF 仍是被 canary 门控的 DoS。**

## 3.0 一页汇总

| 方向 | 子报告 | 结果 |
|---|---|---|
| infoleak 三项闭合 | [infoleak2/FINDINGS.md](infoleak2/FINDINGS.md) | **全部否定**：HEIF vtable 16 槽不接触 get_if_t；GetPartialObject 三重钳位；PublishPublicKey 只回状态码；GetThumb 死代码。**HEIF 升级路径（canary 泄露）仍关闭** |
| NRT/KLV | [nrt-klv/FINDINGS.md](nrt-klv/FINDINGS.md) | **结构更正**：NRT 是 expat XML（`0x301720`→`0x306b34`），不是 KLV；36 键 DOM 派发、值全走 std::string；介质加载期 repair 扫描自动解析（`_Load→ProvisionalRepairM4→GetRecordInfoFromNrtMeta`，无用户交互）。仅 1 处 malloc 无 NULL 检查（DoS），**无写原语** |
| MP4 stsz 下游 | [mp4-stsz/FINDINGS.md](mp4-stsz/FINDINGS.md) | **有防护**：F1 的 box 层字段无读者；服务层读的是另一个解析器（`sub_2a2970`）的数据，条数被 `min(表剩余/esize, count)` 夹紧（`0x29f664..0x29f680`）；三层边界兜住 ⇒ **不是 OOB** |
| MEDIAPRO 槽位表 | [MAIN-VERIFY.md](MAIN-VERIFY.md) §5 | 构造 `0x240fc4`：槽位表恰为 **15002 项**（`new[0x1d4b0]`）；搬移最高访问 index 15001 ⇒ 在界内。**闭合** |
| DMM 写候选（新） | [MAIN-VERIFY.md](MAIN-VERIFY.md) §6 | `_set_raw_main_decode_param 0xebcac` 的 `memcpy(DMM, ptr, len)` 无 canary，len 唯一文件驱动写入者是 `app_arw::get 0x34adfc`（tag 0x2010 无 clamp）——但 **app_arw 类在本固件从未实例化**（vtable 0x426b20 无任何安装点）⇒ 不可达；卡上文件该字段为默认 0，`0xebbc8` 零检查直接跳过。**闭合** |

## 3.1 本轮要点

1. **最有希望的"无 canary 堆写"被否证**：`app_arw::get` 把 TIFF tag 0x2010 的未钳制 count 写入
   `get_if_t+0x368`，随后被 `memcpy` 进固定 DMM 缓冲——若可达即线性堆溢出。但 app_arw 是共享代码库的
   拍摄侧类，本构建**无构造点**（vtable 无安装、无直接调用、无 GOT 持有者，四重证据）。
2. **NRT 可达性被证实且范围扩大**：不是 dead code——`mpr::_Load` 的 repair 扫描在**媒体加载期**
   自动解析卡上 MP4 的 NRT XML（无用户交互）。解析面是 expat + std::string DOM，Expat 补丁状态已在
   第二轮判定（内存破坏类全回补）。剩余风险只有 1 处 `malloc` 无 NULL 检查（DoS）。
3. **MP4 stsz F1 关闭**：上游把 box 层解析器（`sub_2c66f4`）和服务层解析器（`sub_2a2970`）混为一谈；
   服务层的条数在 `0x29f664` 被 `min(表剩余/esize, 声明 count)` 夹紧，`payload==0` ⇒ count=0 ⇒ 服务直接返回。

## 3.2 三轮累计最终判定

**SD 卡构造 JPEG / ARW / HEIF / MP4 / MEDIAPRO.XML / NRT XML，在当前固件（35020_04.2026041302）上均无法获得 root：**

| 面 | 写原语 | 门控 | 后果 |
|---|---|---|---|
| HEIF 栈写（0x33448c，动态级验证，写值文件可控） | 有 | stack canary（写向上，本帧返回地址不可达；无 infoleak） | 可靠 DoS |
| 其它全部方向 | 无 | — | OOB 读 / CPU DoS / 堆放大 / 崩溃 |

**升级路径（两轮均未找到）**：
1. canary/栈/指针 infoleak —— 三轮共审计 6 条通道（PTP 属性/日志/写卡/GetPartialObject/PublicKey/GetThumb），全部被钳位、加密或死代码挡住；
2. 不经 canary 的堆写 —— 本轮 DMM 候选因死类不可达；MP4/MEDIAPRO/NRT/exFAT 的堆面均有界或只破坏元数据。

## 3.3 剩余未决（如需第四轮）

- `_TransferStillFile`/`EditMovie` 的外部（appFw/libIMDB 之外）触发者未定位——NRT 解析虽经 repair 链可达，但 EditMovie 线程入口的完整生命周期未跟。
- `0x241464` 搬移在 pool 对象数 > 15002 时的行为（理论上 pool_bytes/0x5e8 上限由分配侧决定，未取到外层常量；但槽位表与门控一致，风险极低）。
- 解码后图像内容侧信道（越界字节影响输出像素）——理论方向，未验证。

---

# 第四轮+第五轮：SIDB 写原语（2026-11-10 追加，2026-11-11 修正）

审计在 SIDB 路径发现并用原指令验证了一个可控偏移的记录写原语。该证据把结论从“没有 SD 可控写”提升为“存在预利用原语”，**不证明自动 repair 已真实消费恶意记录，也不证明 GOT 劫持或 root 命令执行**。最新结论见 §6。

## 4.0 一页汇总

| 方向 | 子报告 | 结果 |
|---|---|---|
| **SIDB 数据库** | [sidb/FINDINGS.md](sidb/FINDINGS.md) + [sidb/LAYOUT.md](sidb/LAYOUT.md) + evidence/exploit/ | **写原语成立**：合法 DB 可由 harness 验证；32 位回绕可将记录写落到媒体池外。自动 repair/真实卡消费及命令执行未证（详见 §6） |
| 卡上配置文件 | [thumbcfg/FINDINGS.md](thumbcfg/FINDINGS.md) | LUT/GRIDLINE/SCENE/设置导入全有界、均需用户菜单；1 处栈 OOB 读（LUT 行缓冲无 NUL） |
| libSysDef | [sysdef/FINDINGS.md](sysdef/FINDINGS.md) | 纯数据表库（.text 仅 404B）；S6 堆 OOB 写仅在 /dev/mem 调试通道可达，与卡无关 |
| EditMovie 生命周期 | [editmovie/FINDINGS.md](editmovie/FINDINGS.md) | 用户多步触发（非自动）；UpdateNrtFile 写回经序列化器，初步无 infoleak-to-card |
| MEDIAPRO 槽位/pool | [MAIN-VERIFY.md](MAIN-VERIFY.md) §5/§7 | 槽位表恰 15002 项在界内；pool_bytes 只影响容量不参与写几何——闭合 |

## 4.1 SIDB：指令级验证范围

**静态输入路径**：卡上 `PRIVATE/DATABASE/DATABASE.BIN`（10 MiB；16B magic 是 `.rodata` 常量；校验和可离线回填）与满足 repair 解析门的真实 MP4 是候选前提。指令级 harness 用 Fsys stub 验证 DB Load，不等于整机从卡读取或 repair 消费。

**静态触发路径（未在整机动态到达）**：`mpr::Load 0xd6cc4 → _Load 0xdf8a8 → sidb::Load`；repair/Update 的调用链在反编译中可达，但本次 QEMU 的原 Fsys Mount 未成功，故不能写成已实触发。

**写原语**：
```
Update 0x210f00 → ConvRecordInfo2RecordStructure 0x20f900
  → sub_1f2a78 0x1f2a78（路径字段 ×4）
     → SearchStringRecord 失败（DB 构造使然）
     → CreateStringRecord 0x1f2248
        0x1f23d0  mul w0, w24, w0        ; (u32)(idx × recsize) ← idx=FindNextIndex 位号%count、recsize=hdr+0x30
                                      ;   count@0x44 / recsize@0x30 均无校验 ⇒ 任意 32 位偏移
        0x1f23fc  __strncpy_chk(gp_db+0x10000+off+10, 路径, ≤148, 0x94)   ; 只限段内 148B，不限基址
```
- idx 来自 `FindNextIndex 0x1e9cd0`（`udiv/msub` = 位号 % count）——**全新槽位，与目标处是否存在合法记录解耦**；
- 内容 = 媒体文件路径（去盘符，≤148B，文件名可控，NUL 终止）。

**几何（12 个真实 guest RAM 样本离线页表读回，未起新 VM）**：
- 卡恒映射 `gp_db[1]`（10 MiB `posix_memalign` 页对齐池；伪槽 gp_db[0] 是 malloc 小块不可达）；
- `libmpr_base − gp_db[1] = 0x61de8000`（1.53 GiB，10/12 样本；极差 40 MiB）；
- **libmpr `.got.plt`（partial RELRO 可写）恒在 32 位回绕窗口内，方向向上**；
- libmpr PIE + 无 PAC/BTI；进程 root。

## 4.2 升级后的总结论

| 项 | 判定 |
|---|---|
| SD 卡 → 自动触发（无用户交互） | **静态调用路径**（媒体装载代码调用 Load/repair）；整机无交互动态触发未验证 |
| 可控偏移堆写（无 canary） | **成立**（窗口 = gp_db[1] 向上 4 GiB，含 libmpr GOT） |
| 内容可控 | **受限**：写入内容来自路径字段，最长 148B 且 NUL 终止；没有证明可在真实消费者中写入有效 `system` 地址字节序列 |
| 稳定瞄准 | **未闭环**：样本中的媒体池/`libmpr` 相对偏移有方差；不能据此报单发成功率 |
| 写什么值到哪个槽 | **已在主机端选定并验证**：`strnlen@GOT 0x42d4b0` 写入 6 字节目标地址（marker 与 libc `system` 各一次，见 E-010）；整机真实消费者链未验证 |
| 当前最高已证后果 | **主机端指令级：写原语 + GOT 槽改写 + PLT 分派到目标入口**；`system()` 语义完成与 root 输出未证 |

前三轮对 JPEG/ARW/HEIF/MP4/MEDIAPRO/NRT/exFAT/expat 的否定结论**不受影响**；
HEIF 栈写（canary 门控 DoS）与 SIDB 字符串记录写原语并存；SIDB 自动 repair 与 GOT 控制流利用在整机上仍未动态验证（主机端指令级结果见 E-010）。

## 4.3 后续验证顺序

当前阻塞、分层证据和重跑条件统一见 [§6.4](#64-隔离-qemu-结果与后续条件)；旧的 GOT 枚举/部分覆盖假设不作为已验证利用结论。

---

# 第六轮：SIDB 写原语与命令执行链复核（2026-11-11 更新）

先前将 `0x3e6 → 0x2df → strnlen@got → system` 描述为“完整武器化配方”的结论过强。本次复核发现两项文件解析门尚未由该配方跨越；指令级 harness 验证的是 SIDB Load 和字符串记录写入原语，不是 repair 或命令执行。隔离 QEMU 已尝试挂载双分区虚拟 SD，但原 Fsys Mount 返回错误，故动态链未到 SIDB。

## 6.1 已核事实与边界

| # | 事实 | 证据 / 边界 |
|---|---|---|
| 1 | `sidb::Load` 接受构造的合法 DB；magic、校验和与负对照由原指令 harness 检验 | [e2e/HARNESS.md](sidb/e2e/HARNESS.md)；Fsys 在此为 harness stub，不是整机卡读回 |
| 2 | `sidb::CreateStringRecord` 使用无界 `recsize` 几何，32 位乘法回绕可使写地址落到媒体池外；原指令逐字节命中预期位置，包括 `.got.plt` 区域 | 写原语成立；写入内容仍受记录路径字符串与 NUL 终止约束 |
| 3 | `strnlen@got` 与 `system` 的符号偏移可静态定位；媒体池与 `libmpr` 的相对地址存在样本方差 | 不等于运行时绝对目标对每次启动确定；当前没有证明数据库字节可在真实消费者链中写出有效 `system` 指针 |
| 4 | 原 README 的字段 `0x3e6`、`0x2df` 不能直接作为已闭合链条 | 前者须通过 MP4/NRT 记录信息解析门，后者须通过 still-play 文件解析门；未验证该字段组合能被各自消费者接收 |
| 5 | `0x1d8 → 0xd1` 是静态上可继续测试的 type-2 替代几何 | `0xd1` 必须同时满足合法媒体路径与 shell 输入语义；尚无动态消费者证据 |


## 6.2 原配方复核

旧配方把 `0x3e6` 写入和 `0x2df` 二次触发视为同一条可消费记录。复核原调用者后发现：

- `0x3e6` 的候选记录信息要先经过 MP4/NRT 解析门；不能仅靠 DB 内有该字符串就令 `mpr::GetRecordInfo` 接受。
- `0x2df` 还要经过 still-play 文件解析；“字符串记录已写入”不等于该记录随后会被该消费者打开。
- 即使 `strnlen@got` 被改写，写入字节必须形成有效目标地址；路径字段、记录头、强制 NUL 和运行时基址关系仍需按真实消费者验证。

因此 `0x3e6 → 0x2df → system()` 目前**不是已成立配方**。`0x1d8 → 0xd1` 是静态替代路线：记录类型与 repair 接受条件相容，但 `0xd1` 的媒体路径与 shell 输入双重语义未验证。公式与自检记录见 [DB-NOTES.md](../../../a7m5-qemu/runtime/research/sd-sidb-validation/DB-NOTES.md) 和 `select32-helper-selfcheck.json`。

## 6.3 累计判定（2026-11-11 修正）

**结论：SIDB 任意偏移字符串记录写原语成立；“插卡即 root 命令执行”未证，报告旧配方结论撤回。**

| 环节 | 状态 |
|---|---|
| 插卡触发 `mpr::Load → sidb::Load → repair → Update` | 静态调用路径存在；整机自动触发未验证 |
| 数据库合法性与 `sidb::Load` | 指令级 harness 通过构造 DB 和校验；Fsys 为 harness stub，不是整机卡读回 |
| `CreateStringRecord` 越界/回绕写 | 指令级逐字节验证，包含 GOT 落点；成立为写原语 |
| 原配方前置解析门 | 未闭合：MP4/NRT 与 still-play 两个消费者约束未跨越 |
| `strnlen@got → system` | 符号偏移已定位；主机端已验证槽改写与 PLT 分派（E-010），整机真实输入下的改值与二次调用未验证 |
| **`Update` 的 uniqueId 索引门 / 真实 GOT** | root0 的 `0x45020000` 返回 `0x403`，不进入 `Conv/Create`；root1 + 32 位回绕/位图填充已把完整 `0x00007ff7652598` 写入**真实** `strnlen@GOT`，`Update` 返回 0，真实 `strnlen@PLT` 分派到该地址、`x0="id"`。换真实 libc 后 `system` 入口执行到 `+4`，随后因 loader 数据未映射崩溃；**真实 fork/exec、uid=0 未验**。`S-34` 记录头会覆盖前驱 GOT 槽。详见 [sidb/UPDATE-GATE.md](sidb/UPDATE-GATE.md) |
| **guest GOT → system** | 测试程序在 M5 QEMU guest 中直接写真实 `strnlen@GOT` 到 guest `system`，`busybox cat /proc/self/status` 输出 `Uid: 0/Gid: 0/CapEff: 000001ffffffffff`，`GG_RC=0`；**入口是测试程序直接写 GOT，不是 SD/DB/Update**。详见 [sidb/GUEST-GOT.md](sidb/GUEST-GOT.md) |
| **guest Update → system** | 测试程序在 guest 内构造 DB、设置 SIDB 状态并调用真实 `Select/Update`；`Update` 返回 0，真实 `strnlen@GOT` 变为 `0x7ff7e99598`，`system` 执行 `busybox cat /proc/self/status`，取得 `Uid: 0`，`GG_RC=0`。**DB/状态由测试程序提供，不是 SD/Fsys 自动 repair**。详见 [sidb/GUEST-UPDATE.md](sidb/GUEST-UPDATE.md) |
| **guest Load → Update → system** | 测试程序用 Fsys stub 让真实 `sidb::Load` 读取内存 DB，`LOAD_RET=0`；随后 `Select/Update` 改写真实 GOT，`system` 取得 `Uid: 0`。为同时通过 Load/Update，先 Load `count=3` 小 DB，成功后再改 count/位图；**不是卡上 DATABASE.BIN 自动 Fsys/repair**。详见 [sidb/GUEST-LOAD.md](sidb/GUEST-LOAD.md) |
| **QEMU 文件后端真实 Fsys** | `a7m5-qemu2` 内 `Fsys_Mount rc=0 drive=A`、`Fsys_Open/Read` 镜像 DB、`sidb::Load=0`；镜像 DB 即 root1/got3，程序只按运行期 base/system 修补目标/count/位图，`Select/Update=0`、真实 GOT→system、`Uid: 0`。挂载仍依赖 seed 模块 + padding `LD_PRELOAD`。详见 [sidb/QEMU-MOUNT.md](sidb/QEMU-MOUNT.md) |
| `system()` 命令副作用 / `id` 输出 | **未发生 / 无证据** |
| 隔离 QEMU 原 Fsys | 原模块可加载；`Fsys_Init rc=0`，当前 probe 首次 `Fsys_Mount("/dev/mmca",0x100)` 返回 `0x80010002`；未到 `Fsys_Open/Read` |

单次静态样本中的基址命中比例不是稳定运行成功率，不应作为利用率估计；没有实测 `id` 输出，不得将命令执行标为成立。

## 6.4 隔离 QEMU 结果与后续条件

- 虚拟 SD 镜像为 MBR 双分区：FAT32 拍摄卷 + ext2；只在本地 QEMU 使用，不接真卡/真机。
- 挂卡轮中原 `mcmn_drv/mmc_drv` 加载成功，`mcmn_init` 与 `Fsys_Init` 返回 0；现有 probe 使用 `flags=0x100` 首次 Mount，返回 `0x80010002`，未达 `Fsys_Open/Read`、SIDB 或命令副作用。
- 原 M5 `IFSYS_Mount` 参数解析器将文本选项 `grec` 映射为 `0x100`，故旧探针的首次挂载选了录像标记。**已实测验证该假设不成立**：同一虚拟卡、同一原驱动、同一探针仅把首次挂载改为 `flags=0`，结果仍为 `0x80010002`（run `flags0-20261111-095610-82636`，console `5442085e…`）。
- 随后又否掉两个假设（均实测）：① 文件后端：`EXISTMEDIADRIVER(0x1f)=0` 后 `/image_mmca` 被成功打开（fd=5）、dummy 几何检查通过（`sectors=81920 < 0x2000000000/512`），但 `Fsys_Mount` 仍返回 `0x80000000`；② MMC 介质 seed：给自有 backup 模块加 `seed_media` 写 `0xf9000855/56=1`，内核日志确认生效，但 `0x80010002` 与 0 条 SDHCI 命令均不变（run `flags0-20261111-101755-456787`，console `2b2cf0ae…`）。
- 该轮首次取得驱动侧证据：`/dev/mmca-char` 上 `req=0xfb → out=0,0`、`req=0x1 → out=0xffffffff`（两行都报 `errno=2`），且 `qemu.log` 中 **零条 `sdhci_send_command`**。即挂载在 MCMN 介质存在检查阶段失败，主机侧从未向卡发过命令；失败不在 Fsys 参数、也不在卡内容。
- 无卡对照不是有效的 Fsys 负对照：运行 `20261111-014512-732597` 在模块初始化阶段发生 DABT，PC 为 `mcmnd_mediaclk_arch_init+0x48`，尚未调用 `Fsys_Init/Mount`。M5 原指令向 `0xfc5e14e4` 写 `0x1000`；当前 QEMU 将 `tolerant-reset` 绑定到是否存在 SD drive，挂卡时该 reset 写被忽略，无卡时被拒绝并引发 abort。此结果不能解释 `0x80010002`。
- A7C2 早期 `.img` 路线是复制镜像为 `/image_mmca` 并切到文件后端，不是 MMC `-drive`。M5 原库也含 `/image_mmca`、`EXISTMEDIADRIVER` 与 dummy-file 路径，但两机库 SHA 不同；M5 参数表中 `EXISTMEDIADRIVER` 是 id `0x1f`，而 A7C2 使用的 id `0x69` 在 M5 是另一项。文件后端是待验证的替代路径，未宣称已移植或通过。
- 新 VM 仍受预算门阻止已解除：清理回收 23.27 GiB 后可用 `77,203,345,408 B`，最小 1 GiB SD run 需 `70,866,960,384 B`，余量 `6.34 GB`；本轮已实际启动并完成一次探针运行。15 份历史 failure RAM 逐项核 SHA/inode/QMP 退出/无活引用后尝试 `fallocate --dig-holes`，均无可回收零块，回收 `0 B`，未删除。
- 后续：`req=0x1`/`0xfb` 的 ioctl 语义、`0x80010002` 与 dummy 路线 `0x80000000` 的确切返回分支均未定位；卡检测所需的 MMC 辅助窗口/供电模型未闭合，未按指令证据修改 QEMU。一次给观察库加 `mcmn_drv_checkmediaexist`/`mcmn_drv_open` 包装的尝试因猜测 ABI 导致 guest SEGV，已全部撤销（观察库 SHA 回到 `d7c90be8…`）。

## 6.5 本轮产物

- [sidb/TARGETS.md](sidb/TARGETS.md) 与 [sidb/e2e/HARNESS.md](sidb/e2e/HARNESS.md)：静态目标普查和指令级 harness 边界。
- [sidb/UPDATE-GATE.md](sidb/UPDATE-GATE.md)：`sidb::Update` 的 uniqueId 低 17 位索引门；root0 的旧 32B 路线返回 `0x403`，root1 可进 `Create` 但载荷被截断（2026-11-11）。
- [sidb/GUEST-GOT.md](sidb/GUEST-GOT.md)：M5 QEMU guest 内真实 GOT → `system()` 已执行并取得 `Uid: 0` 回执；但入口是测试程序直接写 GOT，不是 SD/DB/Update 自动链（2026-11-11）。
- [sidb/GUEST-UPDATE.md](sidb/GUEST-UPDATE.md)：M5 QEMU guest 内测试程序构造 DB，经真实 `sidb::Select/Update → CreateStringRecord` 改写真实 `strnlen@GOT`，`system` 执行并取得 `Uid: 0`；DB/状态仍由测试程序提供，不是 SD/Fsys 自动链（2026-11-11）。
- [sidb/GUEST-LOAD.md](sidb/GUEST-LOAD.md)：guest 内 `sidb::Load` 接受测试 DB（Fsys 为 stub），随后 `Select/Update → GOT → system` 取得 `Uid: 0`；先 Load 小 DB 后改 count 供 Update，不是卡上自动 Fsys/repair（2026-11-11）。
- [sidb/QEMU-MOUNT.md](sidb/QEMU-MOUNT.md)：`a7m5-qemu2` 内文件后端已 `Fsys_Mount rc=0`、`Open/Read` DB magic 成功；依赖 guest seed 模块 + padding `LD_PRELOAD`，不是无补丁原库（2026-11-11）。
- [`sd-sidb-validation`](../../../a7m5-qemu/runtime/research/sd-sidb-validation/)：双分区镜像、DB 生成器、自检、MMC/Fsys 探针、原始日志与存储账本。
- [`sd-sidb-ram-cleanup-20261111`](../../../a7m5-qemu/runtime/research/sd-sidb-ram-cleanup-20261111/)：此前唯一 RAM 快照回收零块并逐项 SHA/identity 读回的收据。
- [`sd-sidb-budget-20261111`](../../../a7m5-qemu/runtime/research/sd-sidb-budget-20261111/)：另 15 份历史 failure RAM sparsify 收据（实际回收 0 B）、flags=0 probe 的 GLIBC_2.17 构建收据；新 VM 未启动。
- [QEMU scope](../../../a7m5-qemu/report/2026-11-06-a7m5-bringup/scope.md) 与 [QEMU timeline](../../../a7m5-qemu/report/2026-11-06-a7m5-bringup/timeline.md)。

## 6.6 Evidence → Finding → Path

**Scope**：`auth=user-authorized local firmware/QEMU analysis`；`in_scope=ILCE-7M5 image, project QEMU and virtual SD image`；`network_profile=none`。详细范围与禁止项见 [scope.md](../../../a7m5-qemu/report/2026-11-06-a7m5-bringup/scope.md)。真实相机、真实 SD 和物理盘写入均不在范围。

**Evidence**

| ID | source_ref / artifact_path | repro_command | content_hash / observed |
|---|---|---|---|
| E-001 | `sidb/e2e/HARNESS.md`；`runtime/research/sd-sidb-validation/DB-NOTES.md` | `cd final/a7m5-re/report/2026-11-10-root-vuln/sidb/e2e && ../dynamic/work/.venv/bin/python harness.py --all`（主机 unicorn harness；不启动 VM） | HARNESS `495927caf7f61bc09057239386f57a7706b6004adb482b44563ab58c947a9bd6`；DB-NOTES `99f90e472eae4e1ae9dbc5c9d5368992b72edb7c924ae26347632aa400863665` |
| E-002 | `sidb/evidence/exploit/dec_0x1f2248.c`；`dis_0x1f2248.txt` | 静态反编译与原 AArch64 汇编对应；库身份见目标身份表 | decompile `53a576154354649c391eb893795cde4f111f751bc287b29f4567483e397c1182`；disassembly `8ba0409a91889ea8af9a6824b488890eb9a0a217402e2ad5e179e1a5f66a6563` |
| E-003 | `final/a7m5-qemu/runtime/runs/20261111-005152-746588/console.log`、`shutdown.json` | 隔离 QEMU root probe；serial 输入/输出和启动合同均在 run 目录 | console `86f91cf159ff2605dd10e5ffd512484764a44b7fbda4c1e258189e599d94aab9`；`Fsys_Init=0`、Mount=`0x80010002`、QMP quit rc=0 |
| E-004 | `runtime/research/sd-sidb-validation/gcrg-mmio-evidence.txt`（节选自同目录 run `20261111-005007-239277/qemu.log`） | 从全局 `memory_region_ops_read/write` trace 按 `0xfc5bf080` 提取 | excerpt `2750706a4160bd4b0bcd291dc474f242607799c1333781617940f4e61461e9aa`；原始 qemu.log SHA `85319bb41f87c240984915119658917e86e988f2280047008716ed2f27b08812`；旧 generic backing 写 update bit 后持续读回 2 |
| E-005 | `runtime/research/sd-sidb-validation/root-fsys-minimal.log` | `A7M5_SD_IMAGE=... python3 -B tools/a7m5.py boot --app ...`；预算拒绝该次重跑 | `0d7f852f079ad49ece26b7a2eb6e966f42e50c972a405c64056c0551bb7b9ed6`；只证明受空间门阻塞 |
| E-006 | `runtime/runs/20261111-014512-732597/{console.log,launch.json,shutdown.json}`；`runtime/qemu/qemu-11.1.2/hw/arm/virt.c`；`runtime/qemu/qemu-11.1.2/hw/timer/cxd90201.c`；M5 `mcmn_drv.ko` | 无卡负对照；VM 在 `mcmn_drv` 初始化时 DABT，QMP 正常 quit | console `37708d4f1eda8d75a26ffdb72f4af02ad15eae8c40d28cabc85801d9b9d2010b`；launch `d83476b990c85faa7af8317a467dc88e1ec4c4af1c45a73efeb92ca9f3fba01e`；shutdown `e95afbb611ba7e331206a03d365176d9a5bf3e324b9e92531b8bd06dfa649594`；`mcmn_drv.ko` `c9b5d18668b55080107dd48fc6aac60a4fa8c697efb5706c5df3523fb72e3156`；`virt.c` `9218c27bb703f7ba79f020ce2939f83836818b5c848026435f39a66c72c2993b`；`cxd90201.c` `d2f7317c908033135fc76aaae1f2d0ed88d511d14e874ecf717525892d1ca8e2`；无 Fsys 负对照证据 |
| E-007 | `runtime/research/sd-sidb-budget-20261111/{run-flags0.py,flags0-run.md}`；`runtime/runs/flags0-20261111-095610-82636/` | 隔离 QEMU 首次 Mount `flags=0` 实测（gzip+base64 分块注入，guest 逐项 SHA 读回） | 探针 `dcfbf7c6…`、driver `4cf9cdb7…`；console `5442085e…`；`sd-fsys-probe.txt` `6ec2a385…`；mount rc `-2147418110`、`sdhci_send_command` 0 条 |
| E-008 | `runtime/research/sd-sidb-budget-20261111/{plan.json,preflight.json,operations.jsonl,summary.json}` | 15 份已停止历史 RAM 的全引用/完整 SHA 检查与 `fallocate --dig-holes` | summary `dd742bd202f7f868ded9f7cc7c7ec6b955d2f043282a3569558a92180734db52`；15/15 内容读回通过；回收 `0 B` |
| E-009 | M5 `libInfraMediaCommon.so`、`libInfraFsys.so` 与 `IFSYS_Mount` 反汇编 | 参数表/option parser 静态检查；不运行原库 | MediaCommon `8470f40d17fd1db022d8ff5ba38485a521df8a5dabe1ece4c940257ce78d1472`；Fsys `7419d0e3970bbfdd8896d032d30062af8f7d9e3f594c9eddb9199b18842f8d0e`；M5 id `0x1f=EXISTMEDIADRIVER`，M5 id `0x69=DBG_DRV_DUMMY_RM2_SECTORS` |

**Findings**

- **F-001** — severity: high（内存破坏原语）；category: vuln；status: validated；evidence_ids: `[E-001, E-002]`；confidence: high；location: `libmpr.so`, `sidb::CreateStringRecord 0x1f2248`。原指令存在由 DB 记录几何控制的越界/回绕写；目前只证明写原语，不等于可控指令执行。
- **E-011** — QEMU 侧零到达（2026-11-11，只读检索全部 `runtime/runs/`；**首版统计有误，已按 run 更正**）：共 **20 个 run** 起跑了 Fsys 探针，其中 **16 个**各报 1 次挂载返回值、**全部失败**——`12 × -2147418110`（`0x80010002`：10 次 `flags=0x100` + 2 次 `flags=0`）与 `4 × -2147483648`（`0x80000000`，全部文件后端 `flags=0`）；另 **4 个在挂载前中止**（`ap-batch-v79-20261111-001313/001841/002225` 三次 serial 命令超时停在 `before_mcmn_init`，`filebe-20261111-100917-414374` 在 `SD_FSYS_INIT rc=0` 之后探针自身 SEGV、`result.json` 为 `serial command timeout`）。首版把 34 行文本（16 个 `console.log` + 12 个 `result.json` 副本 + 6 个 `sd-fsys-probe.txt` 副本）当成 34 次尝试、并写成 `18/16` 分布，**口径错误已更正**；按 `--glob console.log` 每 run 1 条统计得到上面的 12/4。`filesystem_ready=1` 全库 **0 次**（`=0` 135 次）。检索 `sidb::Load`、`repair`/`RepairM4`、`CreateStringRecord`、`0x1f2a78`、`strnlen`、`strncpy`、`42d4b0`、`uid=0` 全部**零命中**；`sidb` 的 408 处命中分三类：线程名 `MPR sidb Callba` 158 次、host 侧字段 `sidb_instance_identity_consumed` 215 次、`sd-sidb-validation/*.img` 路径串 34 次，**均不是 Load**。数据库路径只作为探针参数出现过 1 次（`filebe-20261111-100304-664128`，且被 80 列换行拆成 `DATABASE.BI`+`N`；该 run 挂载同样失败、未 open）。因此 E-010 的槽改写与分派结论**只属于主机端 unicorn 仿真**（`weaponize.py:113` `Uc(UC_ARCH_ARM64, …)`，全文件无 QEMU/`Guest`/`subprocess` 调用），QEMU 里从未读到卡上数据库文件。
- **E-010** — 槽改写指令级验证（2026-11-11）：`sidb/e2e/weaponize.py`（sha `bb21ba06…`）+ `logs/weaponize.json`（sha `70ad809f…`）。libmpr 映射到 `0x7f2a3b4c0000`，`recsize=0x622054a6`/`idx=1`，原指令 `sub_1f2a78 → CreateStringRecord` 把 `strnlen@GOT`（`基址+0x42d4b0`）从 `50 01 00 60 00 00 00 00` 改写为 `d0 70 6e 5d 3c 7f 00 00`，**完整 8 字节**等于目标。随后**单独**从真实 `strnlen@plt` 桩（`0x7f2a3b5551c0`）起跑一次分派测试（命令串与寄存器由 harness 写入，非原业务调用点自然继续），PC 落 `0x7f3c5d6e70d0`、`x0`→`id`。第二 stage 把落点换成真实 libc-2.31（sha `69128523…`）`+0x40598`（符号表 `system@@GLIBC_2.17`），PC 落 `0x7f5a6b800598` 并执行到 `+4`；随后**实测**未映射读 `addr=0x0`/`size=8`/`pc=LC_BASE+0x40018`，原因是 harness 把 libc 的 15 个未定义符号置 0（含 `__stack_chk_guard` 槽 `+0x16ded8`），**不是分派失败**。独立核查（reviewer，2026-11-11）：C1/C2/C4/C5 支持，C3 收窄为「该 PLT 桩分派」，并指出首版把 `strnlen`/`strncpy` 称为“真实”不准确——它们仍是桩，真实的只有 PLT 指令。
- **F-002** — severity: high；category: vuln；status: confirmed_static_plus_instruction_level（整机未证）；evidence_ids: `[E-001, E-002, E-010]`；confidence: high；location: `mpr::_Load` / `sidb::Load` / repair / `strnlen@got`。**分三层记账**：① 任意偏移写原语 = 原指令成立（B1/B1.5）；② **GOT 控制流劫持 = 新增指令级成立**（B3/B3b）：把 libmpr 映射到高地址后，原指令写入把**该库自己的** `strnlen@GOT(0x42d4b0)` 改写为指定 6 字节地址（`recsize=0x622054a6`、`idx=1` 全部来自攻击者 DB），随后经真实 `strnlen@plt` 桩做一次分派测试（非原业务调用点自然继续），PC 落到目标地址、`x0` = 可控字符串；落点换成真实 libc `+0x40598`(`system`) 时 PC 落在 `system` 入口并执行到 `+4`。③ **`uid=0` 命令副作用 = 未证**：harness 无内核，`system()` 的 `fork/exec` 无法推进；仍需整机越过 `Fsys_Mount`。另记一条真实副作用：payload 前 10 字节记录头会覆盖目标槽前驱。
- **F-003** — severity: n/a_re；category: other；status: candidate；evidence_ids: `[E-003, E-004, E-005, E-006, E-007, E-008, E-009]`；confidence: high；location: M5 QEMU MMC/Fsys test path。挂卡 probe 的 `0x80010002` 仍未解；首次传入的 `0x100`（`grec`）已被实测排除为原因：`flags=0` 得到相同错误码。无卡对照在 MCMN init DABT，不能说明 Fsys 无卡错误。新证据把失败点定位到 `/dev/mmca-char` 的 `req=0x1` 返回 `0xffffffff` 且主机侧零条 SDHCI 命令，即 MCMN 介质存在检查阶段。此为未完成测试链，不是漏洞否定证据。

**Path**

- **P-001** — title: SD card to SIDB (incomplete callflow)；path_type: callflow；start: virtual two-partition SD image；goal: proven `system()` and `uid=0` output。
  1. QEMU attaches a virtual MMC image — evidence: `E-002` — finding: none。
  2. Original `mcmn_drv/mmc_drv` load; original `mcmn_init` and `Fsys_Init` return — evidence: `E-003` — finding: none。
  3. 已执行的 Fsys Mount 先使用 `0x100`（M5 `grec`）、后改为 `0`，两次均返回 `0x80010002` —— evidence: `E-003,E-007` — finding: `F-003`。
  4. 失败发生在卡访问之前：`/dev/mmca-char` 的 `req=0x1` 返回 `0xffffffff`，`sdhci_send_command` 为 0 —— evidence: `E-007` — finding: `F-003`。
  5. 无卡对照在 MCMN 驱动初始化期因 QEMU timer reset model abort，未到 Fsys，不能作为 Mount 对照 — evidence: `E-006` — finding: `F-003`。
  6. SIDB Load/repair 在整机上仍未动态到达；GOT 劫持与 `system` 入口改在指令级闭合 — evidence: `E-001,E-002,E-010` — finding: `F-002`。
  Residual risks: the static write primitive remains security-relevant; the full command chain is untested; file-backed Fsys is only a candidate route.

**Timeline 摘要**：2026-11-10，主机原指令 harness 验证合法 SIDB Load 和记录写原语；2026-11-11，M5 QEMU 挂载双分区虚拟 SD，原驱动及 Fsys 初始化完成但 Mount 返回 `0x80010002`；同日 QEMU 无卡对照在 MCMN timer reset 写入处 DABT，确认为无效 Fsys 对照；随后整树清理回收 23.27 GiB 解除预算门，实测 `flags=0` 首挂仍为 `0x80010002`，且取得 `/dev/mmca-char` ioctl（`req=0x1 → 0xffffffff`）与零条 SDHCI 命令，将失败点定位到 MCMN 介质存在检查。详细 QEMU bring-up 事件见 [timeline.md](../../../a7m5-qemu/report/2026-11-06-a7m5-bringup/timeline.md)。


---

# 第七轮：真机取证 + v6 卡（2026-11-11，m5card 专题）

本会话在 [m5card/](m5card/) 推进 F-002 第③层（整机/命令副作用）的证据，未改变前六轮任何判定：

| 项 | 相对第六轮的推进 | 证据 |
|---|---|---|
| 整机在体修复 | **实证**：真机插卡 repair 链已两次运行——插入1 把 DATABASE.BIN 扩写落盘 1.76GB（Register 路径+Flush）；会话H 建了 WAV 目录（PRM4 的 MakeM4RootSubFolder）| m5card/DEVLOG.md（卡面 sha256/mtime 取证）|
| 修复硬门 | MEDIAPRO.XML 解析成功是 PRM4 的前置门（sb_mediaProLoaded）；A7C2 写的 XML 会被 M5 拒绝 → 伪造 M5 版 XML（systemId=A0CC2BFFFE3EC99F）已实证过门 | DEVLOG v4 节 |
| Update 触发条件 | PRM4 五标志+只读比较的完整门模型（w28 第二入口）；v5"六字段全匹配→静默跳过"已由 flagdump 实测推翻/修正（五标志真实偏移 0xd0/0x1d7/…） | DEVLOG v6/v7 节 |
| 写载体升级 | 字符串载体（E-010 的 6 字节部分覆盖）弃用（len<11 补丁+4GiB 越界）；改 **CreateArrayBinaryRecord 32B 数组载体**，data[1..8]=完整 system 指针，同几何落 strnlen@got | m5card/build_card.py + verify2.py |
| 槽序修复 | ConvW 五槽循环 SUB→THM→**NRT**→MAIN→WAV：v5 曾因 NRT 被 PRM4 补成 XML 路径而必败（写后第一笔 strnlen 实参=XML）；v6 让记录自带 NRT=触发串（rec[0x52]=2）修复 | m5card/test_v6.py 事件序 + glm-5.3 审查 P1-P4 |
| 第③层（system 命令副作用） | **仍未证**——与第六轮判定一致；v6 诊断卡（触发名 sleep 40;reboot）待真机测试，判定树见 m5card/README §4.3 | m5card/README.md |

与前六轮的关系：漏洞本体、几何、GOT 目标与第六轮一致；本轮提供的是第六轮缺失的整机在体证据与触发门模型。QEMU 侧 F-003（Fsys_Mount 0x80010002）未继续，真机路径已绕开该阻塞。
