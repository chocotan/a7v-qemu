# A7M5 libmpr.so — HEIF 解析链只读审计（主会话整理，基于子代理证据）

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
- SHA-256：`23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
- 方式：`kuna` 反编译 + `aarch64-linux-gnu-objdump` + 手工解析 `.rela.dyn` vtable；只读，未运行 VM/真机。
- 说明：子代理到回合上限，未落 FINDINGS；主会话按原指令复核了 `0x33448c/0x336f94/0x331234/0x330890/0x32a158` 的关键片段。

## 0. 结论

**HEIF 路径存在“文件 count → 固定栈数组写”的已验证越界写；但写被 stack canary 门控，当前只能证明 DoS，不能证明 root。**

- 输入：卡上任意文件名以 `.HIF` 结尾的文件（`sub_e9ea8` 只看扩展名，不校验魔数）。
- 写原语：`iref/dimg` 的 `reference_count` 无上限，`getImageInfo 0x33448c` 按 count 循环写 12 字节/条到 460 字节栈缓冲。
- 阻断：canary 在缓冲后 `0x1d0` 处；`count ≥ 39` 先踩 canary，`__stack_chk_fail` abort。
- 升级条件：需要 canary/栈 infoleak，或找到能跳过 canary 的二次写；本轮都没有找到。

## 1. 可达性

```text
文件名 .HIF
  └─ sub_e9ea8 0xe9ea8        // 末 4 字节 strncasecmp(".HIF") → 4
       └─ stillutil::creater 0xe9e1c   // type 4 → operator new(0x1448)
            └─ libstill::ana_if 0x341740
                 └─ vtable 0x426560 +0x30 = HEIF analyze 0x33a02c
```

- `mpr::stillplay::getRecordInfo 0xeb158` 分配 `0x40000` 缓冲，`Fsys_Read` 后调用 `ana_if`。
- 同一路径可由 PTP `getObjProperty 0xeabc4` / `CheckContentsError 0xeb204` 触发（`libInfraRemote.so`）。
- 不要求文件头合法；解析器内部再检查 `ftyp/meta` 等结构。

## 2. 已验证的越界写

### 2.1 count 来源无上限

`checkIref 0x330890` 读取 `iref` 的 `reference_count`（大端 16 位），检查：

```c
if (refcount == 0) error;
if (remaining - 0xc < refcount * 2) error;
remaining = (remaining - 0xc) - refcount * 2;
```

**没有 `refcount <= N` 的上限**。`getGridComponentNum 0x331234` 把它原样返回（`& 0xffff`）。

### 2.2 写循环

`getImageInfo 0x33448c`：

```asm
334544  add  x1, sp, #0x9e
334548  bl   0x331234              ; w0 = refcount
334550  and  w25, w0, #0xffff      ; count，无上限
334554  mov  x2, #0x1cc
33455c  mov  x0, x20
334560  mov  w1, #0
334568  bl   memset                ; 清 0x1cc 字节
...
334684  str  w25, [x3], #4         ; 写 count
...
334710  ldr  w0, [sp,#0x160]
334714  add  w4, w4, #1
334718  str  w0, [x3]              ; extent.offset
33471c  cmp  w25, w4
334720  ldr  w0, [sp,#0x164]
334724  add  x3, x3, #0xc
334728  stur w0, [x3,#-8]          ; extent.length
33472c  b.hi 0x334688              ; 无容量检查
```

- 输出从 `a2+4` 开始，每 12 字节一条：`offset` 4B、`length` 4B、4B 空洞。
- `a2` 是调用方 `getAreaMultiList 0x336f94` 的栈缓冲：`memset(a2,0,0x1cc)`，canary 在 `sp+0x228`。
- `a2 = sp+0x58`，因此 canary 相对 `a2` 的偏移是 `0x1d0`。
- `count=39` 时，第 39 条（i=38）的 `length` 写到 `a2+0x1d0`，即 canary 前 4 字节。
- `count=0xffff` 时，写约 786 KB 栈，必然先踩 canary，再踩 saved x29/x30/返回地址。

### 2.3 为什么不是 root

- 写指针单调递增、步长固定 12；canary 在返回地址之前，无法跳过。
- 写值来自文件（extent offset/length），但 canary 是随机值，无 infoleak 时不能写回原值。
- canary 校验失败 → `__stack_chk_fail` → abort；当前最高后果是**可靠 DoS / 进程重启**。
- 若未来找到 canary/栈 infoleak，配合 partial RELRO（GOT 可写）与无 PAC/BTI，可升级为 ROP。

## 3. 二级放大候选（未完全复核）

子代理报告：`count ∈ [10,37]` 时不碰 canary，但会把 `AREA_MULTI_LIST_T` 的 `slot1.num/slot2.num` 覆写成 extent 值；
`getFixInfo 0x32a158` 再用它作 32 位循环上界，二次溢出 analyze `0x33a02c` 的 636 字节栈缓冲
（canary 在 `a2+0x280`，`i=39` 命中）。

主会话已确认 `0x32a158` 的输出循环存在（`while (v10 < [a0+0x6b])`，每次写 8 字节、步长 0xc），
但**未逐指令复核**“slot1.num/slot2.num 被第一次溢出改写后传入”的完整数据流。此条按 candidate 处理。

## 4. OOB 读（非写）

- `anaBox 0x333c48`：只用总长 `a2 < v3` 校验，未减 `v12`；metabox 可声明 `size <= 总长` 但位于缓冲尾部，最多约 `0x3f000` 字节越界读。
- `getExtent 0x3333a4`：`iloc` item 循环按 `item_count`（u16）走 16 字节步长，可越界读最多约 1 MB。

两者都是读，配合 `memcmp/strncmp` 可致崩溃，不构成直接写。

## 5. 证据

`evidence/` 下的关键文件：

- `dis_33448c.txt`：count 读取、`str w25,[x3],#4`、12 字节循环、`b.hi` 无界。
- `dis_336f94.txt`：`memset(a2,0,0x1cc)`、canary `sp+0x228`、调用 `0x33448c`。
- `dis_32a158.txt`：`getFixInfo` 的输出循环。
- `331234_x.c`、`f_332de8.c`、`f_336f94.c`。

复现：

```bash
kuna decompile <libmpr.so> 0x33448c
kuna decompile <libmpr.so> 0x336f94
aarch64-linux-gnu-objdump -d --start-address=0x334684 --stop-address=0x334730 <libmpr.so>
```

## 6. 未决

- UI/PTP 触发 `getRecordInfo` 的具体入口未逐一枚举（扩展名判型已证实）。
- `0x350e24` 对 `Fsys_Read` 长度的 clamp 公式未核对；若缺失，`Fsys_Read` 本身可能溢出 0x40000 缓冲（高危未知项）。
- 二级放大的完整数据流未逐指令复核。
- 未做动态验证（QEMU/真机）。
