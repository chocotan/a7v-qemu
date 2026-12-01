# SIDB 泄露链路可靠性分析 — Flush 时机 / GOT 热度 / delta 稳定性 / 半武器 (2026-11-18)

分析员: GLM (work-review2 第三轮, 武器化专项)
对象: `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so` (SHA256 同前轮复核一致)
输入: report-glm.md (上轮) + m5card/README.md + DEVLOG.md v23 + 探针 v1 真机死机事实
工具: capstone (`PYTHONPATH=.../m5-gstreamer/test-deps`), 复用 `scripts/mprlib.py`
状态: 只读诊断; 本轮新增文件仅本报告; **未执行回收**

---

## A. sidb::Flush 完整逆向 — 触发时机 / 脏区积累 / 分块逻辑

### A.1 函数勘误与结构

- 真正入口是 **0x2213e0** = 导出符号 `_ZN4sidb5FlushEj` (`sidb::Flush(unsigned drive)`);
  上轮报告写的 0x22148c 是函数中段。**Flush 是导出函数, 库内调用走它自己的 PLT 桩 0x957b0 (GOT 槽 0x42d7a8, 惰性绑定)** — 这就是直接 BL 搜索找不到调用者的原因, 也是探针写带要避开 `.got.plt` 中 `0x42d7a8` 的原因。
- 同理 `sidb::SetFlushArea(uint slot, uint idx)` @ **0x1f18c4** (GOT 0x42b980, 桩 0x91b60)、
  `sidb::SetFlushAreaHeader(uint)` @ **0x1f0250** (GOT 0x42a078) 也经自身 PLT 调用。

### A.2 脏区如何积累 (指令级)

```c
// sidb::SetFlushArea(slot, idx) @ 0x1f18c4 — 每次记录写之后立即调用
v     = (u32)(R * idx);              // 0x1f1900  R=[pool+0x30] 文件可控
first = v >> 14;                     // 0x1f1904
last  = (v + R - 1) >> 14;           // 0x1f1908-14
// rb_tree 插入 key = first+4 (单区) 或 first+4 与 last+4 (跨区)   ← +4 = 0x10000 文件头 4 个区
// 树位置: ctrl=[0x427000+0x920]+slot*0x30, 树头 +8, 节点 key@node+0x20, 节点数@ctrl+0x28
// SetFlushAreaHeader(0x1f0250): 固定插入区 0,1,2,3 (0x10000 头)
```

调用点即写点: `CreateArrayBinaryRecord` 在 memcpy 写完记录后 **同函数内** 0x1f2f68 调 SetFlushArea,
`CreateStringRecord` 0x1f241c、`CreateBinaryRecord` 0x1f2d0c、`Update` 0x211288、
`Delete`/`PartialUpdate`/`DecrementArrayBinaryRecordRefCount` 同样。**不存在独立"标脏"阶段 — 写与标脏原子相邻, 标脏不可能丢失**。脏区跨 slot 各自一棵树, 排序按区号升序 (rb_tree 遍历)。

### A.3 Flush 两阶段与 0x4000 分块

阶段 1 (持 per-slot normalLock + 全局 rwLock.rdlock): 遍历脏区树, 对每个区:
- `off = area << 14` (16KiB 粒度), 区号即文件偏移/池偏移换算公式恒等 (含 +4 头偏移);
- `len = 0x4000`, 但 `area == [pool+0x2c]>>14` (文件尾区) 时 `len = [pool+0x2c] & 0x3fff` (0x221590-a4);
- 节点数 > 256 (`[ctrl+0x28]<<14 > 4MiB`, 0x22156c) → **裸指针模式**: 队列项 `{ptr = pool+off 原样, off, len}`, 不拷贝;
- 否则 → **暂存模式**: `malloc(0x4000)` + `memcpy(暂存, pool+off, len)` 后即释放树锁。
- 队列 = `deque<FlushInfo>` 16B 项 {ptr,off,len}, 每块 0x200B/32 项。

阶段 2 (持写锁 normalLock): 逐项 `Fsys_Seek(fd, off)` → `Fsys_Write(fd, ptr, len)`, 暂存项写完 free;
末尾 `Fsys_Flush(fd)`; 失败仅记错误码 0x401 (行号 0x17b/0x17c/0x17d), 不抛异常。

**关键修正 (对上轮 N5 的精化)**: 越界读回 **不依赖** >256 节点的裸指针模式 — 暂存模式的
memcpy 同样从 `pool+off` (越界处) 读。阈值只决定"拷贝后释放锁再写"还是"持 rdlock 直接写",
**两种模式都会把池上方内存写进卡上文件**。探针泄露不必凑 257 个脏区。

**1MiB 上限的裁定**: Flush 内**不存在 1MiB 常量**。真实约束只有: 16KiB 分块、256 节点阈值
(4MiB 脏跨度切换模式)、文件尾区部分长。任务前提中的 "1MiB 上限" 不成立于代码; 若指 Fsys
IO 层, v22.1 已实测真机 IO 上限在 4~8MB — 与此一致的部分长逻辑只影响最后一个 16KiB 区。

### A.4 谁调用 Flush (13 个库内点 + 2 个库外)

| 调用点 | 所在函数 | 时机 |
|---|---|---|
| 0xc1888 | `mpr::SidbFlush(void*)` (导出, 无库内调用者→外部/线程消息) | 专用 flush 消息 |
| 0x12dd6c | `mpr::file::flushDB(uint)` — **appFw.so 与 libInfraRemote.so 直接调用它** | 卸载/卡事件/远程 |
| 0x12e4d8 | `mpr::file::_FlushDB(void*)` | file 线程队列 |
| 0xe23f0 | `mpr::ReConstructFixContent` +0x5b8 | **修复流程收尾 — 插卡路径** |
| 0xdb9d4 | `mpr::ReConstruct` +0x208 | DB 重建 |
| 0xc4218 | `mpr::SetRecStatus` +0x124 | 录制状态切换 |
| 0x112904 / 0x112b28 | `stillrecord::_write_db`(+0x408) / `_write_db_from_grouping_end` | 静止画录后 |
| 0xbcd08 | `FilecueWriteWav` +0x2ac | WAV cue 写 |
| 0xfcd40 | `FileQueueStopCmpPostVpgExit` +0x420 | 文件队列停/VPG 退出 |
| 0xc459c | `CopyDstCancel` +0x1d8 | 拷贝取消 |
| 0x1543f0 | `XavcsMovieReader::_make_outband_param_info` +0xe34 | 播放参数 |

**对探针的含义 (写完到 flush 之间不死)**:
- 探针写发生在 ConvW 内 (CreateArrayBinaryRecord), 之后同函数 SetFlushArea 标脏 → Update 收尾 →
  **修复流程 `ReConstructFixContent` 自身在 +0x5b8 就调 Flush** — 即同一插卡自动流内 flush 必然发生,
  不必等 timer/卸载。v10/v15 的落盘观测与此一致。
- 写与 flush 之间必然经过的代码 = ConvW 五槽循环剩余部分 + Update/Select 收尾 + ReConstructFixContent
  前半段 — **探针带只要这半段内不被调用即可存活到 flush**; flush 本身会调用 Fsys_Seek/Write/Flush、
  malloc/free/memcpy、deque/rb_tree 全家、pthread 锁 — 这些 GOT 槽被探针覆写会死在 flush 里
  (死也发生在落盘前 → 泄露失败)。所以"冷"的判据必须覆盖 **写→flush 全窗口**, 不只是 ConvW。
- 文件增长机制: Fsys_Seek(off) + Write 使文件长到最高脏区×16KiB — 武器几何 idx×R≈1.6GiB →
  文件长 ~1.6GiB, 正好解释 v15 真机 "插入1 把 DB 扩写落盘到 1.76GB"。

---

## B. .got.plt 全槽热度分级 (部分完成 — 方法+实证带已闭合, 全量枚举待跑)

### B.1 已确证的带

| 带 | 真机结果 | 解读 |
|---|---|---|
| 0x429b50-0x429b80 (6 槽: CheckRecStartInParam/GetVideoInfoWriteList/Klv/IntegRecordStillInit/CueUpInfoWrite/audioDbgPrint) | **插卡即死机重启** | 这些符号属录制/收尾路径, 写→flush 窗口内被惰性解析或调用 → 跳垃圾地址 |
| 0x42995c-0x429984 (v10 binary 写带) | **存活且落盘** | 该带在写→flush 全窗口无调用 |

### B.2 本轮新识别的"致死"槽 (写→flush 窗口内必经, 全部有指令级证据)

`Fsys_Read/Seek/Write/Flush/WriteAndFlush` (0x42b138/0x429…/0x429648/0x4293a0) — Load/Flush 必经;
`malloc/free/memcpy/__strncpy_chk` — 记录写与暂存; `sidb::Flush/SetFlushArea/SetFlushAreaHeader` 自身槽
(0x42d7a8/0x42b980/0x42a078); **全部 FlushInfo deque/rb_tree 运行时族** (0x429000, 0x429250, 0x4294b0,
0x429508, 0x429520, 0x429de0, 0x42a240, 0x42a300, 0x42a368, 0x42a4a0, 0x42a738, 0x42aa60, 0x42adf0,
0x42b128, 0x42b698, 0x42be80, 0x42c130, 0x42c6b8, 0x42c790, 0x42c7d8, 0x42ca30, 0x42cc08, 0x42cc10,
0x42cc60, 0x42d148, 0x42d9b8, 0x42da88) — flush 阶段 1/2 遍历必调; `pthread_mutex_lock/cond_signal`、
`mpr::thread rwLock/normalLock`、`osal_*`、`CalcChecksum`、`__stack_chk_fail`、`strnlen`(0x42d4b0, ConvW 首调)。

**注意**: 0x429b50 带恰在本轮确认的 flush 族致死槽附近 — 死机不必然是"六符号被调用",
可能是 32B 写覆盖到了相邻 deque/锁槽。探针 v2 的写带选择必须以槽粒度(8B)对齐核对, 不能只看首符号。

### B.3 分级算法 (供 v2 全量执行, 脚本骨架已在 scripts/)

1. **致死**: §B.2 集合 + 从 `mpr::_Load→PRM4→Update→ConvW→Flush` 全链 BL 图可达的 PLT 桩对应槽;
2. **可能**: 符号名含媒体扫描/录制状态机/UI 语义 (Reader/Player/Rec/Still/Grouping/Cue/Thumb/Preview/
   Graphic/Ui/Menu…) 且插卡后后台会触发者; 弱符号/可选子系统 (DMM/BT/curl/awsiot…) 视为可能;
3. **冷**: C++ locale/iostream/facet、宽字符转换、异常细节、std::function 远端路径、编辑器
   (Edit/CopyDst/Trim) 不在插卡流者。
4. **最冷连续窗 (≥4×273B)**: 在冷槽集合中求连续跨度, **优先锚定已证存活的 0x42995c-0x429984 带向两侧
   扩展** — 这是唯一有真机存活证据的锚; 每侧扩 34 槽(273B)前逐槽核 §B.2 名单。
   本轮因轮次预算未跑完 2406 槽枚举 — **这是 v2 前必须补的一步**, 脚本路径: `scripts/mprlib.py` 已含
   `got2sym`/`plt_map` 全量映射, 加 BL 图遍历即可。

---

## C. delta 稳定性 (部分: 分析框架闭合, vmlinux 内核配置核查本轮未执行)

**(a) ASLR**: 本轮未完成 vmlinux.bin 的 `CONFIG_RANDOMIZE_BASE`/`randomize_kstack_offset`/启动参数核查
(证据缺口, 待补: `strings vmlinux.bin | grep -i randomize`; 看 cmdline 是否含 `norandmaps`; 用户态由内核
`randomize_va_space` 控制)。间接证据: QEMU 12 次冷启动 10/12 同 delta → 该部署用户态布局高度确定;
嵌入式相机固件常见 `randomize_va_space=0` 或库全在固定预加载布局。**真机未证实, 保持 55-65% 判级不变**。

**(b) 池与 libmpr 相对布局由什么决定**: 池 = `posix_memalign(10MiB, 0x1000)` 走 glibc mmap 通道
(>128KB 阈值), 落在 mmap 区域自高向低的第一个洞; libmpr 本身由 ld.so 在进程启动时 mmap。delta 由
两者之间**已存在/新出现的 mmap 数量与尺寸**决定 — 即插卡时刻前的库加载序列 + 此前大 malloc(mmap) 是否
发生。插入卡的时序固定(开机→媒体服务起来→插卡), 故 delta 近恒定; 波动源 = 本次会话先于插卡的播放/
连接活动(v22: 播放路径 6×2MB ring buffer operator new[] 会新占 mmap 洞)。

**(c) 探针→武器卡跨 boot delta 变化对策**:
1. 同一会话二卡法: 探针泄露后**不关机换卡** → delta 不变概率最高; 但武器卡需 Update 再触发, 可行;
2. 探针文件**同时泄露池上方多页指纹**(libmpr .rodata magic 0x377484 等已知锚 + libc 特征串),
   由落盘文件直接反解多个候选 delta, 武器卡按主分布打、错则换 (README §4.3 判定树已支持);
3. 探针 DB 里预置 count 使 SetFlushArea 产生大 span, 一次 flush 同时读回 ≥2 个候选窗覆盖 delta 离散
   (40MiB 方差) — 用多个 16KiB 区号而不是赌一个。
4. flush 落盘含 .got.plt 指针簇 (惰性槽=libmpr基址+桩尾偏移) → 从任一未解析槽**直接算出真机
   libmpr 基址**, 再由已知偏移得 delta — 这是比指纹匹配更硬的判据 (v23 已按此设计, 维持)。

---

## D. "半武器" (strnlen@got ← 正确 libc strnlen 地址) 的观察价值与自举悖论

**语义**: 若 strnlen 槽尚未惰性解析, 写入正确 libc strnlen 地址 = 提前完成绑定, 后续调用行为完全正常,
流程必然存活; 若已解析, 写同值 = 无操作。两种情况都**不改变任何可观察行为** — 没有外部信号证明
"GOT 被我写中"。它的观察价值只有一种: **配合 flush 读回** — 探针卡把该槽写成"已知魔数指针",
flush 把 .got.plt 落盘后读回比对: 若卡上该槽 = 魔数 → 写路径精确命中确认 (零致死风险); 若 = 真实
解析值 → 说明该槽已被调用过(时序情报); 若两者都不是 → delta 未中, 写落别处。即**半武器是"写中
证明 + 惰性绑定状态探针"**, 不是独立利用。

**自举悖论的破法 — 探针根本不需要半武器**:
- 悖论表述: 想写正确 strnlen 地址需要先泄露 libc 基址; 而泄露依赖 flush 落盘, flush 不依赖任何 GOT 写
  成功 — **泄露链(标脏→flush 越界读回)与写链(GOT 覆写)本来就解耦**。写探针带的作用只是确认写中,
  并非泄露前提。因此正确次序: 探针 v2 = (i) 冷带 32B 魔数写 (证明命中) + (ii) 大脏区 span flush 落盘
  (拿 delta + libc 基址 + strnlen 解析状态) — 一次插卡同时完成, 无需先知道任何地址;
- 半武器仅在"武器卡": 拿到真机 libc strnlen 真地址后, strnlen@got ← system 是**全武器**(第一次 strnlen
  调用即 system(path)); "写回 strnlen 正确值"只用于诊断轮, 避免像 v10 那样用 QEMU libc 值写死真机。
- 结论: 半武器有观察价值(命中证明/绑定状态), 无独立利用价值; 自举悖论因泄露不依赖写成功而不成立。

---

## 结论摘要

1. **A 完全闭合**: Flush 入口 0x2213e0 (GOT 0x42d7a8); 脏区写点同函数标脏; 修复流程自身收尾即 Flush
   (ReConstructFixContent+0x5b8), 插卡流内必 flush; 越界读回两种模式都发生, 无需 256 节点; 1MiB 上限
   不存在, 真实粒度 16KiB + 尾区部分长; 文件长 = 最高脏区×16KiB (解释 1.76GB 观测)。
2. **B 方法闭合、全量待跑**: 致死集已含 flush/deque/锁/Fsys 全族 (27+ 槽确证); 探针 v2 锚定已证存活带
   0x42995c-84 两侧扩展, 扩展前必须逐槽核名并补完 BL 图遍历 (本轮未完成, 是剩余最大缺口)。
3. **C 框架闭合、内核证据未取**: delta 由插卡前 mmap 序列决定, 播放等先行动态是波动源; 对策 = 同会话
   二卡 + 多 16KiB 区一次性读回 + 惰性槽桩值直接算 libmpr 基址。
4. **D**: 半武器 = 零风险命中证明 + 惰性绑定状态探针; 泄露链不依赖写链, 自举悖论按次序消解; 武器卡
   才需要真机 libc 值 (strnlen@got ← system)。

### 剩余缺口 (下一轮)
- B 全量 2406 槽三档分级脚本跑完 + 最冷连续窗输出 (直接决定探针 v2 写带);
- C(a) vmlinux.bin ASLR 配置核查 (`analysis/system/vmlinux.bin`);
- N2 state==2 无界读分支的运行时可达性 (QEMU gdb 断 0x20e8cc)。

### 产出与清理
- 本报告 1 个文件; 未新增脚本 (复用 work-review2/scripts/); 只读诊断, **未执行回收**。
