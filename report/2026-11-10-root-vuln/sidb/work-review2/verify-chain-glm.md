# SIDB 触发链指令级复核（verify-chain-glm）

- 复核对象：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`，SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` ✅（与声明一致）
- 工具：capstone 5.0.7（PYTHONPATH=test-deps），PLT 公式 `0x8c840+32+i*16` 实测成立（strnlen@0x951c0、system@0x92f30、strnlen@got=0x42d4b0 均与公式吻合）
- 脚本与逐函数反汇编存档：本目录 `tmp/chain-glm/`（lib.py + dis-*.txt）
- 判定基准：只信反汇编，不信声明。所有"→"均有指令地址。

## 总判定：全链通过（8/8 跳确认），含 3 处记账修正 + 1 项新风险（v5 探针特有的 Load 期 OOB 读）

---

## H1. sidb::Load @0x20e65c — 载入成功条件 ✅ 确认

符号：`_ZN4sidb4LoadEjc...bb`（w4、w5 为 bool）。两处真实调用点 `mpr::_Load→0xdfc48`、`0xe154c` 均 `mov w4,#0`（0xdfc40/0xe1544）→ **w24=0 路径**。

**[pool+0x2c] 长度检查的确切语义（两条互斥路径）：**

1. **全新加载（state[slot]==0，真机插卡路径）**：
   - 0x20ea90-0x20ea9c：`csel x26, x1, x26, ne` → w24=0 ⇒ 读入上限 **0xa00000（10MiB）**；w24≠0 ⇒ 0x10000。
   - 0x20eb38-0x20eb64：分块 `Fsys_Read(fd, pool, 0xa00000)` 循环累计 x3，直到 EOF（ret≤0）或满 10MiB。
   - 0x20ebc0-0x20ebc8：EOF 时若 x3 ≤ 0xFFFF → 错 0x57/0x406（文件须 >64KiB）。
   - **0x20ec00-0x20ec08：`ldrsw x0,[x19,#0x2c]; cmp x0,x3; b.eq 过` ⇒ (i32)[pool+0x2c] 必须等于实际读入总字节数（≤10MiB 文件 = 文件精确大小），有符号比较，失配→0x59/0x406 加载失败**。
2. **增量路径（state==2，头部已载）**：
   - 0x20e8cc：`ldr w25,[x19,#0x2c]`；0x20e914-0x20e918：`sub w25,w25,#0x10000`（32 位回绕）
   - 0x20e91c-0x20e930：`Fsys_Seek(fd,0x10000,0)` 须返回 0；`Fsys_Read(fd,pool+0x10000,(u32)(len-0x10000))` **返回值 sxtw 后与 (len-0x10000) uxtw 严格相等**，短读即 0x404。文件比声明长不报错，短即失败。

**其余载入门（全部在 0x20ec34-0x20ed74）：** 头 16B magic memcmp vs [0x428d68]（0x20ec58-6c）；[pool+0x28]==1（0x20ec40-54，失配 0x405）；块校验 [pool+0x3ffc]/[pool+0xbffc]/[pool+0xfffc] 对 CalcChecksum(pool/​+0x8000/+0xc000, 0x3ffc)（0x20ec70-0x20ed28，`udiv x,-5` 对小值为恒等，即精确相等）；位图 15 块校验 [pool+0x7c00+i*4]（0x20ed2c-74）。**R[+0x30]、count[+0x44]、hint[+0x7c44]、位图本身零校验直接使用**（0x20ea3c/0x20ea5c 无界检查）——与 v23 审查结论一致。头部统计字 [0x7c80..0x7c8c] 失配不报错，内存自愈重写（0x20ee3c-0x20eea4）。

## H2. ProvisionalRepairM4 @0xded48 — THM 失配门 ✅ 确认

- 五槽循环：0xdf0d4 `mov w0,#5`，0xdf25c-0xdf268 递减循环；卡侧标志 = FindM4Object map 条目 `ExistedFileInfo+0x60/0x70/0x80/0x90/0xa0`，DB 侧 = `ri[0xd0]/[0x1d7]/[0x2de]/[0x3e5]/[0x4ec]`（MAIN/NRT/THM/SUB/WAV，槽块 0xdf0f0/0xdf3b8/0xdf3f0/0xdf428/0xdf460）。
- **rec[0x54]=2 ⇒ ri[0x2de]=1**（DB 声称有 THM）：Select→ConvRecordStructure2RecordInfo @0x1ee6b4，`0x1ee93c ldrh w1,[x20,#0x54]; 0x1ee950 orr w25,w1,w25,lsl#16; 0x1ee958 cmp w25,#0; cset w0,ne; 0x1ee968 strb w0,[x19,#0x2de]`——rec[0x54]≠0 即置位。
- 失配处理：0xdf124-0xdf138 读卡侧/DB 侧标志；**卡=0 且 DB≠0 → 0xdf4a8→0xdf4ac：清 ri 标志/名字并 `mov w28,w4`（w28≠0）**。
- 0xdf2d8 `cbz w28,0xdf4dc`（无失配→跳过）→ 0xdf2dc 起 Update 准备：0xdf324 `GetRemain` 须返回 0 且 0xdf334 `cbnz w1→0xdf4c4`（余量≠0）→ **0xdf4d4 `bl sidb::Update(0xffffffff, ri, 0, 0)`** ✅。
- **不走 Delete**：Delete 仅在记录 clip# 与 map 键失配（0xdf0c4-0xdf0d0 `b.ne 0xdf550`→0xdf570）或 map 之外的残留记录（0xdf590-0xdf5bc）时调用——本方案记录 clip=62 在 map 内，只可能 Update。
- ⚠️ 隐性门（记账）：GetRemain @0x1eca48 实算 `min(60000−used, count−used−20)`（ContentType 0x80000000 分支 0x1ecc48-0x1ecc18，w1=0xea80）；**used=g_usedRecordNum（Load 位图置位数，0x20edc0-0x20ede8 全范围统计）必须 < 0xea80**，否则余量=0 → 不调 Update（走 0xdf338 错误路径）。v5 used≈5498+4 ✓，v6/v14 更小 ✓。

## H3. Update @0x210f00 → ConvW @0x20f900 调用序 ✅ 确认（含路径澄清）

Update 全函数 [0x210f00,0x2114a8)（声明中 0x2110b4 是其内部检查点）。0x2111b8 `bl ConvRecordInfo2RecordStructure`（前置：state==3 @0x211118、onmem==0 @0x21112c、位图位在 @0x211130-40——注意 Update 用 `(idx>>6)&0x7ff` 的 11 位掩码读位图字，与 FindNextIndex 的 mod 不同，对 v5 idx 均落在可见区 ✓）。

ConvW 按 `ri[0]` 分派（0x20fa78-0x20fa90）：**武器记录走 type-4 路径（0x21017c）**（40B 电影参数 ⇒ type 4；type-1 的 array 创建是 16B/type3，type-8 用 sub_1f2878，均非本链）。type-4 实际调用序：

1. ①0x2102a0 `SearchBinaryRecord(40B key)` 未命中 → **0x2103d8 `CreateBinaryRecord(mediaId, buf, 0x28=40, &idx)`** ← 二进制槽（`FindNextIndex(hint)`→`SetBitmap`，0x1f2bf8-0x1f2c24）
2. ②0x210304（MAIN 门 ri[0xd0]）→ **sub_1f3094**：0x1f3164 `SearchArrayBinaryRecord(type=2, 32B key)` 未命中 → **0x1f318c `CreateArrayBinaryRecord(mediaId, 2, pool+0x7c4c, &ri[0x618], 0x20=32, …)`** ← **漏洞写在此发生**（32B 数据 = DB 数组记录内容，Select 已回填 ri[0x618..0x638]）
3. ③0x210414 `ri[0x71c]==1`（命名模式门）→ 五槽字符串循环，门序 **0x210434 SUB → 0x21046c THM → 0x2104a4 NRT → 0x2104dc MAIN → 0x210514 WAV**，NRT（0x2104a4）先于 MAIN（0x2104dc）✅。v5/v14 形状下 SUB=THM=0（THM 已被 PRM4 清除），**首个启用的槽 = NRT → 首个 sub_1f25f0 实参 = ri[0x1d8] = NRT 触发串**。
- 关键中间无 strnlen（见 H6）。system() 返回值作 strnlen 长度：0x1f2654-0x1f2660 `cmp w0,#1; b.ls` → 返回 0x407 → ConvW 0x2104d0 中止——无害（载荷已执行）。
- ⚠️ 记账修正①：声明"CreateBinaryRecord@hint ②CreateArrayBinaryRecord@next"成立的前提是 **hint 不被分配推进**——全库唯一写 [pool+0x7c44] 处是 `sidb::IssueUniqueId`（0x1f15c4）；Create* 只读不写。两次 FindNextIndex 都从同一 hint 出发，第二次因 binary 位已被 SetBitmap 置位而落到 next ✓ 机制成立，但语义是"从同一 hint 重扫"而非"hint 前进"。
- ⚠️ 记账修正②：类型归属——m5card README 的"ConvW 内 CreateArrayBinaryRecord(0x210010 直调)"是 type-1 路径（16B/type3）；本武器链走 type-4 的 sub_1f3094 内创建（32B/type2）。两处都存在，勿混用。

## H4. CreateArrayBinaryRecord @0x1f2dcc — 写地址公式 ✅ 确认

```
0x1f2e30  adrp x0,#0x427000 ; 0x1f2e40 ldr x0,[x0,#0x5e0]        ; x0 = gp_db（GOT 0x4275e0 → 符号 sidb::gp_db，定义于 libmpr+0x506040，5 槽）
0x1f2e48  ldr x19,[x0,x27,lsl#3]                                 ; x19 = gp_db[mediaId] = pool
0x1f2e4c  add x22,x19,#0x10,lsl#12                               ; x22 = pool+0x10000
0x1f2e58  ldr w3,[x19,#0x44] ; 0x1f2e5c cmp w1,w3 ; b.hi 0x403    ; 输入 idx ≤ count
…新槽路径 0x1f2f80: FindNextIndex([pool+0x4000+0x3c44]) → SetBitmap → …
0x1f3060  mul w0,w0,w1                                            ; ★ 32 位乘 idx×R，W 写零扩展上 32 位 ⇒ mod 2^32 回绕
0x1f3064  add x1,x0,x22                                           ; ★ 64 位加零扩展积 + pool+0x10000
0x1f2f00/0x1f2f0c 同式重算 x23；0x1f2f10 add x3,x23,#0xc          ; ★ +0xc
0x1f2f28  mul w0,w21,w0 ; 0x1f2f2c add x0,x3,x0                   ; 元素偏移 recsize×offset（v5 offset=0）
0x1f2f30  bl memcpy(dst, data, recsize)                           ; 32B 数据写入
```
完整落写足迹（探针评估用）：rec+0（类型 nibble，bfxil RMW）、rec+4（类型）、rec+5（recsize）、rec+6..7（标志半字）、**rec+0xc..+0x2b（32B memcpy）**、rec+0x20..0x21（记录校验 strh @0x1f2f64——**覆写载荷字节 [20:22]**，PROBE05!/system 指针区不受影响）。**公式 `gp_db[mediaId]+0x10000+(u32)(idx×R)+0xc` 逐指令成立** ✅。

## H5. FindNextIndex @0x1e9cd0 — hint 扫描与位图跳位 ✅ 确认（附几何前提）

```
0x1e9cd0 ldr w4,[x0,#0x44]        ; w4 = count
0x1e9cd4 lsr w9,w1,#6             ; 起始字 = hint>>6
0x1e9cd8 and w1,w1,#0x3f          ; 起始位 = hint&63
0x1e9cec add w6,w6,w4,lsr#6       ; 迭代上限 = ceil(count/64)
0x1e9cfc/0x1e9d00 udiv+msub       ; 读字 = pool+0x4000 + (((hint>>6)+w3) mod (count>>6))*8   ← 0x1e9d04-08
0x1e9d18  csel w5,w1,wzr,eq       ; 仅第一迭代从 hint&63 起扫
0x1e9d3c/40 udiv+msub             ; 返回 = pos % count
```
- hint 来源：0x1f2f88 `ldr w1,[x23,#0x3c44]`，x23=pool+0x4000 ⇒ **[pool+0x7c44]** ✅。
- v5 实几何（probe2_build.py）：**COUNT=((10230924+64)>>6)<<6 = 10230976**（64 的整倍数）。验证：binary=hint=10225426（字 159772 位 18，文件中保持空闲）→ 首扫即中；SetBitmap 置位后 array 扫描：字 159772 位 19..63 → 字 159773..159857 全 1 → **字 159858 位 0..11 置 1、位 12 空闲 → pos = 12+159858×64 = 10230924 = IDX_ARR** ✓（count>>6=159859 ≥ 159858，无需跨字回绕）。
- ⚠️ 记账修正③：跳位命题"bits[idx+1..arr_idx-1] 置位"为**线性位描述**，物理落点是别名地址（idx≥10230848 的位不在 [0x4000,0x7c40) 头部位图区，而是 `pool+0x4000+(i>>3)` 处即文件数据区 [0x13C062,0x13C931)——builder 的字节位图写法与 64 位小端字位图等价 ✓）。此等价性仅当 count 为 64 整倍数且 ≥ (arr_idx 所在字+1)×64 时无回绕歧义；v5 的 COUNT 取法恰好满足。若未来几何令 count 非 64 整倍数，靠近 count 的位需按 mod 字空间放置，builder 须重算。

## H6. sub_1f25f0 — 首个 PLT 调用 strnlen，实参=触发串 ✅ 确认

```
0x1f25f8 mov x7,x1            ; x7 = 槽路径串（NRT 调用点 0x2104ac: add x24,x20,#0x1d8 → &ri[0x1d8]）
0x1f2634 mov x0,x7 ; 0x1f2638 mov w1,#0x106
0x1f2650 bl 0x951c0 ; PLT:strnlen   ; ★ 函数内第一个 PLT 调用，x0 = ri[0x1d8]
```
GOT 已被 H4 写覆盖时此处即 `system(触发串)` ✅。**中间无干扰**：array 写返回后到 0x2104cc 之间逐一核过 PLT 集——CreateBinaryRecord{CalcChecksum,SetFlushArea,FindNextIndex,SetBitmap,SetFlushAreaHeader,binary_hash,regist,memcpy}、sub_1f3094{memcmp,0x368bc8(纯计算),SearchArrayBinaryRecord{binary_hash,memcmp}}、IncrementArrayBinaryRecordRefCount{CalcChecksum}、SetFlushArea/SetFlushAreaHeader/sub_1f013c{红黑树}——**均无 strnlen** ✅。（sub_1f25f0 后续 0x1f2784 CreateStringRecord 内还会再调 strnlen，但在首发之后。）

## H7. v5 几何复算 ✅ 确认（binary 记账差 2 字节，结论不变）

按 H4 公式（delta=0x61de8000，QEMU 主分布）逐字节重算：

| 槽 | idx | (u32)(idx×R) | rec=pool+0x10000+积 | 数据区 | libmpr 落点 | 判定 |
|---|---|---|---|---|---|---|
| binary(40B) | 10225426 | 0x62207252 | pool+0x62217252 | **rec+0xa**..+0x31（0x1f2cf0 `add x0,x25,#0xa`） | **数据起 0x42f25c**，足迹 [0x42f252,0x42f284) | ✅ ⊂ g_cmd_tab [0x42db58,0x42f358)，尾段全零、距表尾 0xd4 |
| array(32B) | 10230924 | 0x622df40c | pool+0x622ef40c | rec+0xc..+0x2b | **0x507418**，足迹 [0x50740c,0x50742c) | ✅ ⊂ history_buf [0x506150,0x507550)，距尾 0x124 |

- ⚠️ 记账修正④：历史声明（v3/v4/v5 及 DEVLOG）一律用 **rec+0xc** 记"写@"——array 恰好数据也在 +0xc 故精确；**binary 实际数据在 rec+0xa**，v5 binary 真实写点 = **0x42f25c（非 0x42f25e）**。差 2 字节不影响 g_cmd_tab 尾部落点判定（v4 的 0x42f217/0x42f2be、v3 的 0x42ac67/0x42d75f 同此 +0xc 记法，v4 binary 同样偏 2）。
- 目标缓冲实证：g_cmd_tab @0x42db58 实为 (name_ptr,handler_ptr) 表（entry[0]='ver'，165/384 非零条目），写点落在全零尾段 ✓；history_buf [0x506150,0x507550) ⊂ .bss（NOBITS）运行时零 ✓。

## H8. flush 16KiB 脏块 ✅ 确认

```
SetFlushArea @0x1f18c4:
0x1f18fc ldr w4,[x3,#0x30]        ; R
0x1f1900 mul w1,w4,w1             ; (u32)(R×idx)
0x1f1904 lsr w3,w1,#0xe           ; 起始块 = (R×idx)>>14
0x1f1908-14 (R×idx+R-1)>>14       ; 结束块（跨块时两段）
0x1f1910/18 add +4                ; ★ 脏块号 = (idx×R)>>14 + 4（+4 = 0x10000 头部块偏移）
Flush @0x2213e0: 0x221568 ldr w1,[x25,#0x20]; 0x221570 lsl w23,w1,#0xe → 块字节偏移；
  池>1MiB 走直读（0x221604，10MiB 池适用）；0x221798 Fsys_Seek(fd,块<<14); 0x2217d8 Fsys_Write(fd, pool+块<<14, 0x4000)
```
重算（delta 下）：
- **binary 块 100485 → libmpr[0x42c000,0x430000)**：含 .got.plt 尾 [0x42c000,0x42db30)=0x1b30≈6.9KB（lazy 桩+已解析 libc 指针）+ .data 头（含 g_cmd_tab 首）→ 双基址泄露 ✅
- **array 块 100539 → libmpr[0x504000,0x508000)**：含 **sidb::gp_db @0x506040**（.rela.dyn GLOB_DAT 实证，size 0x28=5 指针）→ gp_db[slot]=pool 基址泄露 ✅
- 两记录均未跨 16KiB 边界（span 终块=起始块），各仅标 1 块。

---

## 新发现风险（原清单未列）：v5 探针的 Load 期 OOB 读

Load 成功后的**记录扫描**（0x20ea3c-0x20ef34）对 [0,count) 内**每个置位 bit** 读记录头 `pool+0x10000+(u32)(idx×R)`（0x20ea64-0x20ea6c）。v5 为跳位置了 5497 个位（idx∈[10225427,10230923]）⇒ **Load 阶段就有 5497 次与武器写同公式的带外读**（≈pool+1.65GB ⇒ delta 命中时落在 libmpr 自身 RW 段 [0x42F2F3,0x507A6B+]，已映射、多为类型 nibble>3 跳过，风险低但非零；delta 未中时可能 Load 期即 SIGSEGV=卡死，早于任何 Update/写）。v6/v14 武器（count=108416、无跳位）的文件置位位 {0,1,2,4} 全在池内，**无此 Load 期 OOB 读**。v4（相邻槽无跳位）亦无。⇒ 该风险为 v5 位图跳位设计的固有代价，读回判读时应知：卡死≠delta 未中（也可能死在 Load 扫描）。

## 结论

- **H1-H8 全部指令级确认**；PLT 公式、地址公式、调用序、门条件、脏块公式与声明一致。
- 4 处记账修正：①hint 不随分配前进（重扫机制）；②ConvW 内有两处 CreateArrayBinaryRecord（本链是 type-4→sub_1f3094 的 32B/type2）；③binary 数据实为 rec+0xa（v5 实际 0x42f25c，非 0x42f25e；g_cmd_tab 判定不变）；④"bits[idx+1..arr_idx-1]"为线性位描述，v5 靠 COUNT 取 64 整倍数成立。
- 1 项新风险：v5 跳位位图带来 Load 期 5497 次带外读（delta 依赖）。
- 未复核项（超范围，沿用既有证据）：FindM4Object 内部枚举序、Select 的 rec→ri 全字段映射（unicorn flagdump 已实证 NRT=触发串）、真机 delta 本身。
