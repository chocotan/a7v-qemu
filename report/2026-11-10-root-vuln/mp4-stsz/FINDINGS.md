# A7M5 `libmpr.so` — MP4 `stsz` F1 校验缺口的下游消费证明

日期：2026-11-10（并行 worker，方向：闭合 F1）
上游报告：`../mp4-tables/FINDINGS.md`（F1 = `0x2c67f8 cbz x3,0x2c683c`）
目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
SHA-256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（本轮复核一致）
方式：只读静态反编译 + 原指令编码核对（`evidence/verify_sites.py`，**67/67 match**）。
未运行 VM/真机，未改固件，未用 `/tmp`。

---

## 0. 结论先行

### F1 最终判定：**下游有完整防护，且 F1 写入的字段根本不是采样大小服务的输入 —— 不是可利用的 OOB（读或写）。**

三条独立的闭合理由，任一条都足以否掉“OOB”：

| # | 结论 | 关键指令证据 | 置信度 |
|---|---|---|---|
| **A** | `sample_count` 在**另一个** stsz 解析器里被重新夹紧：`count = min(payload剩余字节/esize, 文件声明count)`；F1 那个解析器（`sub_2c66f4`）写的是 **box 层对象**，采样大小服务读的是 **record-info 层 track node**，两者不是同一个对象 | `0x29f674 udiv` + `0x29f680 csel`（=min）+ `0x2ab084 bl`（写 `tn+0x118`） | 高 |
| **B** | 即便强行走 F1 的字段，per-sample 表的每个元素是**按需从文件重读**的（seek + read），不是索引堆数组；读取条数被 `min(cap,1000,total-idx+1)` 夹住，缓冲区 `= cap*stride`（64 位 `umull`），装块前再查 `count <= cap` | `0x29506c/0x295078/0x29507c`、`0x295088-0x295094`、`0x294d74-0x294d7c`、`0x299ba4` | 高 |
| **C** | 服务函数内三道边界：`total!=0`（`0x2974e4`）、`total >= start+count-1`（`0x2974f0`）、逐条 `idx < 块 end`（`0x29758c/0x297590`）；且 `end` 只随“真正读进缓冲区”的条数增长 | 见 §3 | 高 |

**没有 OOB 写；没有可回显的 OOB 读。** F1 的真实后果只是：`sample_size==0` 且 `payload==0` 的 stsz
在 **box 层**记录了 `count=任意u32`，而该字段在整镜像里**没有任何立即数偏移的读者**（§2.4），
且 record-info 层对同一盒算出的 `total` 为 `min(0/4, count) = 0`，服务函数直接返回 `0x200`。

### 对上游结论的修正

上游把 `0x297468` 的 `[a2+0x118]` 当作“F1 那个 `sample_count`”。**不成立**：两者来自不同解析器、不同对象。

| 层 | stsz 解析器 | 结果字段 | 消费者 |
|---|---|---|---|
| box 层（`sub_2c820c` 家族） | `sub_2c66f4`（**含 F1**） | `boxobj+0xb0`(sample_size) / `+0xb4`(count) | 无（§2.4） |
| record-info 层（track node） | `sub_2a2970` | `tn+0x110`(sample_size) / `+0x114`(count/field_size) / `+0x118`(**夹紧后的total**) | `sub_2828e8`→`sub_297468` |

---

## 1. record-info 层 stsz 解析器 `sub_2a2970`（真正喂 `0x297468` 的那个）

```asm
; sub_2a2970(ctx=x0, file=x1, box_payload_off=x2, box_payload_len=x3, out=x4)
2a29b8: f1002edf   cmp  x22, #0xb            ; 盒 payload 至少 12 字节
2a29c0: 52820013   mov  w19, #0x1000         ; 不足 -> 0x1000
2a29f0: 97ffc467   bl   293b8c              ; seek(payload_off)
2a2a10: 97ffc3d1   bl   293954              ; read 12 字节头 -> sp+0x78
2a2a1c: f9402be0   ldr  x0, [sp,#80]
2a2a20: f100301f   cmp  x0, #0xc
2a2a24: 540003a1   b.ne 2a2a98               ; 短读 -> 0x101
2a2a3c: 97ffc4a4   bl   293ccc              ; memset(out, 0, 0x20)
2a2a40: 294f0be0   ldp  w0, w2, [sp,#120]    ; sp+0x78 version/flags, sp+0x7c sample_size
2a2a44: 5ac00842   rev  w2, w2
2a2a48: 5ac00800   rev  w0, w0
2a2a4c: 290b0be0   stp  w0, w2, [sp,#88]     ; out+0x00=ver, out+0x04=sample_size
2a2a50: b94083e2   ldr  w2, [sp,#128]        ; sp+0x80 sample_count
2a2a54: 53187c13   lsr  w19, w0, #24
2a2a58: 6b4063ff   cmp  wzr, w0, lsr #24
2a2a5c: 5ac00842   rev  w2, w2
2a2a60: b90067e2   str  w2, [sp,#100]        ; out+0x0c = sample_count
2a2a64: 54fffae1   b.ne 2a29c0               ; version!=0 -> 0x1000
2a2a68: 91003318   add  x24, x24, #0xc       ; 表文件偏移 = payload_off+12
2a2a6c: d10032d6   sub  x22, x22, #0xc       ; 表剩余字节 = payload_len-12
2a2a84: a906dbf8   stp  x24, x22, [sp,#104]  ; out+0x18 = 表偏移, out+0x20 = 表字节数
2a2a88: 97ffc489   bl   293cac              ; 拷 0x20 字节到调用者
```

⇒ `out` = `{ver, sample_size, 0, sample_count, …, table_off@+0x18, table_bytes@+0x20}`。
**注意：本解析器对 `sample_count` 不做任何 payload 交叉校验**（F1 同一类缺口在这里也存在）——
但缺口在下一层被兜住（§2）。

## 2. track node 构建器 `sub_2aabc4`：`tn+0x118` 的夹紧（决定性证据）

`sub_2aabc4(ctx, file, off, len, trackid, tn)` 遍历子盒，stsz 分支：

```asm
; --- 固定尺寸分支：sample_size != 0 ---
2ab060: 910803e1   add  x1, sp, #0x200
2ab064: b9411fe0   ldr  w0, [sp,#284]        ; w0 = out+0x04 = sample_size
2ab06c: f851c021   ldur x1, [x1, #-228]      ; 8 字节 = {sample_size, 0}
2ab070: f9008a61   str  x1, [x19,#272]       ; tn+0x110=sample_size, tn+0x114=0
2ab074: 35000140   cbnz w0, 0x2ab09c         ; sample_size != 0 -> 固定尺寸
2ab078: f9409be0   ldr  x0, [sp,#304]        ; ★ x0 = out+0x20 = 表剩余字节
2ab07c: 91046263   add  x3, x19, #0x118      ; ★ 输出到 tn+0x118
2ab080: 52800081   mov  w1, #4               ; ★ stsz 每项 4 字节
2ab084: 97ffd178   bl   0x29f664
2ab09c: b9011a62   str  w2, [x19,#280]       ; 固定尺寸：count 直取（无表，无需校验）
```

`sub_29f664`（唯一实现，`sd` 为 `min`）：

```asm
29f674: 9ac10800   udiv  x0, x0, x1          ; 表剩余字节 / esize
29f67c: eb22401f   cmp   x0, w2, uxtw        ; 与文件声明 count 比
29f680: 9a802020   csel  x0, x1, x0, cs      ; min(...)
29f684: b9000060   str   w0, [x3]            ; tn+0x118 = min(payload剩余/esize, 声明count)
```

**这就是闭合 F1 的指令。** `payload 剩余 == 0` ⇒ `0/4 = 0` ⇒ `tn+0x118 = 0`。

对照 F1 的构造样本（`size=20, 'stsz', ver=0, flags=0, sample_size=0, sample_count=0xffffffff`）：

| 层 | 结果 |
|---|---|
| box 层 `sub_2c66f4` | 接受，`boxobj+0xb0=0`、`+0xb4=0xffffffff`（F1 成立，但见 §2.4） |
| record-info 层 `sub_2a2970` + `0x29f664` | `tn+0x110=0`、`tn+0x114=0`、**`tn+0x118=0`** |
| 服务 `sub_297468` | `0x2974e4 cbz w5,0x2975f4` ⇒ 返回 **`0x200`**，无任何表访问 |

同一逻辑对 `sample_size==0 但 payload>0` 也成立：`total = min(payload/4, count)`，
**永远 ≤ 真实表项数**，因此 `[0x118]` 不可能“大于表”。上游担心的“count 大而表小”在 record-info 层不可构造。

### 2.4 box 层 `boxobj+0xb0/+0xb4` 有没有读者？

对整 `.text` 全量扫描 `#176/#180`（0xb0/0xb4）所有访存指令：

- 立即数偏移读者 `ldr w?, [x?, #176]` / `#180` 全部落在 `0xb????` 与 `0x1?????` 区段（编解码/静图，非 MP4）；
- `0x2a????-0x2e????`（MP4 代码全部区间）内只有 `[sp,#176/#180]` 栈访问和 `ldr x?,[x?,#176]`（链表 next 指针，8 字节）。

⇒ F1 写入的 `sample_count` 在该镜像里**没有直接消费者**；它是 box 层解析的中间产物（供 muxer/编辑路径复用），
不是采样大小服务的输入。`F1` 因此既非 OOB 读也非 OOB 写，最多是一条**死存储的校验缺口**。

---

## 3. 服务函数 `sub_297468` 的完整边界链（即使 A 不成立也安全）

签名：`sub_297468(ctx, file, tn, start_index, count, readers, u64 *out)`。

```asm
; ① 指针/参数非空
297468/2974b0-2974d4
; ② 表必须存在
2974d8: f9408044   ldr  x4, [x2,#256]        ; tn+0x100
2974dc: b4000904   cbz  x4, 2975fc           ; -> 0x1000
; ③ 总条数必须非 0
2974e0: b9411845   ldr  w5, [x2,#280]        ; tn+0x118 (已夹紧)
2974e4: 34000885   cbz  w5, 2975f4           ; -> 0x200
; ④ (count-1)+start 不得越过总条数（32 位）
2974e8: 510006c4   sub  w4, w22, #1
2974ec: 0b030084   add  w4, w4, w3
2974f0: 6b0400bf   cmp  w5, w4
2974f4: 54000843   b.cc 2975fc               ; -> 0x1000
; ⑤ 固定尺寸：64 位乘积，无回绕
2974f8: b9411053   ldr  w19, [x2,#272]       ; sample_size
2974fc: 340000b3   cbz  w19, 297510           ; ==0 -> 走表
297500: 9bb67e7a   umull x26, w19, w22        ; ★ 64 位
297508: f900033a   str  x26, [x25]            ; *out
; ⑥ 走表：每取一块都重新定位，逐条前再查一次块 end
297544-297550  bl 2950e8                      ; idx -> 块内指针
297558: f9403be0   ldr  x0, [sp,#112]
29755c: b5000100   cbnz x0, 29757c
297560: 52a20000   mov  w0, #0x10000000        ; 块空 -> 错误
29757c: 6b16027f   cmp  w19, w22
297580: 54fffc22   b.cs 297504                ; 到 count 结束
297584: b9402e81   ldr  w1, [x20,#44]         ; ★ 缓存块 end(=reader+0x2c)
297588: 0b150263   add  w3, w19, w21           ; idx = i + start
29758c: 6b03003f   cmp  w1, w3
297590: 54ffff08   b.hi 297570                ; ★ idx < end 才 ldr
297570: b8404401   ldr  w1, [x0], #4           ; 读一项（后索引自增）
297574: 11000673   add  w19, w19, #1
297578: 8b01035a   add  x26, x26, x1           ; 累加
```

### 3.1 `[obj+0x118]` 的来源（任务 1）

不是“缓存块剩余条数”，而是**track node 的总条数**，由 record-info 层从 stsz 盒算出并被夹紧（§2）。
缓存块的“剩余”是另一个字段：`reader+0x2c`（缓冲区内绝对末索引），在 `0x297584-0x297590` 逐条复查。

### 3.2 缓冲容量与“装块”上界（排除 OOB 写）

```asm
; 容量 = min(cap, 1000, total-idx+1)                       sub_29505c
29506c: b9401403   ldr  w3, [x0,#20]        ; reader+0x14 = cap
295078: 710fa07f   cmp  w3, #0x3e8
29507c: 1a843063   csel w3, w3, w4, cc      ; min(cap,1000)
295088: 6b04001f   cmp  w0, w4              ; total vs idx-1+count
295090: 4b010001   sub  w1, w0, w1
295094: 11000423   add  w3, w1, #1           ; count = total-idx+1
；装块前硬拒绝：count > cap -> 错误                          sub_294d38
294d74: b9401477   ldr  w23, [x3,#20]        ; cap
294d78: 6b0202ff   cmp  w23, w2              ; w2 = count
294d7c: 54000943   b.cc 294ea4              ; ★ count>cap 直接返回
；缓冲区大小（唯一分配点）
299ba4: 9ba27c02   umull x2, w0, w2          ; ★ cap * stride（64 位，不回绕）
299bac: 97ffe64a   bl   2934d4
299c18: f9001320   str  x0, [x25,#32]        ; reader+0x20 = 缓冲
```

`cap` 本身不是文件里的条数，而是内存预算：`sub_299434` 取“文件剩余/(轨道数+1)”作 `a3`，
`sub_299058` 用 `cap = min(count, 预算/Σstride)`（`0x299258-0x299288`），
模板表见 `evidence/reader_template.txt`（7 张表：`stts/ctts/stsz/stsc/stco/stss/sdtp`，
stsz 项 = `esize=4, stride=4, cb=0x297420`）。

### 3.3 取指针的边界（`sub_2950e8`）

```asm
2950f8: b9402803   ldr  w3, [x0,#40]   ; start
2950fc: 6b01007f   cmp  w3, w1
295100: 54000208   b.hi 295140         ; start > idx -> 0x200
295104: b9402c04   ldr  w4, [x0,#44]   ; end
295108: 6b01009f   cmp  w4, w1
29510c: 540001a9   b.ls 295140         ; end <= idx -> 0x200
295110: b9403404   ldr  w4, [x0,#52]   ; off
295124: 1b037c21   mul  w1, w1, w3      ; (idx+off-start)*stride
295128: 8b010001   add  x1, x0, x1      ; buf + 上式
```

配合 `end - start + off <= cap`（由 `sub_294d38`/`sub_294eac` 在每次装块/压缩后重设），
指针恒落在 `[buf, buf+cap*stride)` 内。展开回调 `0x297420` 只把 **恰好 count 项** 从
`buf+cap*stride-count*4` 就地大端转换（`0x297440 b.hi` 为循环上界），写到 `buf+cap*stride` 为止。

### 3.4 累加值的流向（任务 1 末问）

`0x297508` 的 `*out` 回到 `sub_2828e8`：

```asm
282b00: bl 297468
282b08: f94063e0   ldr  x0, [sp,#192]        ; *out
282b0c: 8b00039c   add  x28, x28, x0         ; 累加进样本字节总量
282c38: f900069c   str  x28, [x20,#8]        ; 写进 record-info 结果结构 (0x78 字节)
```

⇒ 累加值只是 **record-info 结构里的一个字节计数字段**，**没有** `alloc(累加)` 再 `memcpy` 的消费模式
（该函数后续只有 `sub_299f28/sub_299f40` 填充和定长 0x38/0x78 `memset`）。
固定尺寸分支用 `umull`（64 位），表分支的累加 `add x26,x26,x1`（`x1` 为 `ldr w` 零扩展）也不会回绕到可控值。

---

## 4. `stz2`（compact 表）边界（任务 2）

- 类型/位宽校验在 record-info 解析器 `sub_2a2abc`：
  `field_size <= 0x10` 且 `(0x10110 >> field_size) & 1` ⇒ 只允许 **4 / 8 / 16**。
- `sub_299058` 用 `tn+0x114`（= stz2 `field_size`）算 `esize = field_size>>3` ∈ {0,1,2}
  （`0x2991a8 ldr w0,[x19,#276]` → `0x2991b0` 存进模板 entry2 的 esize 字段）；
  同时 `sample_size!=0` 时把 entry2 的 count 清 0（`0x299118 str wzr,[sp,#468]`），
  `co64` 时把 entry4 的 esize 改 8 并换回调（`0x299130-0x299140`）。
- 表项读取（`sub_2988b8`）：源字节数 = `count*esize`，`esize==0`（4bit）时 = `ceil(count/2)`；
  暂存区 = `buf + cap*stride - 源字节数`，展开目标 = `buf + off*stride`，写 `count*stride`；
  两者都在 `cap*stride` 内 ⇒ **无 OOB**。
- `payload` 与条数的关系同样经 `0x29f664`：4bit 时 `payload<<1`、`esize=1`（`0x2aae6c-0x2aae7c`），
  故 `total <= 2*payload`，仍不越表。

---

## 5. 谁按 sample index 查 size（任务 3）

`0x297468` 只有两个调用点，都在 `sub_2828e8`（“按 sample 区间统计字节数”）：
`0x282b00`（从 `stsc` 映射后的起始 sample 起算）与 `0x282b40`（`stts` 段内剩余部分）。

```asm
282a94: b940f3f7   ldr  w23, [sp,#240]   ; 由 sub_29606c(≈stts/样本计数) 给出的段长
282ae0: b94093e3   ldr  w3,  [sp,#144]   ; 当前已覆盖的 sample 数
282ae8: 6b15007f   cmp  w3, w21
282aec: 54000122   b.cs 282b10          ; 已够
282afc: 4b0302a4   sub  w4, w21, w3      ; count = 目标 - 已覆盖
282b00: 9400525a   bl   297468
```

即 index 由 `stsc`（chunk→sample 映射）+ `stts` 段长推出，**可以**超过真实表项数
（例如 `stsc`/`stts` 声明了很多 sample）；但 `0x2974f0` 用同一个（已夹紧的）`total` 做上界，
超界一律 `0x1000`。`sub_2828e8` 入口在 `0x2829a8-0x2829b0` 还预先要求 `total >= 请求条数`。
⇒ **查询 index 无法把读指针推到表外。**

---

## 6. 结论

**F1 = 有防护（且非可达消费路径）。** 缺口被以下层级兜住，逐层可核：

1. record-info 层重新解析 stsz（`sub_2a2970`），不复用 box 层结果；
2. `tn+0x118 = min(表剩余字节/esize, 声明count)`（`0x29f674` `udiv` + `0x29f680` `csel`）；
3. 服务入口 `total!=0`（`0x2974e4`）、区间上界（`0x2974f0`）、逐条 `idx<块end`（`0x297590`）；
4. 装块条数 `min(cap,1000,total-idx+1)`（`0x29505c`）+ `count<=cap` 硬拒绝（`0x294d7c`）；
5. 缓冲区 = `cap*stride`（64 位 `umull`，`0x299ba4`），表元素按需从**文件**重读，短读即 `0x101`；
6. 累加值只写进 record-info 结构的计数字段（`0x282c38`），不进分配/拷贝。

**未证**：`boxobj+0xb0/+0xb4` 在 muxer/编辑路径（本库之外，写文件侧）是否有二次消费 —— 见 §7.1。

---

## 7. 未决项（明确未验证）

1. **box 层 F1 结果的最终去向**：本库内无立即数偏移读者（§2.4）；但结构体整体拷贝（memcpy 到 muxer 的
   素材结构）未逐条排除。这条路径只在“读文件→写文件”的编辑/旋转/封装流程上，不影响 record-info 服务。
2. **`sub_299058` 预算公式的完整性**：`cap` 依赖“文件剩余/(轨道数+1)”与 `Σstride`，未实测极端文件的
   `cap` 取值；`sub_295124 mul w1,w1,w3` 是 32 位乘法，理论上 >4 GiB 表会截断，但受文件大小上限约束。
3. 未动态验证（无构造样本、未运行 VM）；未审计 `sub_2a2abc`（stz2 header 字段到 out 的精确映射）。
4. `0x2a2970` 同样**不校验** `sample_count` 与 payload 的关系（只是被下一层 `min` 兜住）；
   若将来有人把 `tn+0x118` 从别处赋值而绕开 `0x29f664`，缺口会复现。

---

## 8. 证据清单

`evidence/`（全部可由 `.so` + `objdump` 重建）：

| 文件 | 内容 |
|---|---|
| `verify_sites.py` | **一键复核**：重读本文引用的 **67** 条指令原始编码（`67/67 match`） |
| `stsz_boxlayer_2c66f4.dis` | F1 所在 box 层解析器（`0x2c67f8`） |
| `stsz_service_297250_297468.dis` | 服务函数 + `sub_297250`/`sub_2970f4`（含 §3 全部指令） |
| `cache_294b58_295164.dis` | `sub_29505c`/`sub_2950e8`/`sub_294d38`/`sub_294eac`/`sub_294c8c`（缓存层） |
| `reader_cfg_299058.dis` / `reader_cfg_caller_299434.dis` | 7 个 reader 的配置、`cap*stride` 分配、预算 |
| `stsz_reader_2a2970.dis` / `stz2_reader_2a2abc.dis` | record-info 层 stsz / stz2 解析器 |
| `countclamp_29f664.dis` | **`min(payload/esize, count)` 夹紧（闭合 F1 的核心）** |
| `tracknode_builder_2aabc4.dis` | track node 构建 + `tn+0x118` 赋值 |
| `recordinfo_2828e8.dis` | `0x297468` 的调用者、累加值去向 |
| `reader_template.txt` | `.data` 0x496fc8 的 7 张表模板（esize/stride/callback） |

复核命令：

```bash
cd final/a7m5-re/report/2026-11-10-root-vuln/mp4-stsz/evidence
python3 verify_sites.py ../../../../../a7m5-qemu/runtime/original-usr/lib/libmpr.so
```

---

## 9. 空间与保留

- 目录实占 ≈ 0.2 MB（见末次 `du -sb`），远低于 200 MB；过程中生成的 42 MB `full.dis`（整 `.text` 反汇编）
  已删除，可按需用 `aarch64-linux-gnu-objdump -d` 重建。
- 未在 `/tmp` 落材料；未复制固件/镜像；原件全程只读；无进程/租约/socket 残留。
- 文件系统可用 ≈ 246 GiB，未达 1 GiB 账本触发条件，故未建 `storage.json`。
