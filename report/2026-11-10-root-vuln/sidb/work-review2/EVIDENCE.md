# SIDB→GOT→system 关闭结论重审 — 证据包 (2026-11-18)

## 任务
对抗性重审以下结论: "SIDB 写原语受 read-before-write 结构保护, 池自包含, GOT 覆写不可达, 95% 置信关闭"。
**你的任务是否定或确认这个关闭结论**。以下是本轮主会话新发现的反证, 请独立验证每一条, 并寻找我们没发现的路径。

## 攻击模型
- 攻击者可完全控制 SD 卡上的 SIDB 数据库文件 (DATABASE.BIN / MEDAPRO 体系, exFAT)
- 插卡自动触发 sidb::Load → 解析 → 写原语激活
- 目标: libmpr.so 进程 (root) 内的 GOT/函数指针 → system("/bin/sh") 类原语
- 目标库: /home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so
  SHA256 23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a

## 关键地址 (libmpr.so 内偏移)
- sidb::CreateStringRecord @ 0x1f2248 (660B) — 写原语
- sidb::CreateArrayBinaryRecord @ 0x1f2dcc (712B)
- sidb::headerStructure::FindNextIndex @ 0x1e9cd0 (128B)
- sidb::Init @ 0x1f3a9c (1008B) — 池分配
- sidb::Load @ 0x20e65c (2608B) — 文件载入
- sidb::CreateDBFile @ 0x20f100
- gp_db 全局 @ 0x506040 (GOT slot 0x4275e0)
- strnlen@got=0x42D4B0, system@got=0x42C368, .got.plt ≈ 0x428fe8 起
- RELRO: [0x41EBE0, 0x429000) 只读? — 注意 .got.plt 的范围要你自己验证

## 原关闭结论的四大支柱 (需逐条攻击)
1. **零扩展**: CreateStringRecord 0x1f23d0 `mul w0,w24,w0` → `add x27,x0,x1` — 偏移∈[0,4GB), 不能负
2. **read-before-write**: 0x1f23d8 `ldrb w2,[x0,x1]` 在 strncpy(0x1f23fc `__strncpy_chk(dst,src,len,0x94)`) 之前
3. **池自包含/自扩张**: "池总能扩到覆盖写入" (hint 实验 144→500MiB)
4. **几何**: M1 实测 libmpr 在池上方 +0x61de8000 (1.53GiB), 10/12 QEMU 样本恒定

## ★ 本轮新反证 (主会话发现, 请独立验证!)

### N1. 池是固定 10MiB, 无扩张代码
sidb::Init 0x1f3d8c-0x1f3d98:
```asm
mov  x2, #0xa00000        ; 10 MiB 硬编码
mov  x1, #0x1000          ; 4K 对齐
bl   posix_memalign       ; 全库唯一一处 posix_memalign
```
全库扫描: sidb 区域 (0x1e9000-0x223000) 内 malloc 仅 3 处 (sidbhash::regist 小块 / Init×2),
mmap PLT (0x91040) 在 sidb 区域 0 调用, mremap 无导入, realloc 仅 sidbhash (小块)。
**没有任何代码路径能把池变大。** "hint→500MiB 池" 的实验解释需要重新审视。

### N2. sidb::Load 的无界读 (新候选溢出)
sidb::Load 0x20e8cc-0x20e924:
```asm
ldr  w25, [x19, #0x2c]      ; w25 = [pool+0x2c] ← DB 头部的"总长"字段, 来自文件!
...
sub  w25, w25, #0x10000
add  x1, x19, #0x10000      ; buf = pool + 0x10000
mov  w2, w25
bl   Fsys_Read              ; 读 (header总长-0x10000) 字节进 10MiB 池, 无池大小校验!
```
若文件头部 [0x2c] 字段 > 0xA00000+0x10000 → 线性溢出 10MiB 池, 内容=文件字节(全可控)。
注意内核 read() 对未映射用户缓冲返回 EFAULT/partial 而非崩溃 — 读到第一个未映射页为止。
之后 0x20e92c `cmp x1,w25,uxtw; b.ne` → 0x404 错误 → DB 拒载。但池内已留下溢出数据。

### N3. read-before-write 不保护已映射目标
保护逻辑是 "目标页未映射 → ldrb 先崩"。但 libmpr 自己就在池上方 (+1.53GiB, M1 实测),
是已映射页! 偏移指向 libmpr 的 GOT 时: ldrb 成功 → strncpy 直接写进 GOT。
支柱 2 只排除"未映射目标", 不排除"库目标"。

### N4. idx×recsize 命中 GOT 的算术可行性
- idx 来源: FindNextIndex @ 0x1e9cd0: 扫描位图, 返回 pos % w4, w4=[pool+0x44] (文件控制)
- R 来源: [pool+0x30] recsize (文件控制), 需 >43 ("R≤43 使 DB 无效" — 验证此说!)
- 位图词位于 pool+(i+0x800)*8 = pool+0x4000+8i; w4 大时位图延伸出 0x10000 头部, 覆盖
  记录区 — 记录区内容也是攻击者文件字节 → "位图自由位"可伪造在任意位置
- 目标: pool+0x10000+idx×R 落进 libmpr .got.plt ±147B (strncpy dst+len 覆盖窗口)
- 示例: delta=0x61DE8000, GOT 目标绝对偏移 0x6220AFE8; R=64, idx=25741588, idx×64=0x6220AEC0,
  差 40 ≤147 ✓; 需要 w4 > 25741588 → 位图 = w4/8 字节 ≈ 3.2MB < 10MiB 池 ✓ 全程已映射
- 剩余: 写内容是 ≤148B 无 NUL 的路径字符串, LAYOUT.md 已分析部分覆盖指针的可行性

### N5. 原实验的解释矛盾
池只有 10MiB, 但 DEAD BEEF 曾落盘到文件 143MiB 偏移 (v21)。若写经 CreateStringRecord,
pool+143MiB 未映射应 SIGSEGV, 何以落盘? 候选解释: (a) N2 的 Load 溢出先铺了数据,
相机重建流程把池/缓冲内容回写文件; (b) v15.1 说的 E 变体 (野写+pwrite 落盘) — 当时被
v21 撤回, 但 v21 的"池扩张"解释现在看无代码依据。请重新评估 v15-v21 的实验观测哪个解释成立。

## 需要你回答的核心问题
Q1. N1 是否成立: 全库确无池扩张代码? (用工具自己扫, 别信我)
Q2. N2 是否成立: Load 的 Fsys_Read 长度无池大小校验? 真机上 Fsys_Read→内核 read 的 EFAULT
    语义下, 攻击者能期待什么落点?
Q3. N3+N4: 从 FindNextIndex 到 strncpy 的整条链, idx/R/w4/hint 每个字段有无载入时校验
    (范围检查/一致性检查) 阻断伪造? R>43 的说法哪里来的, 是否真实?
Q4. 位图延伸进记录区 (N4) 的前提: 记录区在载入后就是文件字节吗? (Load 只读到 [pool+0x2c],
    若 [pool+0x2c] 只给到 0x10000+小量, 记录区是 0 — 位图词=0=全空闲, 扫描行为如何?)
Q5. RELRO 状态: .got.plt 是否可写? (检查 PT_GNU_RELRO 覆盖范围与 .got.plt 的关系;
    BIND_NOW?) 若只读, GOT 目标作废, 找替代目标 (vtable in .data.rel.ro? __stack_chk_guard?)
Q6. 综合裁定: 给出 "SIDB→GOT 链" 的可达性结论 + 置信度, 与原 95% 关闭结论对比。

## 工具
- python3 + capstone 反汇编 (PYTHONPATH=/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps)
- 已提取的关键函数反汇编: 见本目录 sidb_review_funcs.txt (FindNextIndex/CreateStringRecord/CreateArrayBinaryRecord 全量)
- seg1 PT_LOAD vaddr=0 offset=0 filesz=0x40E6E8; seg2 offset=0x40EBE0 vaddr=0x41EBE0
- PLT: plt_addr = 0x8c840+32+i*16 (i = .rela.plt 序号)
- 历史证据: ../sidb/LAYOUT.md, ../sidb/FINDINGS.md, ../m5card/DEVLOG.md (v15-v21)

## 输出要求
- 每条新反证 N1-N5: 确认/否定 + 指令级证据
- Q1-Q6 逐题回答
- 最终: 原关闭结论 维持/推翻/降级 + 新置信度
- 把完整报告写到指定输出文件
