# A7M5（ILCE-7M5）信息泄露（infoleak）专项：栈/堆/指针/canary 回显通道

日期：2026-11-10　方向：infoleak（并行 worker A7M5-infoleak）
方式：**只读静态反编译 + 原指令核对**。未运行 VM/真机，未构造测试文件，未修改固件。
目标：`final/a7m5-qemu/runtime/original-usr/`（AP 用户态，root 语境）

| 库 | SHA-256 |
|---|---|
| `lib/libmpr.so` | `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` |
| `lib/libInfraRemote.so` | `bd692007b0554b4dea2c5d75bfed8a4e148ea11ddc770555aa03b05bc54156ca` |
| `lib/appFw.so` | `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472` |
| `lib/libInfraKikiLogGenerator.so` | `c47a3611b733ecde1028e99f97ce60a8439bf2989180b1c6563cff69b437658e` |

与主会话给定值一致；分析前后原件未改动。

---

## 0. 结论（先回答"能否把内存泄露回攻击者可见通道"）

**本轮没有找到一条"已证"的、经 USB/WiFi/PTP/卡可读回的 infoleak。**

已有的两条"看似最强"的通道（设备日志下载、调试日志文件）都在**最后一跳**被挡住：

1. **PTP 设备日志下载（SDIO GetDeviceLog）** 确实会把 `kikilog` 整体拷进 PTP 数据阶段发回主机
   （`make_device_file_compress` `0xfa21c` → `kikilog_get_compress` `0x3f3c`），
   但载荷是 **AES-128-CBC + RSA-OAEP 信封**，每次随机 key/IV，key 用服务器公钥封装 → **不可读**。
2. **`MrpwDebugManager::DebugPrint` 的 `%p` 日志** 确实会把堆指针写进文件（`fwrite` 到 `m_LogFile`），
   但文件路径硬编码为 **`/tmp/remotelog`**（tmpfs，卡/USB 均不可达），且 `m_DebugMode==3` 才开启，
   该值来自 backup setting `0x16a0001`，默认关闭 → **本地可读、攻击者拿不到**，按任务口径**不算**。

**唯一的"半条"正结果是结构性缺陷**（`get_if_t` 保存未经校验的文件派生指针 + 长度，
并在 `libstill::get` 路径被整体 `memcpy 0x400` 复制到调用方栈上），
但本轮**未找到把 `+0xb0` 长度配 `+0xb8` 指针做 `memcpy` 送到 PTP/卡的消费者**，
且 `_init_get_if_t` 与调用方 `memset(a1,0,0x400)` 双重清零，关闭了"未初始化字段回显"分支。

一句话：**HEIF 栈溢出仍然缺 canary/指针泄露来升级；本方向目前是"有原语、无回显通道"。**

| ID | 地址 | 通道 | 泄露内容 | 可达前提 | 置信度 |
|---|---|---|---|---|---|
| L1 | `libmpr 0x347a10`（`app1_exif::get` 内） | 无（原语级） | `get_if_t+0xb8` = `filebuf + TIFF tag(0x201)`，`+0xb0` = tag(0x202) 原值，无 `off+len<=total` 校验 | 卡上 JPG/ARW；解析器必经 | **validated**（原语）/ **无回显** |
| L2 | `libmpr 0x341598`（`_play` 经 `0x341628` 调用） | 进程内栈复制 | 上述指针/长度被 `memcpy(dst, obj+0x648, 0x400)` 整块复制到 `_play` 的 0x400 栈缓冲 | 同上 | **validated** |
| L3 | `libInfraRemote 0xc0890` `DebugPrint` | `/tmp/remotelog`（本地文件） | `%p` 堆指针（如 `GetFileDataWithObjInfo` 打印 `ppBuf`）、任意 `%s` | `m_DebugMode∈{2,3}`，来自 backup `0x16a0001` | **validated**（写入）/ **攻击者不可达 → excluded** |
| L4 | `libInfraRemote 0xfa21c` → `libInfraKikiLogGenerator 0x3f3c` → `0x5274` | PTP `SDIO_GetDeviceLog` 数据阶段 | 整个 kikilog 环 | 需 AES key（RSA-OAEP 封装给服务器公钥） | **validated**（通道）/ **加密 → excluded** |
| L5 | `libInfraRemote 0xbd7b0` `GetFileDataWithObjInfo` | PTP `GetObject` 数据阶段 | 声明的文件大小 0x10 头 + 文件内容；`s_ExtInfo` 块 | DB 记录的 size 与实际文件长度不一致时可能多发未初始化字节 | **candidate**（未证） |
| L6 | `libInfraRemote 0xe14cc` `GetPartialObject` / `0xeea38` `DataFunction` | PTP `GetPartialObject` | offset/length 由主机给，但读的是卡上文件 | 只能读文件，不是内存 | **excluded**（未审完细节） |
| L7 | `libmpr 0x33e0f4` / `0x338138` / `0x33a02c` | 无 | OOB 读原语（见主报告 §4.1） | — | 沿用主报告结论 |
| L8 | `libInfraRemote 0xc39cc` `SetLogFilePath` | 无 | `strncpy(m_logFilePath, src, 0xff)`，>254 字节时**不 NUL 结尾**；后续 `open()`/`strlen` 越界读相邻全局 | 需要路径长度 ≥255 | **candidate**（低价值：只漏相邻全局/指针字节） |

---

## 1. `get_if_t` 的真实布局与未校验字段（L1 / L2）

### 1.1 结构来自哪

`libstill::ana_if 0x341740` 把对象命中区清零并设置三个指针，其中
`get_if_t` 本体固定在**对象 `+0x648`，长度 `0x400`**：

```asm
; 0x3417ec..0x34181c
add  x0, x20, #0x44          ; x20 = obj+0x1000
add  x3, x19, #0x648         ; x3 = &get_if_t
mov  x2, #0x400
mov  x1, #0
...
bl   0x8ee30                ; memset(&get_if_t, 0, 0x400)
...
0x341820  mov  x3, x0
0x34182c  str  x0, [x19, #0x9c0]   ; obj->raw_ptr = obj+0x1044
0x341838  str  x23, [x19, #0x648]  ; get_if_t+0x00 = caminfo(0x90) 目标
0x34183c  str  x21, [x19, #0x650]  ; get_if_t+0x08 = imginfo(0x3f0) 目标
```
⇒ **`get_if_t` 在进入 analyze 之前已被 `memset` 全清**，所以"未初始化字段回显"这一类**不成立**（`validated`，否定）。

### 1.2 `app1_exif::get` 写入未校验 offset/length（原语）

`libmpr 0x347994` `app1_exif::get(get_if_t*, mpr::StillImage)`：

```asm
0x3479d8  mov  w1, #0x201
0x3479dc  bl   0xed0f4              ; 取 tag 0x201（缩略图 offset），结果写 [sp,#0x40]
0x3479f4  mov  w1, #0x202
0x3479f8  bl   0xed0f4              ; 取 tag 0x202（缩略图 length），结果写 [sp,#0x44]
0x347a04  ldp  w0, w1, [sp, #0x40]  ; w0=offset  w1=len
0x347a08  ldr  x3, [x20, #0x8]      ; x3 = 文件缓冲基址
0x347a0c  add  w2, w0, #0xc         ; 段长 = offset+0xc
0x347a10  add  x0, x3, w0, UXTW     ; ★ ptr = base + offset（零扩展 32 位，无上界检查）
0x347a18  str  x0, [x19, #0xb8]     ; get_if_t+0xb8 = 越界指针
0x347a1c  stp  wzr, w2, [x19,#0xa8] ; +0xa8=0, +0xac=offset+0xc
0x347a20  sub  x0, x0, x3
0x347a24  stp  w1, wzr, [x19,#0xb0] ; +0xb0 = ★ len（tag 0x202 原值，无校验）
0x347a2c  str  x0, [x19, #0xc0]     ; +0xc0 = ptr - base
0x347a34  str  w0, [x19, #0x208]    ; 缩略图存在标志 = 1
0x347a38  str  x2, [x19, #0x210]    ; = offset+0xc
0x347a3c  str  x1, [x19, #0x218]    ; = len
```

tag 取值函数 `0xed0f4` 本身也不做边界：

```asm
0xed110  bl   0x33c00c              ; 取 IFD 表
0xed118  ldr  x2, [x0, #0x8]        ; 表基址
0xed11c  lsl  w1, w19, #0x2         ; tag*4
0xed120  adds x1, x2, x1            ; 唯一检查是 x1 != 0（x2+tag*4 不可能为 0）
0xed128  ldr  x0, [x21, #0x28]      ; 文件基址
0xed130  bl   0xe9e00               ; ★ 裸 32 位 load
```

⇒ **`get_if_t+0xb8/+0xb0` 是完全文件可控的（ptr, len）对，且不受 `total` 约束**（`validated`）。

### 1.3 只读复制到调用方栈（L2）

`libstill` 的 get 访问器 `0x341598`：

```c
if (!obj->state /*+0x12bc*/) return -1;
if (obj->state == 4) return 0;
v1 = dst->p_caminfo;  v2 = dst->p_imginfo;
if (v1) memcpy(v1, obj+0xa48, 0x90);
if (v2) memcpy(v2, obj+0xad8, 0x3f0);
obj->raw = obj + 0x1044;
memcpy(dst, obj+0x648, 0x400);   // ★ 整块 get_if_t（含 +0xb8 指针）
dst->p_caminfo = v1; dst->p_imginfo = v2;
```

`mpr::stillplay::_play 0xebe9c` 在 `mpr::stillplay::_init_get_if_t(&v8)` 之后立即
`sub_341628(v54, &v8)`（`0x341628` → tail-call `0x341598`），
因此 **get_if_t 的越界指针被原样复制到 `_play` 的 0x400 栈槽**（`validated`）。

`_init_get_if_t 0xeb080` 已把 `+0xa8/+0xb0/+0xb8/+0xc0/+0xd8/+0x170/+0x208/+0x2a0/+0x358/+0x360/+0x380`
全部清零 ⇒ 与 §1.1 一起，**排除"未初始化字段回显"**。

### 1.4 为什么本轮判"无回显"

对整个 `libmpr.so`（5745 个函数）做指令级扫描：找出**同时**访问 `#184`(0xb8) 与 `#176`(0xb0) 的函数，
再逐一核对是否把 `+0xb0` 当长度、`+0xb8` 当源做 `memcpy/memmove`：

- 命中 210 个函数，其中绝大多数是 `sidb`/`mpr::dbg`/MP4 写出路径，`0xb0/0xb8` 只是它们自己结构体的字段；
- 真正转发 `get_if_t` 的只有 `app1_exif::get 0x347994`、`libjpeg::get 0x33dd30`、
  `libstill::get 0x340ea8`（= `return 1`）、`app1_exif::_get_caminfo 0x3473d4`、
  `libstill::ana_if 0x341740`、`_play 0xebe9c`、`_read_data 0xeddac`；
- `_play` 的 0xebe9c..0xecad4 区间**没有任何** `#176/#184` 访问（`work/play.dis` 已核），
  它只通过 `sub_341628` 整体拿到 0x400 副本；
- `libjpeg::get 0x33dd30` 只写 `+0x3fa`、`+0xa8*4`（chroma phase）、`+0x67/+0x68`，不碰 `+0xb0/+0xb8`；
- `libstill::ana_if` 的 analyze 出口之后，没有任何一处按 `+0xb0` 长度消费 `+0xb8`。

⇒ **未找到 `memcpy(dst, get_if_t+0xb8, get_if_t+0xb0)`**。这一点是**否定结论**，
但因为 `_read_data 0xeddac`（1449 行反编译）与 `_play` 的分支极多，只能标 **candidate-negative**
（未穷尽所有 `memmove` 间接调用），不能宣称"绝不存在"。

---

## 2. 日志通道

### 2.1 `MrpwDebugManager::DebugPrint`（L3，**写入 validated / 攻击者不可达 excluded**）

`libInfraRemote 0xc0890`：

```c
if (a0 <= 4) {
  if (m_DebugMode == 1) { __printf_chk(1,"%s",colors[a0]); __vprintf_chk(1,fmt,va); }   // 控制台
  else if (2 <= (u8)(m_DebugMode - 2)) { __vsnprintf_chk(buf,0xff,...); }               // 不输出
  else {                                   // m_DebugMode ∈ {2,3}
     __vsnprintf_chk(s, len, ...);
     std::string::append(&s, "\n");
     if (m_LogFile) fwrite(s, len, 1, m_LogFile);   // ★ 0xc09a8..0xc09b8
  }
}
```
文件来源在 `MrpwDebugManager::Init 0xc16b4`：

```c
ReadBackup(0x16a0001, &m_DebugMode);
ReadBackup(0x16a0004, &m_DebugLevel, 1);
ReadBackup(0x16a0003, &m_DebugFlags, 4);
if (m_DebugMode == 3 && !m_LogFile) {
    m_LogFile = fopen("/tmp/remotelog","wb");    // ★ 硬编码，tmpfs
    if (!m_LogFile) m_DebugMode = 0;
}
```

调用点里确实大量打印裸指针，例如 `0xbd7b0` `GetFileDataWithObjInfo`：

```c
MrpwDebugManager::Print(4,"[RemotePcWorker]%s(%d) sentsize=0x%x ppBuf=0x%p",
                        "GetFileDataWithObjInfo",0x591,*a1,*a2);
```
以及 `MrpwDebugManager::DumpMemory 0xc0d98`（按 `%p` + 16 字节 hexdump 打任意内存）。

**判定：写入存在（validated），但 `/tmp/remotelog` 在 tmpfs，不在卡上，PTP 也没有指向该路径的下载接口；
`m_DebugMode` 默认 0（`ReadBackup` 缺省值），需要 service/debug 设置才能打开。
⇒ 按任务口径"本地可读但攻击者拿不到"→ 不计入。**

### 2.2 `kikilog` / PTP `SDIO_GetDeviceLog`（L4，**通道 validated / 载荷加密 excluded**）

数据阶段链路：

```text
MrpwSDIOGetDeviceLog::CommandFunction 0xf49bc     // 参数只接受 1..2
  → MrpwSDIOGetDeviceLog::DataFunction 0xfaa80
      if (v4==1) make_device_number 0xfa810
      if (v4==2) make_device_file_compress 0xfa21c
          → kikilog_get_compress(&size,&buf)         (libInfraKikiLogGenerator 0x3f3c)
              → sub_3d04() → sub_2ad8() = get_encrypted_kikilog
                   → calc_encrypted_kikilog_size 0x58b8
                   → encrypt_kikilog 0x5274
          → malloc(size); memcpy(buf)                 // 0xfa26c 起
      → ptp_make_dat_header_packet(a2, opcode, len+0xc, ...)
      → while(a3>v13) memcpy(v12, a0[6]+v2, v1)       // 0xfab14..0xfab38：整块发回主机
```

加密细节（`encrypt_kikilog 0x5274`）：

```c
EVP_get_cipherbyname("aes-128-cbc");
EVP_CIPHER_get_iv_length() -> 16;
RAND_bytes(iv,16);
sub_51f0();          // = EVP_PKEY_get_size()，服务器 RSA 公钥
EVP_PKEY_size -> v8; malloc(v8);
RAND_bytes(aeskey, EVP_CIPHER_get_key_length());
... // 用 RSA 公钥做 pubenc，输出 = pubenc || IV || ciphertext || 4
```

`calc_encrypted_kikilog_size` 返回 `pubenc_len + EVP_EncryptUpdate 输出 + iv_len + 4`，
即 **key 由服务器公钥封装，IV 每次随机**。

**判定：整条 PTP 下发路径成立（validated），但攻击者拿到的密文不可读；
除非能替换公钥（`PublishPublicKey 0x3585b8` 在 libmpr，未审）或拿到私钥 → 本轮判 excluded。**

### 2.3 `MrpwLogManager::SetLogFilePath` 的 `strncpy` 不 NUL（L8，candidate）

```c
void MrpwLogManager::SetLogFilePath(char *a0) {
  strncpy(m_logFilePath, a0, 0xff);    // 0xc39cc；m_logFilePath 是 256 字节全局
}
```
`IsEmptyLogFilePath` 只查首字节，`GetLogFilePath` 直接返回指针。
若上游路径 ≥255 字节，`m_logFilePath` 无结尾 NUL → 后续 `open()/strlen()` 读到相邻全局。
**只可能泄露相邻全局（含指针低字节），不是高价值通道；且需要 255 字节路径，判 candidate/低危。**

---

## 3. 写回卡 / 文件的路径（`stillrecord`、SIDB、MEDIAPRO）

| 函数 | 地址 | 结论 |
|---|---|---|
| `mpr::stillrecord::_make_cnv_if_t` | `0x118678` | 组装 `still::cnv_if_t`（拍摄侧结构），输入来自 `recordStillInParam`；**不消费 `get_if_t`**，不引入读路径 OOB |
| `mpr::stillrecord::_make_add_if_t` | `0x11c464` | 同上（add_if_t） |
| `mpr::stillrecord::_make_header` | `0x12338c` | 写 EXIF 头模板，长度是常量字段 |
| `libjpeg` slot `+0x40` = `0x33e610` | `0x33e610` | 内嵌缩略图/APP 写回：`memcpy(v4,a3,0x3f0)` → 重新 analyze → `memmove(&v11[1], *(a0+0x1430), v6)`，`v6` 来自**内存中重编码的** JPEG 对象（`sub_324710`），**不是文件 tag** |
| `mpr::stillplay::_play` DMM 出口 | `0xebe9c` `label_ec3b8` | `sub_35015c(0x10000,0)` 分配 64 KiB，`sub_341da4(v54,v13,0x10000,v53)` → vtable `+0x58`；JPEG 的 `+0x58` = `0x33d498`，**只写 `a3[1]=0xff` 后返回**（空桩），不复制 |

⇒ **没有找到"把解析出的越界数据写进卡上文件/SIDB/MEDIAPRO"的路径。**
`_make_header` 与 `MakeXmp 0x34c64c` 的 XMP 段长度来自相机自身 buffer，不是文件 tag（**candidate-negative**）。

---

## 4. 栈 / 指针回显

| 检查项 | 地址 | 结论 |
|---|---|---|
| `strncpy(dst,src,0x3f)` 后整段回传 | `0x344604`（`sub_344604`，时间戳/日期解析） | 实际是 `sub_344560(a0,a1,N,&v2,0)` + `strnlen(a3,3)`；写入的是 `a4->field_0x0..0x8` 定长字段，**无整段回传**。`excluded` |
| `memcpy(dst,src,0x400)` 含未初始化栈 | `0x341598` | 源是 `obj+0x648`，`ana_if 0x341818` 已 `memset 0x400`；且在 `_play` 里源对象先被 `_init_get_if_t` 清过。**无未初始化**。`excluded` |
| `sscanf` 结果回显 | — | 未见把 `sscanf` 输出变长回传的消费者 |
| `MrpwDebugManager::DumpMemory 0xc0d98` | `0xc0d98` | 明确支持任意地址 hexdump，但只写 `m_LogFile`/控制台（见 §2.1）。`excluded`（不可达） |

---

## 5. 错误码 / 长度 oracle

| 位置 | 现象 | 能否当 oracle |
|---|---|---|
| `mpr::stillplay::_play` 错误分支 | `sub_e9ba4` / `sub_33d6e4` 只记录**常量 tag + 小整数 error**（如 `0x410062240`、`v8`），不携带越界内容 | **否** |
| `MtpwIfDbWrapper::CheckContentsError 0xeb204` | 只把 `ReadStillImage` 的返回码（0..N 枚举）和 `dat_17d0e8` 转发给 `sub_e714c(0x2f,...)` | **否** |
| `MtpwIfDbWrapper::getObjProperty 0xeabc4` | `a5[0x99]/a5[0x9a]` = `(short)dat_17d1b8 / (short)v15`（宽/高，来自 `stillinfo_cb 0xea818` 的 `memcpy(&dat_17d0e0,a0,0xdb8)`）；`a5[0x5a] += *(int*)(seg+0x20)` 按 `dat_17d0f4` 段数求和 | 这些值来自**解析成功的字段**，不是越界内存；只能做"解析是否成功/段数"侧信道，**不能读 canary 或映射布局**。`excluded` |
| `GetFileDataWithObjInfo 0xbd7b0` | 先发 0x10 字节头 `{0x10, fileSize, fileSize+0x10, s_ExtInfo}`，`fileSize` 来自 `GetCurrentFileSize()`（SIDB 记录） | **candidate**：若 SIDB 记录 size > 实际文件长度，则可能把未填充的堆内容按声明大小发回主机；但需要"DB size 与实际文件不一致"，且 `GetCurrentFileData` 回填的是实际 read 字节数。未证 |

---

## 6. 对 HEIF 升级路径的意义（回应主报告 §4.3）

主报告要求"任意 canary/栈/指针 infoleak + GOT 可写（partial RELRO）+ 无 PAC/BTI"才能把 HEIF 栈写升级为 ROP。

本轮结论：**该 infoleak 仍未找到**。

- 文件派生指针确实进了 `get_if_t+0xb8` 并被整块复制到栈（L1/L2），
  但**没有任何消费者把它按 `+0xb0` 长度往外送**；
- 唯一"确实往外送数据"的两条 PTP 通道（GetObject / SDIO_GetDeviceLog）分别
  只送**卡上文件**与**加密后的 kikilog**；
- 本地日志（`/tmp/remotelog`）虽然会打印裸指针，但既不在卡上也不在 PTP 可达路径。

⇒ **HEIF `getAreaMultiList 0x336f94` 的栈写在当前证据下仍只能判 DoS。**
若后续要打通，建议方向（不在本轮范围）：
1. `_read_data 0xeddac` 与 `_play 0xebe9c` 的 `memmove` 间接调用（通过 `libstill` vtable `+0x58` / `+0x50`，
   HEIF 的 `+0x58 = 0x33a830`，本轮**未审**）是否把 segment 数据按 `+0xb0` 长度发往解码/PTP；
2. `MtpwIfDbWrapper::getObjProperty` 的 `a5` 输出结构（`0x1c0` 字节）是否有未清零区间被整体编码进 PTP 响应。

---

## 7. 证据清单

| 文件 | 内容 |
|---|---|
| `evidence/app1_exif_get_347994.asm` | `app1_exif::get` 原指令，含 `0x347a10/0x347a18/0x347a24` 未校验 ptr/len |
| `evidence/exif_tag_get_ed0f4.asm` | `0xed0f4` tag 取值，唯一检查 `x1 != 0` |
| `evidence/init_get_if_t_eb080.c` | `_init_get_if_t`，证明 `+0xb0/+0xb8` 被清零 |
| `evidence/stillplay_play_ebe9c.c` | `_play` 反编译，`sub_341628(v54,&v8)` 调用点 |
| `evidence/libjpeg_get_33dd30.c` | `libjpeg::get`，证明不消费 `+0xb0/+0xb8` |
| `evidence/libstill_get_340ea8.c` | `libstill::get` = `return 1` |
| `evidence/getthumb_wrapper_341da4.asm` | vtable `+0x58` 调用包装（只转发 6 qword 描述符） |
| `evidence/vtables_libstill_full.txt` | libstill/libjpeg/libarw/HEIF vtable 全表（`.rela.dyn` RELATIVE 解析） |
| `evidence/jpg_analyze_33e0f4.c` | JPEG analyze，APP1/APP2 分段处理 |
| `evidence/read_data_eddac.c` | `_read_data` 全文（1449 行） |
| `evidence/MrpwDebugManager_Init_c16b4.c` | `m_LogFile = fopen("/tmp/remotelog","wb")` |
| `evidence/DebugPrint_c0890.c` | `DebugPrint` 的 `fwrite(m_LogFile)` 分支 |
| `evidence/make_device_file_compress_fa21c.c` | `kikilog_get_compress` → `malloc/memcpy` |
| `evidence/kikilog_get_compress_3f3c.c` | 同上 + `get_encrypted_kikilog` |
| `evidence/SDIOGetDeviceLog_CommandFunction_f49bc.c` | PTP 命令入口 |
| `evidence/mtpw_getObjProperty_eabc4.c` | 属性回显结构 `a5` 的填充 |
| `evidence/stillinfo_cb_ea818.c` | `memcpy(&dat_17d0e0,a0,0xdb8)` |
| `evidence/GetFileDataWithObjInfo_bd7b0.c` | PTP GetObject 数据阶段 |
| `evidence/GetObject_be27c.c` | `MrpwObjectManager::GetObject` 分派 |
| `work/libmpr.dis.gz`, `work/infra.dis.gz` | 全库反汇编（用于 210 函数交叉扫描） |
| `work/play.dis` | `_play` 0xebe9c..0xecad4 区间，用于证明无 `#176/#184` 访问 |

**未完成 / 未验证项（明确标记）**：
- 未审 `libstill` vtable `+0x50`（HEIF `0x33a3b0`）与 `+0x58`（HEIF `0x33a830`）是否按 `+0xb0` 长度转发；
- 未审 `MtpwObjectManager::GetPartialObject 0xe14cc` / `MrpwGetPartialObject::DataFunction 0xeea38` 的 offset/len 组合是否可越界；
- 未审 `mpr::PublishPublicKey 0x3585b8`（kikilog 公钥是否可替换）；
- 未在 VM/真机上验证任何结论（纯静态）。

## 8. 收尾

- 新增约 6.8 MB（反编译片段 + 2 个压缩全库反汇编 + 函数表），未复制固件/镜像，无 >1 GiB 中间物。
- 临时文件均在本目录 `work/`（已 gzip），未使用 `/tmp`。
- 未修改 `BODYDATA.DAT`、分区镜像或解包树；未触碰任何运行实例。
- **未执行回收**（本次为只读诊断）。
