# A7M5 SIDB 攻击阶段性总结（2026-11-17/18 真机马拉松）

**目标**: SD 卡 DATABASE.BIN 修复流程 → SIDB 池外写 → GOT 劫持 → system() → root
**状态**: 武器链 ①-⑥ 环已验证；⑦（真机 delta）遇到 4GB arena 硬限制但已获 libmpr 绝对基址锚点

---

## 一、本轮真机实验矩阵（22 轮，详见 MACHINE-LOG.md）

| 卡 | 设计 | 结果 |
|---|---|---|
| PROBE5 | 安全写点+位图跳5497位 | "初始化db"完整重建（**位图区放不下 idx>393216**，Load 判损坏）|
| 卡A | 前人合法布局+R 编码 strnlen@got | 死机（**相机建 idx2-4 落随机远端**）|
| 卡B | R=0x7effdb 池内 | **重建成功**：相机删根+建4条（root/bin/str/str）+ **flush 越界转储 28MB** |
| 卡D/E/F | 大R落点76/58MB/1.53GB | 全死机（落点洞）→ R 上限=池大小 0xa00000 |
| 卡G/H/I | 最简布局 | 活但不建（count-used≤0 不触发；相机不扫预置位）|
| 卡J | 完整布局+R=0x1001 | **重建对 R 不敏感**（解锁任意合法 R）|
| 卡K/L | 跨度上探 45/55MB | 45MB 活；55MB 死（跨洞）|
| 卡M | R=0x4000001 | Load 拒绝（R>池大小→完整重建）|
| 卡N/O | hint 跳段+预置 | **跨洞转储成功**：N=135MB 段 36MB；O=**3292MB 全转储**（8clip）|
| 卡P/Q/Q2 | 1clip hint 1/2/3GB | 全是媒体 arena（MP4 多份映射），无库 |
| 卡R1 | 负方向 R=0x7ff780, idx512→pool-1MB | **建成 + 4GB 回绕全脏区 → 4095MB 转储**（94.1% 非零，无洞，无库特征）|

## 二、真机机制知识库（指令级+实证）

1. **相机重建触发** = Load 成功 + `count - 已用 > 0` + 根记录 ref 还原出真实路径
2. **重建行为**：删根(idx0 清零) → 为每个 clip 建 4 条（root/bin/str/str），落点 = `0x10000 + idx×R`（32位回绕），从 `hint+1` 起找空位
3. **R 约束**：< 池大小 0xa00000（奇偶均可，真库 R=0xa0 是偶数）
4. **flush 脏区** = 每条记录标 `[idx×R, +R)` 区段，从 pool+off **越界读回**写文件同偏移 → **任意段内存转储原语**（段间洞被跳过；段内洞死）
5. **温和探测**：落点洞时相机 catch SIGSEGV（删根不建、存活不死机）
6. **hint 语义** = 最后已用位，相机从 hint+1 建 → **任意 idx 落点**（0 预置）
7. **exFAT 残留**：覆盖 10MB 时旧簇不清 → 读回数据须先比对旧卡残留（用户发现的关键方法论修正）
8. root 记录内容不可控（0x50-0x5c 全0）；字符串记录内容半可控（clip 名衍生掩码串）

## 三、核心发现：4GB 媒体 arena 硬限制

- **真机 pool+[0, 4GB) 是连续映射**（4095MB 转储 94.1% 非零、写完无洞死）
- 内容 = 媒体 arena（MP4 多份映射+KLV+4K HEVC 解码帧+缩略图 JPEG），1 个 clip 也占 >3GB
- **libmpr 不在 pool±4GB 内** → SIDB 的 32 位乘法落点（`idx×R mod 2³²`）**物理上永远打不到库区**
- "负方向"（0xFFxxxxxx 落点）= 32 位回绕同一 arena，无新空间

## 四、WBI 重大发现（并行子代理成果，`work/analyze-wbi.md`）

**WBI = 真机挂起时的 300MB 物理内存快照**（Warm Boot Image，Sony GPL 源码 warm.c 实证），1225 节已解码（前人工作）：

- **libmpr 真机加载基址 B = 0x7f5f544000**（三重实证：688/688 R_AARCH64_RELATIVE 指纹、glibc link_map l_addr、第二进程同基址 → **跨进程/开机稳定**）
- GOT 区绝对地址 = 0x7f5f96adc0（B+0x426dc0）→ **system@plt = 0x7f5f5d6f30**（B+0x92f30）可直接写入
- DRAM 基址 0x200000000（8GB），内核线性映射公式、140 个 ELF 驻留清单
- 两个进程同基址 → 真机无 ASLR 或 mmap 布局确定 → **武器内容指针可以写死**

## 五、武器化最后一环：delta = pool 绝对地址

已知 libmpr=0x7f5f544000，缺 **pool 的绝对地址**：
- pool = 插卡时 `posix_memalign(4K, 10MiB)` → 在媒体 arena 之下
- **WBI 快照可能含 pool**（若快照时相机处于插卡状态）——下一步在 WBI 1225 节里找 sidb 池特征（头部 magic `9c 0c dd 8b...` + DATABASE.BIN 内容）
- 若 pool 地址也稳定 → delta 固定 → **武器卡几何直接构造**（R 编码 delta+目标偏移——只要 delta < 0xa00000×122879 模 2³² 等式可解，落点可达）
- 若 pool 每次插卡变化 → 需单窗口内泄露+攻击（重建流程内的 infoleak）

## 六、未决问题

| 问题 | 状态 |
|---|---|
| pool 绝对地址（delta 最后一半）| ⏳ WBI 快照内搜索（高优先）|
| delta > 4GB 时落点不可达 | 需 pool 与 libmpr 距离 < 4GB（pool 高位分配时可能成立）|
| 相机重建时 pool 是否总在 arena 底部 | 未验证（开机后立刻插卡的 pool 位置）|
| flush 4GB 写盘时间 ~100s | 实验需等 3 分钟 |
| WBI 快照能否被主动触发更新（挂起→快照→读固件区）| 未探索 |

## 七、资产索引

- `MACHINE-LOG.md` — 22 轮真机实验全记录（时间戳+参数+结论）
- `build_cards.py` — 卡构造器（每卡定义留痕，构建自动落台账）
- `work/analyze-wbi.md` — WBI 内存取证报告 + `solve-libmpr-base.py`
- `work/analyze-strblk-rebuild.md` — 重建触发条件/root 内容逆向
- `work/analyze-28mb-dump.md`(素材) — flush 机制指令级（deepseek）
- `DATABASE.CARD*-BACK.BIN` — 每轮读回备份（注意残留混淆）
- `REAL-DEVICE-PLAN.md` — 原攻击计划（部分过时，机制部分仍有效）
