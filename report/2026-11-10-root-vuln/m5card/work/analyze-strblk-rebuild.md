# SIDB 武器化逆向：STRBLK 结构 / 相机重建触发条件 / root 记录可控性

库: `final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
样本: `DATABASE.DUMP28M.BIN`（卡B 插机后 41,680,896 B）、
`DATABASE.NATIVE2.BIN` / `DATABASE.REBUILT.BIN`（**相机自己生成的真 DB**，9,670,656 B，用来做"真值"对照）
工具: `work/adis.py`（capstone 反汇编 + PLT/symbol 自动命名）、`work/plt.py`（.plt → GOT → 符号表）、
`work/mpr_Load.txt`。全部为只读分析，未写卡、未执行回收。

**本次结论有一条对既有认知的修正，先写在最前面**（见 §0.2）：位图只有 **122,880 位**（不是 393,216 位），
且 Load 的扫描上界是 **count**，不是位图长度。

---

## 0. 真库头部（相机自己写的，权威样本）

`DATABASE.NATIVE2.BIN`（相机生成、卡上正常使用过的库）：

| 偏移 | 值 | 含义（已核对指令） |
|---|---|---|
| 0x00 | `9c0cdd8b900254017f91efcaebe3df05` | magic，`Load` 用 `memcmp(...,16)` 校验（0x20ec58） |
| 0x28 | u16 = 1 | version，`cmp w25,#1; b.ne` → 非 1 即 0x405 失败（0x20ec40） |
| 0x2a | u16 = 2 | 未校验（循环序号/生成计数） |
| 0x2c | u32 = 0x939000 | 文件长度。`ldrsw x0,[x19,#0x2c]; cmp x0,x3`（0x20ec00），必须等于实际读到的字节数 |
| **0x30** | u32 = **0xa0** | **rec size R**（真值 160） |
| 0x34 | u32 = 0x9e | payload size（记录体长度，校验和紧跟其后 2B） |
| 0x38 | u32 = 0x94 | **string block size（字符串块长度）** |
| 0x3c | u32 = 0x94 | binary block size |
| 0x40 | u32 = 0x92 | array block size |
| 0x44 | u32 = 0xea80 (60032) | count（记录数上限） |
| 0x4000..0x7bff | — | 位图 0x3c00 B = **122,880 位**，15 个 0x400 分块 |
| 0x7c00+4i | u32 ×15 | 位图分块校验和（`sum % 0xfffffffb`） |
| 0x7c40..0x7ffb | — | 头部分块 2（0x3bc 字节，校验和存 0x7ffc） |
| 0x7c80..0x7c8c | u32 ×4 | 分内容类型记录数（**Load 回填**），变化时重算 0x7ffc |
| 0x3ffc / 0x7ffc / 0xbffc / 0xfffc | u32 | 4 个头部校验和，各覆盖 0x3ffc 字节（0x0/0x4000/0x8000/0xc000 起） |

关键：**文件长度 = 0x10000 + count × R**（60032 × 0xa0 = 0x939000 − 0x10000，精确相等）。
记录区是一维定长数组，`record(idx) = db + 0x10000 + (u32)(idx × R)`。

### 0.1 Load 校验范围（0x20e65c，指令级核对）
- 读满 0x10000 头；`size@0x2c == 实际读长`；`ver@0x28 == 1`；16B magic。
- 4 个头部校验和 + 15 个位图分块校验和（0x4000..0x7c00，每 0x400）。
- **不校验任何记录体校验和**（Load 内无对 `record+payload` 的 u16 比较）。
- Load 末尾做一遍"登记扫描"：`for i in 0 .. count-1`（`cmp w3,w1 / b.eq` 0x20edc0），
  依次看位图 `[db+0x800+(i>>6)*8] >> (i&63) & 1`；置位的记录按 `[rec+7]&0xf` 分类计数（回填 0x7c80 四字），
  再依次 `RestorateFilePath` / `RestorateBinaryRecord` / `RestorateArrayBinaryRecordForLoad` → `sidbhash::regist(hash, idx)`
  （0x20ef38…0x20f038）。
- **推论（对卡片设计极重要）**：位图里 bit ≥ count 的位**根本不会被读**；
  bit < count 且置位的记录会被**真实读取并解引用**（越界即 SIGSEGV）。
  卡 I（count=2，bit 58368）因此"什么都不发生"——不是"相机不扫预置位"，而是 58368 ≥ count。

### 0.2 位图容量修正
只设置了 15 个分块校验和，覆盖 **0x4000..0x7c00 = 0x3c00 B = 122,880 位**。
`MACHINE-LOG` 里"位图 48KB×8=393216 位"的说法**没有指令依据**：0x7c00 之后的 0x400 字节属于头部块 2。
→ 合法的记录下标上限 **idx ≤ 122879**（卡A 的 57280 / 59344 恰好合法，PROBE5 的 10,225,426 必然非法）。

另：`MACHINE-LOG` 中"卡G/H 位图被相机置位 59/67 位（131202+ 区段）"在本轮**无法复现**：
保存的 `DATABASE.CARDG/H/I.BIN` 位图里只有构建时预置的位（G=[0] H=[0,2,3,4] I=[0,58368]），
且 131202 ≥ 122880 根本不可能被置位。判定为台账笔误/混淆，**不要再作为约束条件使用**。

---

## ① STRBLK 的真实结构：**没有独立的字符串区**

结论（指令级，`sidb::CreateStringRecord @0x1f2248`）：

```
x25 = g_dbHandle[slot]                      ; 每 slot 的 fileStructure
strblk = [x25 + 0x38]                       ; 0x1f22e8  ldr w0,[x25,#0x38]
chunk  = min(strblk-1, remaining)           ; 0x1f22f0  sub w20,w0,#1 / csel
idx    = FindNextIndex(...)                 ; 0x1f2300-0x1f2320 (bl PLT FindNextIndex)
rec    = x25 + 0x10000 + (u32)(idx*R)       ; 0x1f23d0  mul w0,w24,w0 ; add x27,x0,x1  ← 32 位回绕
rec[0]      = 1 (type string)               ; bfxil
rec[4..7]   = 0xFFFFFFFF (末块) / next idx  ; 0x1f243c / 0x1f239c
rec[8..9]   = (chunk<<1) | 1                ; 0x1f2410  (最低位 1 = 字符串内联)
rec[0xa..]  = 字符串字节                     ; 0x1f23f8 memcpy(rec+0xa, src, chunk)
rec[0xa+chunk] = 0                          ; 0x1f2408  strb wzr,[x26,#0xa]
rec[payload] = u16( sum(rec[0..payload]) % 0xfff1 )   ; 0x1f23a4-0x1f23bc / 0x1f2458-0x1f2474
bitmap[idx>>3] |= 1<<(idx&7)                ; FindNextIndex 内 0x1e9cb0-0x1e9cc8
chunk_ck[idx>>13] = sum(bitmap块 0x400B) % 0xfffffffb ; 0x1f2340-0x1f236c
SetFlushAreaHeader(slot)                    ; 0x1f2370
```

- 真库 `strblk=0x94`，`payload=0x9e`：`0xa + (0x94-1) + 1 = 0x9e`，再加 2 B 校验和 = `R=0xa0`。
  **三个 block 字段是"每记录内 payload 容量"，不是独立存储区**，文件里也不存在第二个区域。
- 字符串超长时按 `strblk-1` 切成多条记录，`rec[4]` 串成链，末条 `0xFFFFFFFF`。
- 长度上限：`len > 0xfff` 直接返回 0x403（0x1f228c）。

**对"用字符串块绕开位图"的想法：不成立。** 每条字符串记录都要占一个位图下标；
能省的只有"一条记录装多少字节"，不能省"记录数 ≥ 1"。
真正放宽约束的是 §0.2 的容量修正（122,880 而不是更小）和"扫描上界 = count"。

### 相机写字符串时会把片段号抹成 `****`（新发现，影响载荷可控性）
DUMP28M 里相机自建的字符串记录：

| idx | 内容 |
|---|---|
| 3 | `/PRIVATE/M4ROOT/CLIP/C****M01.XML` (33 B) |
| 4 | `/PRIVATE/M4ROOT/CLIP/C****.MP4` (30 B) |

卡上真名是 `C0062.MP4`。相机存的是**模板**：片段号位被 `****` 掩掉，实际名字在 `Select`
时由 `RestorateFilePath`（PLT 0x8dc00，Load 内 0x20ef38 调用）把片段号回填进去，
之后用回填后的完整路径算 `sidbhash::string_hash` 做去重登记。
→ 把命令放进"卡上文件名"来影响相机新建字符串记录**不能直接生效**（数字位会被掩），
命令必须放在模板的非数字段（如目录名/前缀）才有机会原样落到记录里。

### 利用面（可行/不可行）
- 不可行：靠字符串逃出位图 → 让 R 随便大而不建记录。记录一定被建、一定写 `0x10000 + (u32)(idx*R)`。
- 可行：**idx 保持很小（1..5），用 R 把落点搬走**。地址计算在三条 Create 路径里都是同一条
  `mul w0, w24, w0`（`CreateStringRecord` 0x1f23d0 / `CreateArrayBinaryRecord` 0x1f2dcc 同式），
  所以 idx=1 时落点 = `0x10000 + R (mod 2^32)`，R 是唯一旋钮，且不需要位图里有大下标。

---

## ② 相机重建（删根 + 建 4 条）的触发条件

### 2.1 已确证的事实（数据 + 指令）
卡B（`build_card_b.py` 布局：type0 root@idx0，ref 0x50=57280、0x52=59344，两条字符串记录
均合法且位图置位，count=59345，R=0x7effdb）插机后：

| 变化 | 证据 |
|---|---|
| 删根：**bit0 被清零，record0 被整体清零** | DUMP28M 位图 = [1,2,3,4,57280,59344]，0x10000 起 0xa0 字节全零 |
| 新建 idx1 type0 root（0xa0） | 0x07fffdb |
| 新建 idx2 type2 binary（payload len 0x28=40） | 0x0feffb6，`02 ... 51 00` + 40 B |
| 新建 idx3 / idx4 type1 string（模板见上） | 0x17dff91 / 0x1fcff6c |
| 地址 = `0x10000 + idx*R`（无回绕） | 0x7fffdb / 0xfeffb6 / 0x17dff91 / 0x1fcff6c |
| 文件增长到 0x27c0000 | = round_up(0x4000, 最大被触碰地址 0x27bff47 + 0xa0) → **flush 以 0x4000 块把 [0,maxaddr] 整段写回** |

→ 文件长度本身就是**分配下标观测器**：`file_len ≈ round_up_0x4000(0x10000 + (u32)(idx_max*R) + R)`。
下一张卡用它直接读出"相机到底建了哪几个 idx"，不需要再靠死机与否猜。

### 2.2 卡B / 卡G,H,I 的差异（判定条件）
| 项目 | 卡B（重建） | 卡G/H/I（无动作） |
|---|---|---|
| 头部合法性（magic/ver/size/4+15 校验和） | 通过 | 通过（否则会被整库格式化，见 PROBE5：R 0xa1→0xa0、文件→0x939000） |
| root 记录 ref（0x50/0x52） | 指向**真实存在的字符串记录**且内容能经 `RestorateFilePath` 还原 | **0**（自指/无效） |
| Load 登记扫描结果 | 字符串 hash 表里有合法路径（合并/比对有据可依） | 无有效路径 → 文件集合与记录集合都空 |
| count | 59345（余量大） | 2 / 5（`GetRemain`=0） |

因此触发"删+建"的必要条件（本轮能给出的最强结论，附证据强度）：

1. **[确证] Load 必须成功**（头部+位图校验和全对），否则走"整库格式化"而非"删除+重建"。
   PROBE5 即格式化路径的样本（R/count 被相机改回默认 0xa0/2）。
2. **[确证] 修复流程要真正写库，需要 `count − 已用 > 0`（GetRemain ≠ 0）。**
   count=2/5 时记录数已"满"，表现为"可拍 0 张"且**一个字节都不写**（卡G/H/I 文件字节未变）。
3. **[强证据/未单点验证] root 记录的媒体槽必须能解析出真实文件**：
   ref 指向存在的字符串记录 → Load 时 `RestorateFilePath`+`string_hash` 成功登记 →
   `FindM4Object` 的 map 与记录集能配对 → 出现"存在性/只读属性失配" → 才进 `sidb::Update`。
   ref=0 时记录集为空，失配判定不成立 → 无事发生（这就是卡G/H 的现象）。
4. **[旁证] 相机是先"删"后"建"**：删除 = 清位 + 记录清零；真库被删后的形态见 NATIVE2 idx0
   （type1 空字符串记录 + 位仍置位）——即"删"有两种收尾，卡B 上是彻底清零。

`ProvisionalRepairM4 @0xded48` 内部逐分支还没有落到具体比较指令（本次只到入口级与现象级），
这条判定链**标记为未完全验证**；但上面 4 条已足以设计下一张卡。

### 2.3 相机建的 4 条记录的建立代码位置
- root：`mpr::RegisterM4RecordInfoOnSidb @0xd8f88`（按卡上 CLIP/ 文件填 0xa0 结构 → `sidb::Create*`）
- binary：`sidb::CreateBinaryRecord @0x1f2b68`（40 B 电影参数）
- 两条 string：`sidb::CreateStringRecord @0x1f2248`（模板 `C****.MP4` / `C****M01.XML`）
- 下标来源：`sidb::headerStructure::FindNextIndex @0x1e9cd0`（PLT 0x8d240，`SetBitmap @0x1e9cb0` 负责置位）
  实测语义：扫描从 `hint` 起、**只扫 `< count` 的位**，返回首个空位；
  卡B 上依次得到 1,2,3,4（bit0 已占用 → 从 1 开始），与 `gen_db.find_next_index` 模型一致。
- binary/array 记录的 payload 长度字段：`rec[8..9] = (len<<1)|1`，idx2 的 `0x51>>1 = 0x28 = 40 B`（已核）。

---

## ③ 相机重建 root 记录（idx1）字段可控性

实拍对照（160 B，`cam` = DUMP28M idx1 @0x07fffdb，`real` = NATIVE2 idx1 @0x100a0）：

```
00 cam=00000000 00001802 00000000 0000f800  real=00000000 02009002 00000000 00000400
10 cam=00b07e00 0c0f8584 20b07e00 8a7af38c  real=20107b00 00b0a125 20107b00 5cc1a125
20 cam=00...00 (全零)                        real=00...00
30 cam=00...00 (全零)                        real=00...00
40 cam=00...00 (全零)                        real=00000040 00000269 00000000 00000000
50 cam=00...00 (全零)                        real=06000500 04000000 02000300 0000cf00
60..8f cam=全零                              real=60..8f 全零（0x78 起有 44350204 d46c = 时间/UMID 风格）
90 cam=00...00                              real=... 0xe983 (记录校验和)
```

非零偏移：cam = {6,7,14,17,18,20..26,28..31}；其余全 0。

| 偏移 | 字段（依据） | 卡上内容能否控制 | 说明 |
|---|---|---|---|
| 0 | type=0 | 否 | 记录类型 |
| 4..5 | u16 = 2（cam）/ 2（real） | 否 | 固定 |
| 6 | 0x18（cam）/ 0x90（real） | **疑似未初始化/内存残留** | 两库不同、与卡内容无关 |
| 7 | 0x02（两者相同） | 否 | `[7]&0xf` = 内部内容类型（Load 分类用它） |
| 8..0xd | 0 | — | 固定 0 |
| 0xe..0xf | u16 | 否 | 相机侧状态 |
| 0x10..0x1f | 20 B 混合值（0x7eb0/0x25a1 风格） | **疑似未初始化栈/堆残留** | 两库都非零但形态不同 → 垃圾；**不可控，但可能泄露指针** |
| 0x20..0x3f | 0 | — | — |
| 0x40..0x43 | real = `00 00 00 40`（标志位域） | 间接（取决于卡上是否有 MAIN/NRT/THM/SUB/WAV） | 相机建 root 时 cam 侧为 0（卡上无对应文件） |
| 0x44..0x4f | real 有值（`0x269` = 617，像片段号/文件号） | **间接可控**：来自卡上文件名里的片段号 | cam 全零（本次卡上 CLIP 未参与配对） |
| 0x50..0x5b | real `06 00 05 00 04 00 00 00 02 00 03 00` = 五槽 ref（MAIN/NRT/THM/SUB/WAV） | **半可控**：相机按卡上实际存在的文件种类填 | **cam 全零** → 重建出的 root 不带任何 ref |
| 0x5c | u8（ref 高位/标志） | 半可控 | — |
| 0x5e..0x8f | cam 全 0；real 0x78 起有 8 B 时间/UMID | 否 | — |
| 0x90..0x91 | cam 未写（0）；real `e983` | 否 | 记录校验和（Load 不校验，`Update/Flush` 才写） |

**能否让某个 8 字节字段 = 任意值（如 `system@plt`）？不能。**
- 相机自建的 root 记录里，能由卡上内容影响的只有"片段号/文件号"和"哪五个槽有文件"这两类小范围数值，
  且片段号最多 4 位十进制（`C****`），文件号类似；都无法拼出 `0x…98xx` 这类地址。
- 0x10..0x1f 那 20 B 是**未初始化残留**（两库不同、与卡无关），可能偶然带出堆/栈指针 → 适合做**泄露**，
  不适合做**定向写入**。
- 结论：**"用相机重建的 root 记录内容覆盖 GOT"这条路不通**。写原语只能靠"落点"是 GOT，
  而内容必须是**我们自己构造的记录**（即卡上已有的、由 `Select→Create` 搬运的那条数据），
  这正是 `build_card.py` v6/v8 走的路（数组记录 data[1..8] = system 指针）。

---

## ④ 推荐的下一张卡设计（按顺序，每张一个判据）

前置（全部卡共用）：头部按 §0 真库布局但 `R` 自定、`count` 取大值（如 120000，< 122880）、
root 记录 idx0 为 type0 + 两条合法字符串 ref（照 `build_card_b.py`），
**位图只置 0 / 两条字符串位**，其余全空 → `FindNextIndex` 只能从 1 开始分配。

> 每张卡都记录：写前 sha256 → 插机 ≤4 min → 读回 sha256 + 文件长度 + 位图位集合。
> 文件长度给出 `idx_max`（§2.1 观测器），不用再靠死机猜。

**卡 J1（最少记录数 = 单写原语）**
- 卡上 `PRIVATE/M4ROOT/CLIP/` **空目录**（不放 MP4/XML），MEDIAPRO.XML 用 M5 版。
- `R = 0x1001`（所有落点都在池内，安全），count=120000。
- 判据：文件是否增长/增长到多少 → 相机只建 idx1(root)？还是仍建 1..4？
  只建 root ⇒ 我们拿到**单点 160 B 写**原语（内容不可控，见 §③）＋"只写一次"的干净时序。

**卡 J2（多记录 + R 敏感性，安全值）**
- 与卡 B 完全同布局，但 `R = 0x1001`，count=120000（全部落点在 10 MB 池内）。
- 判据：文件应增长到 `0x4000*ceil(0x10000+5*0x1001)/0x4000` 级别；不增长 = 触发条件还缺东西（回到 §2.2 第 3 条）。

**卡 J3（映射边界扫描，用 flush 观测器代替死机）**
- 卡 J2 布局，`R` 取 `0x2000, 0x4000, 0x8000, 0x10000` 递增写不同卡（或同一卡多次、每次只改 R）。
- 判据：能正常启动且文件增长 ⇒ 该 R 的 5 个落点都落在可写映射里；死机 ⇒ 越过空洞。
  这条把"真机 delta"从"一次赌博"变成"分段测量"。

**卡 J4（武器候选，仅在 J3 圈定区间后）**
- 目标：让 **idx1 的写点**（`0x10000 + R (mod 2^32)`）落在 `libmpr + 0x42d4b0`（strnlen@got）；
  idx2..4 的落点 `2R/3R/4R` 必须同时落进已测明的可写区间（这就是卡A/卡F 死机的根因，必须显式满足）。
- 若 J2 证明"修正 ref 后只创建 root/或只创建 1 条"，则退化为单点写：`R = (delta + 0x42d4b0 − 0x10000) mod 2^32`，
  内容走 `CreateArrayBinaryRecord` 的 32 B（`data[1..8]`）——仍需卡上有一条数组记录被 `Select→Create` 搬运，
  即沿用 `build_card.py` v8 的数组槽几何。
- 内容不可控的相机自建 root **不要**再指望用来覆盖 GOT（§③）。

---

## 5. 本轮验证状态

| 项目 | 状态 |
|---|---|
| 头部字段语义 / Load 校验范围 / 不校验记录校验和 | 指令级确证（0x20e65c 反汇编） |
| 位图容量 122,880 位、扫描上界 = count | 指令级确证（0x20edc0 循环 + 15 分块校验和） |
| STRBLK = 记录内 payload 容量，无独立字符串区 | 指令级确证（`CreateStringRecord` 全函数） |
| `CreateStringRecord` 地址 = `0x10000+(u32)(idx*R)` 回绕 | 指令级确证（`mul w0,w24,w0` + 累加） |
| 相机重建 4 条记录的值/落点/文件增长规律 | 样本数据确证（DUMP28M + NATIVE2 对照） |
| 重建触发条件（`count` 余量 + ref 可解析） | 现象+旁证确证；`ProvisionalRepairM4` 内部分支**未逐条验证** |
| root 记录 0x10..0x1f 为未初始化残留 | 强推测（两库形态不同、与卡内容无关），**未在 QEMU/unicorn 上单测** |
| 卡G/H "位图被置位 59/67 位" | **证伪/笔误**（保存镜像中不存在，且 131202 ≥ 122880 不可能） |
| 真机 delta | 仍未测（卡 J3 的方案把它变成可分段测量） |

未做：`ProvisionalRepairM4` 逐分支分析、`Select/RestorateFilePath` 的片段号回填细节、
`Update/ConvW` 的写序复核、任何写卡/真机实验。

### 本任务生成物（均 ≤ KB 级，无大文件）
`work/adis.py`（反汇编+PLT 命名）、`work/plt.py`（.plt→符号）、`work/xref.py`（bl 交叉引用）、
`work/addrref.py`（adrp/add 地址引用）、`work/mpr_Load.txt`（`mpr::_Load` 全量反汇编）、本报告。
未创建实验镜像、未执行回收；`DATABASE.*.BIN` 与 `postmortem.BIN` 原样未动。
