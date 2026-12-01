# A7M5 最终漏洞发现汇总

日期: 2026-11-16
范围: 完整调研收尾 — 所有已确认漏洞的最终状态

> **勘误（2026-11-26，以[复核专题](../2026-11-26-ringbuf-mmap-recheck/README.md)为准）**
> 本文关于 XavcsMovieReader 环形缓冲溢出（漏洞 2）的以下表述已被指令级复核推翻，下文原文保留作当时记录：
> - "最多 ~4GB" 错：`stsz` 解析器在 `0x2a2a58` 有唯一检查 `sample_size >> 24 == 0`，上限 16 MB，溢出量约 12–15 MB。
> - "48 MB 真机实验溢出已实际发生" 错：48 MB 超过上述上限，在入口即被拒，未到达 `Fsys_Read`。
> - "潜在 root / 需堆布局知识" 改为：环是独立 `mmap`（`MALLOC_MMAP_THRESHOLD_=131072`），"相邻 C++ 对象 vtable" 的利用模型不成立；能否 root 取决于环后 VMA 的身份，目前未知。
> - 4 MB 那一档在 16 MB 以内、确实触及溢出路径，但缺 `wptr` 与进程状态记录，无法定论。

## 漏洞清单

| # | 漏洞 | 类型 | 可达性 | 严重性 | 状态 |
|---|---|---|---|---|---|
| 1 | HEIF 栈溢出 | CWE-121 (栈缓冲区) | ✅ 可触发 | DoS (canary 门控) | 已记录 |
| 2 | **XavcsMovieReader 环形缓冲区溢出** | CWE-122 (堆缓冲区) | ⚠️ 条件可达 | 潜在 root | 新发现 |
| 3 | **F-MINTX-1 UPnP off-by-one** | CWE-122 (堆元数据) | ❌ 不可达 | 不可利用 | 新发现 |
| 4 | SIDB 池写入 | 任意偏移写原语 | ❌ 池自包含 | 不可利用 | 已关闭 |
| 5 | libInfraAvbbc F-01 | 16/32位累加器不一致 | ❌ 不可达 | 潜伏缺陷 | 新发现 |
| 6 | libInfraAvbbc F-02 | 32位回绕 → /dev/mem | ❌ 不可达 | 潜伏缺陷 | 新发现 |

---

## 漏洞 1: HEIF 栈溢出 (已有记录)

**位置**: libmpr.so HEIF `iref/dimg` 解析器
**机制**: `reference_count` 无上限, 按 12B/条写固定 460B 栈缓冲
**阻断**: stack canary 在缓冲后 0x1d0 处; count≥39 踩 canary → abort
**升级条件**: 需要 canary/栈 infoleak 或跳过 canary 的二次写
**当前状态**: DoS, 非 RCE

详细: `heif/FINDINGS.md`

---

## 漏洞 2: XavcsMovieReader 环形缓冲区溢出 (新发现)

### 漏洞描述

`XavcsMovieReader::_read_stream_from_file` 将 MP4 `stsz` box 的 `sample_size` 直接用作 `Fsys_Read` 的读取长度, 全程无容量钳制。

### 数据流 (六层零钳制)

```
stsz box (sample_size, 攻击者控制的 32 位值)
  ↓ sub_2a2970 (stsz 解析器): rev (大端→小端), 无钳制
  ↓ track node tn+0x110: 原值存储
  ↓ sub_297468 (采样服务): 仅钳 count/index, 不钳单个 size
  ↓ VideoSampleInfo → 请求队列 entry[+8]
  ↓ _read_stream_data: ldr w3,[entry,#8], 仅检查 !=0
  ↓ _read_stream_from_file: param_4 无容量比较
       → Fsys_Read(file, ring_buffer, round_up_512(sample_size))
  → 溢出
```

### RingBuffer 大小

代码确认: `mov w2, #0x200000` = **2 MB**

### 真机测试结果

| 测试 | 结果 |
|---|---|
| 原始视频 (零修改) | ✅ 正常播放 |
| entry[59]=4MB | 前59帧正常, 最后一帧"动态影像文件错误" |
| entry[59]=48MB + pattern | 同样"文件错误", 无崩溃 |

### 不崩的原因分析

**Kimi 终审修正**: copy_to_user 截断理论不成立 — 双段路径中 memset 先于 Fsys_Read, 如果环后面是未映射页, memset 会先崩。实际不崩 → 溢出区域可写 → **溢出可能已静默发生**。

更可能的原因:
1. 溢出数据 (视频帧) 未命中关键结构 (vtable/函数指针)
2. RingBuffer 后面的堆区域恰好没有关键对象
3. Fsys_Read 底层是 Sony 文件系统层 (PrFILE_fread → pf2_fread), 行为可能与标准 read() 不同

### 可利用性

```
代码漏洞: ✅ 存在 (四重静态验证)
实际溢出: ✅ 可达 (真机确认到达最后一帧处理)
root 利用: ⚠️ 需堆布局知识 — RingBuffer 后面是什么?
当前状态: 未证明可 RCE, 也未证明不可 RCE
```

### 下一步

需要确定:
1. RingBuffer 后面的堆布局 (哪些对象相邻?)
2. 溢出区域的实际可写范围
3. 是否有 vtable/函数指针可被覆盖

---

## 漏洞 3: F-MINTX-1 UPnP off-by-one (新发现)

### 漏洞描述

libmintx.so `upnpSoapServer::HandleRequest` @ 0x1684f4: 分配 `(n+1)*16` 字节参数数组, 写入下标 `n+1` (越界 16 字节)。

### 触发条件

```http
M-POST /upnp/control/<path> HTTP/1.1
MAN: "http://schemas.xmlsoap.org/soap/envelope/"; ns=01
User-Agent: "http://schemas.xmlsoap.org/soap/envelope/"; ns=1.51
01-SOAPACTION: "<service>#<action>"
```

### 为什么不可达

**回调表为空** — `CallbackTable::Add` 在 libmintx.so 内 0 个调用点; `UpnpPushService` 构造函数 0 个调用点; `UpnpSoapBindCallback` 无外部导入者。

```
HandleRequest 流程:
  1. 解析 SOAP body → schema 验证
  2. CallbackTable::Get(path) → NULL (表为空)
  3. sendResponse(404) → 返回
  4. Sony 兼容分支 (越界写) 不执行
```

### 真机测试结果

| 请求 | 响应 |
|---|---|
| M-POST + MAN (无 UA) | 500 err=506 (schema 失败) |
| M-POST + MAN + 1.51 UA | 500 err=506 (同上) |
| M-POST 修正后 (xmlsoap) | 404 (路径未注册) |
| 所有已注册路径 | 404 (无回调) |

### 可利用性

```
代码漏洞: ✅ 存在
可达性:   ❌ 不可达 (回调表为空, 无注册)
影响:     不可利用 (死代码路径)
```

### 修复建议

即使不可达也应修复:
1. `new[]` 分配 `(n+2)*16` 而非 `(n+1)*16`
2. 或 Sony 分支写入前检查 `i < n`

---

## 漏洞 4: SIDB 池写入 (已关闭)

**结论**: 池自包含, 写入永远在池的文件映射内, 不可逃逸到库/GOT。
**证据**: read-before-write + 零扩展 + 4 路对抗审查 (95% 置信度)。
**详细**: `m5card/DEVLOG.md` v21.2

---

## 漏洞 5-6: libInfraAvbbc 潜伏缺陷

**F-01**: 16位累加器 vs 32位写指针 → 堆越界写 (64KB 可控), 但全 runtime 树 0 调用点
**F-02**: 32位加法回绕 → `/dev/mem` 直写 (物理内存), 但 0 调用点

两者均为**潜伏缺陷** — 代码存在但当前不可达。

---

## 总结

```
已确认漏洞: 6 个
  可触发:   2 个 (HEIF DoS, MP4 溢出)
  不可达:   4 个 (UPnP, SIDB, Avbbc×2)

root 可达:  0 个确认 (MP4 溢出需堆布局知识才能确认)
```

**最大成果**: XavcsMovieReader 环形缓冲区溢出 — 代码级真实漏洞, 真机可达, 但利用需进一步堆布局分析。

**最大教训**: UPnP F-MINTX-1 是"代码存在但不可达"的典型 — 死代码路径中的漏洞。

## 补充: 最终动态验证状态

### MP4 溢出
- 真机: 前59帧正常 + 最后一帧"文件错误" → 溢出路径可达
- 不崩原因: Kimi 分析 — memset 先于 Fsys_Read, 若环后未映射 memset 先崩; 没崩 = 区域可写 = 溢出已发生但无害
- Unicorn: 函数内部状态不完整, 无法到达 Fsys_Read
- 结论: 漏洞存在且可达, 但利用需堆布局知识

### UPnP F-MINTX-1
- 真机: 全部 404/500 → 回调表为空 → 不可达
- 原因: UpnpPushService 构造函数 0 调用点 → 服务从未创建
- 结论: 真实漏洞但完全不可利用 (死代码)

### 最终状态
6 个漏洞, 0 个确认 root RCE
最接近 root: MP4 溢出 (可达但利用条件未满足)

## 补充 2: 完整利用链分析

### MP4 溢出利用路径

**已确认**:
- stsz sample_size 全链路零钳制 (四重验证)
- 真机可达 (前59帧正常 + 最后一帧"文件错误")
- 溢出发生但无害 (无崩溃)

**利用障碍**:
1. RingBuffer 是 2MB 大分配 → 走 mmap (非 brk 堆)
2. mmap 分配后面可能是未映射空间 → copy_to_user 截断
3. 但 Kimi 指出: memset 先于 Fsys_Read, 若未映射 memset 先崩 → 没崩 = 区域可写
4. 所以溢出确实发生了, 但溢出数据 (视频帧) 未命中关键结构

**要完成利用需要**:
- 知道 RingBuffer 后面的堆布局
- 用定向 payload 命中函数指针/vtable
- 或用信息泄露确定地址后精确构造

### UPnP F-MINTX-1 利用路径

**已确认不可达**:
- 回调表为空 (无注册)
- HandleRequest 找不到路径 → 404
- Sony 分支不执行

**唯一可能的触发条件**:
- 需要修改固件注册回调 (超出攻击模型)
- 或找到其他进入 HandleRequest 的路径 (未发现)

### 最终状态

```
漏洞总数: 6 个
可触发:   2 个 (HEIF DoS, MP4 溢出)
不可达:   4 个 (UPnP, SIDB, Avbbc×2)
root RCE: 0 个确认
```


## 补充 3: UPnP 剩余面审计完成

### 结果
- SSDP: 无漏洞 (接收/响应/列表项全部有界)
- GENA: 无漏洞 (SID/CALLBACK/TIMEOUT 解析正确)
- HTTP GET: 无漏洞 (路径规范化有缺陷但仅泄露一级父目录名)
- SOAP: F-MINTX-1 确认存在但不可达 (回调表为空)

### 新发现 (低危)
- GET-..-PARENT-ESCAPE: 路径规范化缺陷, 仅一级父目录
- GENA-UNSUB-HOLD: 5s 线程占用 DoS (非内存安全)

### 最终状态
UPnP 栈全面审计完成, 无新可利用漏洞

## 2026-11-18 更新: 环形缓冲分配机制破解 (VULN-2 利用分析推进)

- **分配确认**: 播放路径 2MB 环形缓冲 = `operator new[](0x200000)` (libmpr.so 0x15b0c8, 辅助函数 0x15b07c 被主流程调用 6 次) → glibc malloc(2MB) → **mmap 独立映射**。
- **排除备选**: 非 DMM 物理内存 (AllocDmmMemory 在 libmpr 内 0 调用者); 非跨进程共享内存 (0x15d3a4 代理是编辑写入路径)。
- **Fsys_Read 无 <2GB 上限** (libInfraFsys.so 0x35c1c 仅 bit31 检查)。
- **48MB 真机实验重解读**: entry[59] 起点 0x7869AC, 尾部 56.7MB 可读 → 48MB 完整读取 → **46MB 溢出已实际发生, 相机存活** (早前短读理论错误)。
- 待真机 ladder 区分: 相邻映射吸收破坏 vs 驱动层静默失败 (工具 `../2026-11-10-root-vuln/thumb-audit/ringbuf_ladder.py`)。
