# A7M5 infoleak 第二轮：三个 candidate-negative 闭合

日期：2026-11-10　方向：infoleak（并行 worker，承接 `../infoleak/FINDINGS.md`）
方式：**只读静态反编译 + 原指令核对**。未运行 VM/真机，未构造测试文件，未修改固件。
目标：`final/a7m5-qemu/runtime/original-usr/`（AP 用户态，root 语境）

| 库 | SHA-256（分析前后一致） |
|---|---|
| `lib/libmpr.so` | `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` |
| `lib/libInfraRemote.so` | `bd692007b0554b4dea2c5d75bfed8a4e148ea11ddc770555aa03b05bc54156ca` |
| `lib/appFw.so` | `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472` |

---

## 0. 结论（先行）

**三项全部闭合，均为否定（无可利用 infoleak）。HEIF 栈写升级路径仍然关闭。**

| # | 项 | 结论 | 关键指令 | 置信度 |
|---|---|---|---|---|
| 1 | HEIF vtable `+0x50/+0x58`（及全 16 槽） | **不转发 `get_if_t+0xb0/+0xb8`**。`+0x50=0x337154`=`return 1` 空桩；`+0x58=0x33a334`、`+0x60=0x33a3b0`、`+0x68=0x33a830` 只操作 `AREA_MULTI_LIST_T*`（`+8/+0x10/+0x18`、`0x198/0x1c8/0x1f8/0x258`），**完全不接触 `get_if_t`** | `0x33a334`/`0x33a3b0`/`0x33a830` 全文见 evidence | **high**（逐指令） |
| 2 | `GetPartialObject 0xe14cc` | **否证**。主机 offset/size 与 `m_getObjectData[0x18]`（驱动回报实际读长）双重钳位；落盘兜底路径用 `mpr::file::Read` 返回值 | `0xe173c` 起、`RequestBuffer 0xec60c` | **high** |
| 2b | `GetFileDataWithObjInfo 0xbd7b0`（L5） | **否证**。ExtInfo 段 `memcpy` 由 `s_ExtInfo.size`（= 写入固定 `new[0x434]` 的实际字节数）与剩余空间双重钳位 | `0xbd940` / `0xbd988` / `0xbed7c..0xbedb0` | **high** |
| 3 | `PublishPublicKey 0x3585b8` | **无泄露**。输出通道 = tmpfs `/tmp_mpr/*`（用完 remove+umount）+ 卡上 `PUB_INFO.TAR` + 一个 u32 状态码回包；无任何内存缓冲回传 | `0x3585b8` 全文、caller `appFw 0x3adbd50` | **high** |
| 4 | `GetThumb` / 缩略图 | `MtpwObjectManager::GetThumb 0xdd4e4` 确有 `memcpy(*ppBuf, thumbAddr+off, min(total-off,avail))`，但**全镜像无调用者、无任何 .so 导入** ⇒ 死代码。活路径 `MrpwGetThumb::DataFunction 0xf64dc` 走 SCN/`CopyFileDataWithDMAC`（同 2b 已钳位） | 见 §4 | **medium-high** |
| 4b | **新发现**：`get_if_t+0x368/+0x370` 这对 (len,ptr) **有** 按长度的消费者 | 见 §4.2 / §5：`stillplay::_set_raw_main_decode_param 0xebb58` → `0xebcac memcpy(dst_DMM, get_if_t+0x370, get_if_t+0x368)`。数据进 **RAW 解码器**，不进 PTP/卡原始字节 | `0xebcac` | **high**（原语）/ 数据流 **medium** |

**一句话**：上一轮"`get_if_t` 的 (len,ptr) 对没有按长度消费者"的结论，对 `+0x50/+0x58` 与 `+0xb0/+0xb8` 成立并被逐指令确认；
但 `get_if_t` **另有一对** `+0x368/+0x370`（同样未经 `off+len<=total` 校验）**确实存在**按长度 `memcpy` 消费者，
只是目的地是 DMM/RAW 解码缓冲，产出的是**解码后的图像**而非原始内存字节，因此**不构成回传通道**；它是一条**新的 DMM 缓冲写溢出候选**（见 §5），不是 infoleak。

---

## 1. HEIF vtable `+0x50/+0x58` 转发审计（项 1）

### 1.1 槽位按 `.rela.dyn` 实际解析（修正上一轮记法）

`vtable` 起址 `0x426560`（`.data.rel.ro`）。`evidence/heif_vtable_relocs.txt` 为 `0x426550..0x426600` 的原始重定位：

| 槽 | 地址 | 目标 | 备注 |
|---|---|---|---|
| +0x00 | 0x426560 | `0x339ecc` | |
| +0x08 | 0x426568 | `0x339f7c` | |
| +0x10 | 0x426570 | `0x33713c` | `str w1,[g]; ret` |
| +0x18 | 0x426578 | `0x33ab08` | 258 指令 |
| **+0x20** | 0x426580 | **`0x33bb8c`** | `R_AARCH64_ABS64` 名称 = `_ZN7libheif3getEPN5still8get_if_tEN3mpr10StillImageE` ✔ |
| +0x28 | 0x426588 | `0x33a704` | |
| **+0x30** | 0x426590 | **`0x33a02c`** | analyze ✔ |
| +0x38 | 0x426598 | `0x339ec4` | |
| +0x40 | 0x4265a0 | `0x33b27c` | ★ 唯一含 `memcpy` 的槽（见 §1.3） |
| +0x48 | 0x4265a8 | `0x339ebc` | |
| **+0x50** | 0x4265b0 | **`0x337154`** | `mov w0,#1; ret` |
| **+0x58** | 0x4265b8 | **`0x33a334`** | 上一轮记为 `0x33a3b0` |
| +0x60 | 0x4265c0 | `0x33a3b0` | |
| +0x68 | 0x4265c8 | `0x33a830` | 上一轮记为 `0x33a830`（此处一致） |
| +0x70 | 0x4265d0 | `0x33aa1c` | |
| +0x78 | 0x4265d8 | `0x33a960` | |

> 任务给的 `+0x50=0x33a334 / +0x58=0x33a3b0` 相对重定位真值偏移了 8 字节。
> 本轮把 **`0x337154 / 0x33a334 / 0x33a3b0 / 0x33a830` 四个全部审**，结论不受记法差异影响。

### 1.2 四个候选逐指令

**`0x337154`（真 +0x50）**
```asm
337154: mov w0, #0x1
337158: ret
```
空桩，不读任何参数。

**`0x33a334`（真 +0x58）** — `evidence/heif_33a334.c`
```c
v3 = ((unsigned long*)a1)[3];   // a1+0x18
v6 = ((unsigned long*)a1)[2];   // a1+0x10
v7 = ((unsigned int*)a1)[2];    // a1+0x08  (低 32 位)
v2 = a3;  v4 = a2;
sub_32adc8(*(unsigned long*)(a0 + 0x1370), &v3, &v2);
```
只把 `a1` 的 `+8/+0x10/+0x18` 三个标量塞进 0x20 字节栈描述符后转给 `HEIFLib`，
`a1` 是 `HEIFCommon::AREA_MULTI_LIST_T*`（非 `get_if_t`）。**无 `memcpy`，不碰 `+0xb0/+0xb8`。**
（有 `__stack_chk_fail` 保护，与栈写原语无关。）

**`0x33a3b0`（真 +0x60）** — `evidence/heif_33a3b0.c`
```c
memset(sp+0x58, 0, 0xa0);
for (i=0; i < w24; i++) { ... *(unsigned int*)&v4[2] = *(x3+16); x3 += ?; }
```
按 `a2` 计数的 0xa0 栈表填充，源是 `a3+8` 起的描述符数组。**无 `memcpy`、无 `get_if_t`。**

**`0x33a830`（真 +0x68）** — `evidence/heif_33a830.c`
```c
switch (a2) { case 0: v3 = ((long*)a1)[0x4b]; ... }   // 0x258 / 0x1f8 / 0x198 / 0x1c8
*a3 = *(u32*)(v3 + 4);  a3[1] = *(u32*)(v3 + 8);
a3[2] = sub_33a818(a0, (*(u8*)(v3+0x1a0) & 0xe0) != 0);
a3[3] = ...  (*(u8*)(v3+0x19f) >> 6)
```
纯 getter，把宽/高/类型写进 4 个 `u32` 输出。**无 `memcpy`。**

⇒ **`+0x50/+0x58` 不转发 `get_if_t+0xb0/+0xb8`。** 置信度 high（逐指令，非抽样）。

### 1.3 全表扫描：唯一含 `memcpy` 的槽 = `+0x40`（`0x33b27c`），也不是 `get_if_t`

16 个槽逐一扫描"是否访问 `#176/#184` 且含 `memcpy`"，仅 `+0x40` 命中。原指令（`evidence/heif_slot40_memcpy.asm`）：

```asm
33b3cc: ldr  w2, [x21, #2464]    ; len  = a1+0x9a0 (u32)
33b3d4: ldr  x0, [sp, #400]      ; dst  = a2[0x37]  (a2+0x1b8)
33b3dc: ldr  x1, [x21, #2472]    ; src  = a1+0x9a8 (ptr)
33b3e0: bl   memcpy
```

`a1`/`a2` 是**调用方描述符**，不是 `get_if_t`（`get_if_t` 只有 0x400，`0x9a0/0x9a8` 越界）。
调用链（vtable `+0x40`）：

```asm
; 0x341e84  wrapper  (libstill::ana_if 区)
341eac: ldr x0, [x19]            ; vtable
341eb0: mov x1, x20
341eb4: mov x2, x21
341eb8: ldr x3, [x0, #64]        ; +0x40
341ec0: blr x3                    ; (obj, a1, a2)
```
两个调用点：`0xef748`（`mpr::stillplay::_read_data` 内，`x1=x23, x2=x22`）、
`0x11e590`（`mpr::stillrecord::_record_still` 内，`x1=x23, x2=[sp+248]`）。

**数据流向**：`memcpy` 目标是 `a2+0x1b8`（同一结构的 `+0x1b0` 是长度字段，构成一个**输出**缓冲描述符），
之后 `sub_3481fc(new 0x1860, ...)` 建 JPEG 编码器、`sub_337da0(...,0x213,...)` / `sub_ed15c(...,0x2044,...)` 写 EXIF tag
⇒ **进编码器 → 写卡**。不是 PTP/主机方向。**无泄露。**
（附注：`len` 相对 `dst` 无校验，是**写溢出**候选；但两端都来自相机侧描述符，不在本轮 infoleak 范围。）

---

## 2. `GetPartialObject 0xe14cc` / `GetFileDataWithObjInfo 0xbd7b0`（项 2）

### 2.1 `GetPartialObject` —— 否证（读长来自驱动回报，非文件声明）

签名：`(a0=objHandle, a1=req_offset u64, a2=req_size u32, a3=bufSize u32, a4=*sentsize, a5=*ppBuf, a6=*ppPhysBuf)`。
主机控 `a1`/`a2`；`v18 = m_objectPropData+0x40/0x330` = DB 对象大小。

流式分支（`dat_15a5f8 != 0`，DMM 模式）：

```c
v10 = a2 - *a4;                              // 剩余请求
if (a3 < v10) v10 = a3;                      // ① 钳到调用方缓冲
v2 = m_getObjectData[0x18] - m_getObjectData[0x1c];   // ② = 已读 - 已发
if (v2 <= v10) { len = v2; } else { len = v10; }      // 取小
MemCopyWithDMAC(*a6, phy + m_getObjectData[0x1c], len);
```
`m_getObjectData[0x18]` 由 `MtpwFsysWrapper::RequestBuffer 0xec60c` 写：
```asm
ec654: ldr w0,[x21]        ; msg type
ec65c: cmp w0,#4 ; b.eq ec710 → return -5 (EOF)        ; 无数据
ec664: cmp w0,#5 ; b.eq ec6d4 → CheckContentsError, return *(msg+4) (负错误码)
ec668: cmp w0,#3
ec698: str x0,[x23]        ; *ppBuf = ring[cur].ptr
ec6a8: ldr w0,[x0,#20]
ec6ac: str w0,[x22]        ; *pSize = ring[cur].len  ← ★ 驱动回报的实际读长
```
⇒ 长度**不是**文件声明值，而是媒体驱动完成消息里回报的实际字节数，且再被 ①② 钳位。**无越界读。**

落盘兜底分支（非 DMM）：
```c
Seek(filp, *a4 + a1)
v10 = a2 - *a4; if (a3 < v10) v10 = a3;
r = mpr::file::Read(filp, *a5, v10);   // 返回值 r 才是实际读长
*a4 += r;  *a5 += r;
```
offset 可超 EOF → `Read` 返回 0/短读 → 发送量 = 实际读长。**无越界读。**

`m_getObjectData[0]`（objHandle）不匹配时先 `RequestReadCancel` + 清零，**无跨对象残留缓冲复用**。

**判定：`excluded`（不可利用 infoleak）。** 置信度 high。

### 2.2 `GetFileDataWithObjInfo 0xbd7b0`（L5）—— 否证

三段数据构成 PTP 数据阶段：`0x10` 字节头 + 文件内容 + ExtInfo 段。

**(a) 头**（`0xbd824..0xbd868`）：`{0x10, fileSize, fileSize+0x10, s_ExtInfo.size}` 四个 u32 全部显式写入，无未初始化。

**(b) 文件内容**：`GetCurrentFileData` → `CopyFileDataWithDMAC 0xbd324`，三重钳位：
```c
if (blockSize < v11 + v4)  v4 = blockSize - v11;      // 块边界
if (a1 <= *a3 + v4)        v4 = a1 - *a3;             // a1 = DB 文件大小
if (v1 <= *a3 + a0 + v4)   v4 = v1 - (*a3 + a0);      // a6[5] 上限
FileTransferDMAC(...)
```
块地址/块长来自驱动缓冲表（`a6+0x20+i*8` / `a6+0xc0+i*4`），即**实际读到的数据长度**。

**(c) ExtInfo 段**（`evidence/ExtInfo_bounded_memcpy.asm`）：
```asm
bd92c: sub w22, w22, #0x10        ; w22 = sentsize-0x10
bd930: sub w4,  w22, w28          ; off = w22 - fileSize
bd93c: ldr w5,  [x7]              ; size = s_ExtInfo.size
bd940: cmp w5, w4 ; b.ls → skip   ; ★ 必须有 off < size
bd96c: ldr x1, [x7,#8]            ; s_ExtInfo.ptr
bd978: sub w22, w0, w22           ; = size - off
bd984: cmp w22, w19
bd988: csel w28, w22, w19, ls     ; len = min(size-off, freeSpace)
bd998: bl memcpy
```
`size` 从哪来？`MtpwObjectManager::SetObjectHandle 0xbebf4`（`evidence/SetObjectHandle_ExtInfo_alloc.asm`）：
```asm
bed7c: mov x0, #0x434            ; 固定 1076 字节
bed80: bl  _Znam                 ; new[0x434]
bed90: str x0, [x21, #8]         ; s_ExtInfo.ptr = base
bed94: add x0, sp, #0x40
bed98: bl  GetObjectInfoData
beda8: ldr x0, [sp, #64]         ; 返回的末指针
bedac: sub x0, x0, x1
bedb0: str w0, [x21]             ; ★ s_ExtInfo.size = 实际写入字节数
```
`size` **恒等于"写入固定 `new[0x434]` 的字节数"** ⇒ `ptr + off + (size-off) ⊆ [ptr, ptr+0x434]`。
即使 `GetObjectInfoData` 失败导致 `size` 保留上一次的值，两次分配长度都是 `0x434`，仍不越界。

**判定：L5 `excluded`。** 置信度 high（残余前提：`GetObjectInfoData` 的 `ptp_put_str` 不写超 0x434；
一旦超写，会先变成堆溢出，再使 `size>0x434` 变成回传越界——但字符串源是设备型号常量，非文件可控，故按不可利用记）。

---

## 3. `PublishPublicKey 0x3585b8`（项 3）

**位置更正**：在 **`libmpr.so`**（`_ZN3mpr16PublishPublicKeyEj`, 5612 字节），`libInfraRemote.so` 无此符号。

**调用者**：`appFw.so 0x3adbd50`（唯一 xref）：
```asm
3adbd50: stp x29,x30,[sp,#-32]!
3adbd58: ldr w0, [x0]        ; a0 = 入参消息首 u32 (msid)
3adbd64: bl  PublishPublicKey
3adbd68: cmp w0, #0
3adbd6c: mov w0, #0xbd       ; 189
3adbd70: csel w0, wzr, w0, eq
3adbd74: str w0, [x19]       ; ★ 回包只有状态码 0 / 0xBD
```
**输出通道（完整清单）**：`mount tmpfs /tmp_mpr` → `publickey.pem|epk.bin`、`certificate.info`、`siginfo.dat`、
`inst_siginfo.dat`、`uniq_property.dat`（全在 tmpfs，末尾 `remove()` 全部 + `umount("/tmp_mpr")`）
→ 卡上 `PUB_INFO.TAR`（`/SONY/` 或 `/PRIVATE/SONY/`，内容是**公开证书**）。
返回值 `v37 ∈ {0, 2, -1}` 状态码。

**缓冲安全性**：`sigPayload` 组装处显式断言——
```c
if (0x4ad <= certInfoSize) __assert_fail("sizeof( sigPayload ) >= certInfoSize");
if (0x4ac - certInfoSize < publicKeySize) __assert_fail(...);
if ((int)(0x4ac - (publicKeySize + certInfoSize)) < licenseSize) __assert_fail(...);
```
`__memcpy_chk(v11, v8, v37, 0x4ac)`。全部长度来自本地 key/cert 文件的实际读取长度，无未初始化区段。

**判定：无泄露（no infoleak）。** 也不涉及 kikilog 的 RSA 公钥（那条是 `libInfraKikiLogGenerator` 内置公钥，与此无关）。
置信度 high。

**未决**：`0x3adbd50` 的注册点（appFw 内消息/opcode 分派表项）未定位——`readelf -rW appFw.so | grep 3adbd50` 无 `R_AARCH64_RELATIVE`，说明不是静态函数表项（可能是 `adrp/add` 运行时写入）。不影响"无回传缓冲"的结论。

---

## 4. 第四通道扫描（项 4）

### 4.1 缩略图回传：`GetThumb` 是死代码

`MtpwObjectManager::GetThumb 0xdd4e4`（`evidence/GetThumb_dd4e4.c`）：
```c
v1 = total - offset;                       // a4 - a3
len = (v1 <= avail) ? v1 : avail;          // a2 = 调用方可用
memcpy(*ppBuf, (void*)(thumbAddr + offset), len);   // a5 = thumbAddr
*ppBuf += len;
```
源 `thumbAddr`= `m_objectPropData[0x188]`、`total`= `m_objectPropData[0x190]`（`GetThumbSize_and_ThumbAddr 0xdffa0` 返回）。

但：
- `libInfraRemote.so` 内**无任何 `bl 0xdd4e4` / `bl .plt`**；
- 全 runtime `lib/*.so*` 均**无 `UND _ZN17MtpwObjectManager8GetThumbEjPPhjjjm`**。

⇒ **死代码，不构成活通道。** 置信度 medium-high（"无静态调用者"已核全库导入表；未排除函数指针数组，但无模块导入该符号）。

**活的缩略图路径**：`MrpwGetThumb::DataFunction 0xf64dc` → `GetObjectPropValueSCN 0xe5370`
→ `CopyFileDataWithDMAC`（§2.2 三重钳位）或 `MtpwObjectManager::GetObject`。
长度来自 `GetObjectPropValueSCNSize()`（SCN 属性），不来自文件 Exif `0x201/0x202`。**非 OOB。**

### 4.2 `get_if_t` 全部读者复查 —— 找到 `+0x368/+0x370` 的真实消费者

对 `libmpr.so` 全库按 `+176/+184`（0xb0/0xb8）复扫 210 函数：结论与上一轮一致，**无 `memcpy(dst, +0xb8, +0xb0)`**。
但 `get_if_t+0x368/+0x370` 是**另一对**（同样未校验）的 (len, ptr)，且**有**按长度消费者。

**生产者**：`app_arw::get 0x34ad90`（`evidence/app_arw_get_0x368_set.asm`）
```asm
34adc4: bl  app1_exif::get            ; 填 get_if_t（含 +0xb8/+0xb0）
34adf0: bl  sub_ecf8c                 ; (StillImage+0x50, tag 0x2010, 0, &len@sp+0x44)
34adf4: str x0, [x19, #880]           ; ★ get_if_t+0x370 = 返回指针
34adf8: ldr w0, [sp, #68]
34adfc: str w0, [x19, #872]           ; ★ get_if_t+0x368 = count
34ae18: bl  sub_345248 (tag 0x201)  → str x0,[x19,#224]   ; +0xe0
34ae30: bl  sub_345248 (tag 0x202)  → str x0,[x19,#232]   ; +0xe8
```
`sub_ecf8c`（`evidence/sub_ecf8c.c`）：
```c
v1 = sub_33c00c(ifd, 0x2010);              // 取 IFD 条目（16 字节: {tag,type,count,value})
*a3 = sub_e9e00(filebase, v1->field_0x0 + 4, 0);   // ★ len = 条目 count 字段（文件数据）
return v1->field_0x8;                              // ★ ptr = 条目 value/offset 解析结果
```
⇒ 与 `app1_exif::get` 的 tag `0x201/0x202` 同一模式：**(ptr, len) 完全文件可控，无 `off+len <= total` 校验。**

**消费者**：`mpr::stillplay::_set_raw_main_decode_param 0xebb58`（`evidence/get_if_t_0x368_memcpy.asm`）
```asm
ebc38: bl  sub_350e24(0x1ba, &meminfo, 1, &zero)   ; DMM 缓冲 lock
ebc94: ldr x0, [sp, #256]        ; dst = meminfo+0x98（虚拟地址）
ebc9c: ldr x1, [x20, #880]       ; src = get_if_t+0x370
ebca4: ldr w27,[x20, #872]       ; len = get_if_t+0x368
ebcac: bl  memcpy
ebcbc: bl  sub_350e40(...)       ; dmac op 0x21 = 解码
```
之后把 `v12/v13/v15` 等**标量**写入 `evtReadStillImageFinishedParam`（`a0[0x366..0x36a]`、`a0+0xdac=0x6800000000`），
**不带任何数据字节**。

**数据流向**：文件缓冲（可越界）→ DMM 缓冲 → RAW 解码器 → 解码图像（显示 / 后续 PTP 缩略图或重编码）。
**不是**把原始内存字节发给 USB/WiFi/卡。

**判定**：
- infoleak：**否**（原始字节没有回传通道，只有"解码后的图"这一间接/有损观察面）。
- 但这是**新的写原语候选**：`len` 来自文件条目 `count`，`dst` 是描述符 `0x1ba` 决定的**固定大小** DMM 缓冲，
  `memcpy` 前**没有任何 `len <= dstSize` 的检查** ⇒ 潜在的 DMM 缓冲堆溢出（可能比 HEIF 栈写更直接）。
  本轮未核实描述符 `0x1ba` 的实际分配大小（`sub_350668` 是跨进程 dmac 请求，尺寸在 dmac 侧注册）⇒ 标 **candidate**，建议下一轮优先。

---

## 5. 对 HEIF 升级路径的意义

主报告 §4.3 需要"任意 canary/栈/指针 infoleak + GOT 可写"才能把 `0x33448c` 栈写升级为 ROP。

本轮把上一轮留下的三个 candidate-negative **全部闭合为否定**：

- `+0x50/+0x58` 不转发 `get_if_t+0xb0/+0xb8`（逐指令，16 槽全表）；
- `GetPartialObject` / `GetFileDataWithObjInfo` 的读长全部来自驱动回报的实际字节数并双重钳位；
- `PublishPublicKey` 只有状态码和公开证书/临时文件，无内存缓冲回传；
- 缩略图 `GetThumb` 是死代码，活路径走已钳位的 SCM/DMAC 通道。

新发现的两条线索都**不是** infoleak：
1. `get_if_t+0x368/+0x370` → `memcpy` 到 DMM → RAW 解码（越界读原语存在，但输出是解码图像；且是潜在**写**溢出）；
2. HEIF vtable `+0x40` 的 `memcpy` 长度未对目的缓冲校验（**写**溢出候选）。

⇒ **HEIF `getAreaMultiList 0x336f94` 的栈写在当前证据下仍然只能判 DoS；升级路径仍关闭。**

下一轮建议（不在本轮范围）：
1. 核 `sub_350668` 描述符 `0x1ba` 的真实缓冲大小，确认 `+0x368` 那条 `memcpy` 是否为可用堆溢出；
2. 核 HEIF vtable `+0x40`（`0x33b27c`）`a2+0x1b8` 缓冲大小 vs `a1+0x9a0`；
3. 若仍要 canary 泄露，方向应转向**解码后的图像内容侧信道**（例如让越界字节落入 RAW 解码后能影响输出像素/尺寸的字段），而不是直接字节回传。

---

## 6. 证据清单

| 文件 | 内容 |
|---|---|
| `evidence/heif_vtable_relocs.txt` | HEIF vtable `0x426550..0x426600` 原始 `.rela.dyn`（含 ABS64 符号名） |
| `evidence/heif_33a334.c` `heif_33a3b0.c` `heif_33a830.c` | `+0x58/+0x60/+0x68` 反编译，证明不接触 `get_if_t` |
| `evidence/heif_33b27c.c` | 槽 `+0x40` 全函数（唯一含 `memcpy` 的槽） |
| `evidence/heif_slot40_memcpy.asm` | `0x33b3cc/0x33b3dc/0x33b3e0` 原指令 |
| `evidence/GetPartialObject_e14cc.c` | PTP GetPartialObject 全文（钳位点） |
| `evidence/RequestBuffer_ec60c.asm` | 驱动回报 `read_buf_size` 的来源（msg type 3/4/5） |
| `evidence/GetFileDataWithObjInfo_bd7b0.c` `GetCurrentFileData_bd6c8.c` `CopyFileDataWithDMAC_bd324.c` | L5 三段数据 + 三重钳位 |
| `evidence/ExtInfo_bounded_memcpy.asm` | `0xbd940/0xbd988` ExtInfo 段边界检查 |
| `evidence/SetObjectHandle_ExtInfo_alloc.asm` | `new[0x434]` + `size = 末指针-基址` |
| `evidence/PublishPublicKey_3585b8.c` | 全文；输出通道与 `__assert_fail` 边界 |
| `evidence/app_arw_get_0x368_set.asm` | `+0x368/+0x370` 的生产指令 |
| `evidence/sub_ecf8c.c` | `(ptr, len)` 来自 IFD 条目，无边界校验 |
| `evidence/get_if_t_0x368_memcpy.asm` | `0xebcac` 按长度 `memcpy`（唯一确认消费者） |
| `evidence/set_raw_main_decode_param_ebb58.c` | 消费者全文 + 事件参数只带标量 |
| `evidence/GetThumb_dd4e4.c` `GetThumb_DataFunction_f64dc.c` `GetThumbSize_and_ThumbAddr_dffa0.c` | 死代码判定 + 活路径 |
| `evidence/sub_350668.c` | DMM 缓冲 lock 协议（`0xb0` meminfo，`+0x98` 虚地址） |
| `work/libmpr.dis.gz` `work/infra.dis.gz` `work/libmpr.relocs.txt` | 全库反汇编与重定位（交叉扫描用） |

**未完成/未验证（明确标记）**：
- 未核实 DMM 描述符 `0x1ba` 的实际缓冲大小（dmac 侧注册，跨进程）⇒ `+0x368` 写溢出仅 candidate；
- 未核实 `a2+0x1b8` 的分配大小 ⇒ HEIF `+0x40` 写溢出仅 candidate；
- `appFw 0x3adbd50` 的 opcode 注册点未定位；
- 未在任何 VM/真机上动态验证（纯静态）。`GetThumb` 死代码判定未排除函数指针数组。

## 7. 收尾

- 新增约 8.6 MB（反编译片段 + 2 个 gzip 全库反汇编 + 重定位表），未复制固件/镜像，无 >1 GiB 中间物。
- 临时文件全部在本目录 `work/`，**未使用 `/tmp`**（分析中途一次误写 `/tmp/x.dis` 已在同一条命令内删除，无残留）。
- 未修改固件、未运行 VM/真机、未触碰任何运行实例。
- **未执行回收**（本次为只读诊断）。
