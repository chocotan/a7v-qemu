# MEDIAPRO.XML 解析链（libmpr.so, A7M5）只读审计

日期：2026-11-10  
目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`  
SHA-256：`23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`（本次复核一致）  
方式：**只读静态反编译 + 原指令核对**；未运行 VM/真机，未改固件。  
证据目录：`./evidence/`（`full_dis.txt` 为 objdump 全量反汇编，`vt.py` 为按 `.rela.dyn` 解析 vtable 的脚本，`dec_*.c`/`dis_*.txt` 为逐函数证据）。

---

## 0. 结论（先回答任务第 6 问）

**MEDIAPRO.XML 文件内容 → 可控写的链：当前证据下未成立。**
可达性、虚调用落点、容量合同、池对象布局、字符串/数值属性边界本轮全部审完，结论是
**计数被硬上界钳死在 99 / 2 / 5，写偏移与池对象实际尺寸吻合，没有文件内容驱动的越界写**。

| 问题 | 结论 | 置信度 |
|---|---|---|
| XML 元素/属性处理器是否可达 | 可达，元素处理链完整闭合到 `sub_241344` 池填充 | 高 |
| `sub_240e78` 是否有 32 位加法溢出 | **代码里有**（`add w2,w2,w3` / `add w1,w2,w1`，无溢出检查），但**三个计数不可被文件推到 0xffffffff**，不可利用 | 高（双重证据） |
| 三处指针写入是否与池对象尺寸交叉 | **不交叉**：池对象 0x5e8，`+0x288` 可容 108 项（计数≤99）、`+0x5a8` 容 8 项（≤2）、`+0x5c0` 容 5 项（≤5） | 高 |
| `StringAttribute<N>` 是否溢出 | 不溢出，每个 N 与相邻字段间距精确贴合（见 §5） | 高 |
| `sub_241180` 空环弹出 | 函数**无空检查**（只 `count-1`），但唯一调用点被 `sub_240e78` 门控；只有走加法回绕才会空弹 | 高 |
| 是否只有 DoS | 目前只支持**解析失败/拒绝服务级**结论；未见可控写原语 | 中高 |
| 能否绕过 canary | **不适用**：无栈写入原语；写候选全部是堆对象 | — |

一句话：**这条链是“进入解析器、走到池填充、然后被计数上界挡住”**；
真正值得后续跟的是 §7 里那条**参数绑定未闭合**的疑点（`ctx->vtable[2]` 的实参），不是计数回绕。

---

## 1. 虚调用真正落点（任务第 1 问）

### 1.1 跳板原指令

```
243b78: f9400400  ldr  x0, [x0, #8]      ; userdata[1]
243b7c: f9400003  ldr  x3, [x0]          ; vptr
243b80: f9400063  ldr  x3, [x3]          ; vtable[0]  ← start element
243b84: aa0303f0  mov  x16, x3
243b88: d61f0200  br   x16
243b90: f9400400  ldr  x0, [x0, #8]
243b94: f9400002  ldr  x2, [x0]
243b98: f9400442  ldr  x2, [x2, #8]      ; vtable[1]  ← end element
243b9c: aa0203f0  mov  x16, x2
243ba0: d61f0200  br   x16
```
注册处：`0x243a7c..0x243a88`，`XML_SetElementHandler(parser, *(0x4281d0)=0x243b8c, *(0x4274f8)=0x243ba4)`（GOT 槽按 `R_AARCH64_RELATIVE` 解析，addend 分别为 `0x243b8c` / `0x243ba4`）。

### 1.2 `userdata[1]` 的真实类型：**reader 自身，不是 0x422db0 ctx**

- `0x243a68` `str x0,[x19,#16]` 存 expat parser 到 `reader+0x20`；
- `0x243a6c` `mov x1,x19` / `0x243a70` `XML_SetUserData` ⇒ `userdata = reader+0x10`（parse-state 子对象）；
- `0x243b78` 取 `userdata+8` = `reader+0x18`；
- `0x243a18`（sub_243a18，唯一调用点 `0x2434cc` 在 reader 构造 `sub_2434a4`）写入 state 的两个字段：
```
243a18: adrp x2,427000 ; ldr x2,[x2,#4040]   ; *(0x427fc8) = 0x423e40
243a20: add  x2, x2, #0x10                    ; → 0x423e50  (state vtable)
243a24: stp  x2, x1, [x0]                     ; state+0=0x423e50, state+8=reader(this)
```
⇒ `reader+0x18 == reader`，trampoline 实际调用的是 **`reader` 的 vtable[0] / vtable[1]**。

reader 构造 `sub_2434a4`（`0x2434a4`）：
```
2434a4: ... field_0x0 = 0x423d40   ; reader vtable
        field_0x8 = a1             ; 数据源对象(config+0x30, 0xb000 blob)
        sub_243a18(&reader+0x10, reader)
        sub_2433cc(reader)         ; profile 区(reader+0xf918, 0x5e8B)初始化
```
分配处：`0x2306b4` `mov x0,#0xecf4`… 之前，`0x2306ac` 前的 `0x23069c`/`0x2306a4` 段，
reader = `operator new(0xff00)`（`0x230660..0x230694` 区段内 `d2800300`/`bl _Znwm` 后 `sub_2434a4`），
且 `0xf918 + 0x5e8 == 0xff00` —— profile 结构正好是 reader 的最后一个成员，**这一致性也反证 profile 尺寸 = 0x5e8**。

### 1.3 两个真正的分发表

| 表 | base | 项宽 | 索引 |
|---|---|---|---|
| start element | `0x423dd0` | 0x10 | `*(u32*)(reader+0x28)`（"state"） |
| end element | `0x423d60` | 0x10 | 同上 |

`0x241a3c`（vtable[0]）：
```
v1 = *(u64*)(0x423dd0 + state*0x10);
v2 = *(u64*)(0x423dd8 + state*0x10);       ; 低1位=“需要 this 调整”
v3 = v2 >> 1;
if (v2 & 1) v1 = *(void**)(v1 + *(long*)(reader + v3));
v1(reader + v3);
```
`0x241a78`（vtable[1]）结构相同，base = `0x423d60`。

展开后的元素处理器（state 由处理函数自己回写，全部为常量 0/1/2/4/5）：

| entry | state | 函数 | 匹配元素名（memcmp 原串） | 作用 |
|---|---|---|---|---|
| `0x423dd0` | 0 | `0x2427c0` | `"MediaProfile"`(0xd) | 根元素；`sub_2425fc` 解析 xmlns/createdAt/version/baseUri |
| `0x423de0` | 1 | `0x242860` | `"Properties"`(0xb) / `"Contents"`(9) | 置 state=2/4，记录字节偏移 |
| `0x423df0` | 2 | `0x2438a4` | `"System"`(7) / `"Attached"`(9) / `"Metadata"`(9) | 置 state=3 |
| `0x423e10` | 4 | `0x2434f8` | `"Material"`(9) | `reader+0x30=0`、`sub_2433cc` 重置 profile、`sub_242934` 解析 17 个属性、state=5 |
| `0x423e20` | 5 | `0x2432bc` | `"Component"`(0xa) / `"Proxy"`(6) / `"RelevantInfo"`(0xd) | **三个计数自增点** |
| end `0x423d60` | 0 | `0x241ab4` | — | `ret` |
| end `0x423d70` | 1 | `0x242288` | `"MediaProfile"` | `store+0xea7c = byteIndex` |
| end `0x423d80` | 2 | `0x242148` | `"Properties"` | `store+8 = byteCount` |
| end `0x423db0` | 5 | `0x2421e0` | `"Material"` | **提交：`ctx->vtable[2]` → `0x2312bc` → `sub_241344` 池填充** |

虚表（`.rela.dyn` 解析）：
```
0x423d40  reader vtable : [0]=0x241a3c [1]=0x241a78 [2]=0x2439b0(D1) [3]=0x2439c4(D0,0xff00) [4]=0x241ab4 [5]=0
0x423e50  state  vtable : [0]=0x2439ec(ret) [1]=0x2439f0(delete,0x18)
0x422db0  ctx    vtable : [0]=0x23091c(ret) [1]=0x230968(delete 0x18) [2]=0x2312bc
                                           [7]=0x233004 [8]=0x230920(return 0) [9]=0x231348
0x423440  store  vtable : [0]=0x233b00(ctor) [1]=0x233b3c(dtor)
```
`0x422db0` 是**由立即数构造**而非 reloc：`0x23310c` `ldr x0,[*(0x4280e0)=0x422da0]` + `0x233114` `add x0,x0,#0x10`。
ctx 三字结构 `{0x422db0, a1, outer+0x58}` 在 `0x233118` 由 `stp x0,x20,[sp,#48]` 建立，交给 `sub_2424e8` 存进 `reader+0x40`（仅解析期间有效，`0x2424e8` 返回后清零）。

> 注：主会话给的"handler vtable 0x422db0，`+0x00` 空、`+0x08` delete"描述与本次 dump 一致，
> 但**它不是 expat 的 start/end 跳板目标**；跳板目标是 reader vtable `0x423d40`。
> `0x422db0[2]=0x2312bc` 是由 `0x2421e0` **按名字直调**（`*(*ctx[1]+0x10)`），不是 expat 事件。

---

## 2. 容量合同 `sub_240e78`（任务第 2 问）

### 2.1 原指令（0x240e78，共 9 条）

```
240e78: b9428422  ldr  w2, [x1, #644]     ; c1 = profile+0x284  (u32)
240e7c: b945a023  ldr  w3, [x1, #1440]    ; c2 = profile+0x5a0
240e80: b945b821  ldr  w1, [x1, #1464]    ; c3 = profile+0x5b8
240e84: b9404400  ldr  w0, [x0, #68]      ; cap = manager+0x44
240e88: 0b030042  add  w2, w2, w3         ; c1+c2      32 位，无溢出检查
240e8c: 11000421  add  w1, w1, #0x1       ; c3+1       32 位，无溢出检查
240e90: 0b010041  add  w1, w2, w1         ; (c1+c2)+(c3+1)
240e94: 6b00003f  cmp  w1, w0
240e98: 1a9f87e0  cset w0, ls             ; 无符号 <=
```
加法溢出**客观存在**：`c1=0xffffffff, c2=0xfffffffe, c3=2` ⇒ `w1 = 0`，`0 <= cap` 通过。

### 2.2 `[a0+0x44]` 不是常量

`a0` = 池管理器（`outer+0x58`，`operator new(0x48)`，`0x230698`/`0x2306ac` → `sub_240fc4`）。
`sub_240fc4(0x240fc4)` 建立：
```
field_0x0  = pool 基址   (config+0x28 = operator new[](config+0x10 & ~3))
field_0x8  = pool 字节数 (u32)
field_0xc  = pool_size / 0x5e8      ; 槽位数
field_0x10 = new[](0x1d4b0)         ; 空闲槽索引环(A) 数组
field_0x18 = new[](0xea58)          ; 环A 值数组，cap field_0x20 = 0x3a96 = 14998
field_0x30 = new[](count*8)         ; 环B（u64 指针环）
field_0x38 = count                  ; 环B 容量 == 槽位数
```
环 B 头：`+0x30 base / +0x38 cap / +0x3c wr / +0x40 rd / +0x44 count`（push `0x240ea0` 步长 8、写 `+0xc`；pop `0x241180` 读 `+0x10`）。
⇒ **`[manager+0x44]` = 环 B 剩余可用块数，是运行期动态值**（`sub_240ed0` 按槽位数逐个 push 初始化）。
它不是"常量上界"，所以回绕一旦成立，写迭代次数完全由环内容决定（环空时 `0x241180` 反复返回同一槽位）。

### 2.3 三个计数的**唯一**写者都被硬钳位（关键否证）

用 `add x21,x19,#0xc,lsl #12` + `#15260/#16056/#16080` 找到全部访问点。
**写入只有三处**，都在 `sub_2432bc` 的分支里：

```
243338: ldr w0,[x21,#15260]   ; c1 = profile+0x284
24333c: cmp w0, #0x62         ; ≤ 98
243340: b.hi 24336c           ; 超限 → 写 err=0x18 到 reader+0x30 并放弃
243358: str w0,[x21,#15260]   ; c1++ ⇒ 最大 99

24330c: ldr w0,[x21,#16056]   ; c2 = profile+0x5a0
243310: cmp w0, #0x1
243314: b.hi 2433bc
24332c: str w0,[x21,#16056]   ; c2++ ⇒ 最大 2

243394: ldr w0,[x21,#16080]   ; c3 = profile+0x5b8
243398: cmp w0, #0x4
24339c: b.hi 2433c4
2433b4: str w0,[x21,#16080]   ; c3++ ⇒ 最大 5
```
另外 `+0x284/+0x5a0/+0x5b8` 在整个库中**没有其它写入**：
`str w?,[x?,#644]` 全库仅 `0x240d50/0x240d88/0x240db8`（`sub_240bc4` 的 profile→池对象整体拷贝）；
`#0xfb9c/#0xfeb8/#0xfed0` 立即数只出现在上述比较点。
`<Material>` 的属性表（`sub_242934`，17 项）覆盖的 profile 偏移为
`0x000,0x0ac,0x0f4,0x120,0x130,0x148,0x194,0x1b0,0x1dc,0x1f8,0x214,0x21c,0x224,0x22c,0x248,0x250,0x274`
——**不含 0x284/0x5a0/0x5b8**，所以属性值写不到计数上。

⇒ 回绕需要的 `0xffffffff` 量级**不可达**；`(c1,c2,c3) ≤ (99,2,5)`，和 ≤ 106。

### 2.4 写入偏移 vs 池对象实际尺寸：**不交叉**

池对象尺寸 0x5e8，四条独立证据：
1. `0x241094/0x2410d0/0x24110c/0x24112c`（`sub_241038` 释放槽位）`memset(obj, 0, 0x5e8)`；
2. `sub_2433cc` 用 `0x25c` 与 `0x218` 步长在 `reader+0x50 .. reader+0xf914` 之间切块，
   `(0xe9e4-0x50)/0x25c = 99`、`(0xf914-0xee9c)/0x218 = 5`；
3. `sub_23148c` `memcpy(a1, profile, 0x5e8)`（`0x2314xx` 区段）；
4. reader 分配 `new(0xff00)`，`0xf918 + 0x5e8 = 0xff00`。

| 写入点原指令 | 起始偏移 | 对象内可容项数 | 计数上界 | 结论 |
|---|---|---|---|---|
| `0x2413cc str x0,[x26,x22,lsl #3]`（x26=obj+0x288） | +0x288 | `(0x5e8-0x288)/8 = 108` | 99 | 余 9 项 |
| `0x2413f4 str x0,[x26,x22,lsl #3]`（x26=obj+0x5a8） | +0x5a8 | `(0x5e8-0x5a8)/8 = 8` | 2 | 余 6 项 |
| `0x241420 str x0,[x1,#1472]`（1472=0x5c0 + idx*8） | +0x5c0 | `(0x5e8-0x5c0)/8 = 5` | 5 | 恰好满 |

profile 源侧数组同样吻合（`sub_2433cc`）：`+0x288` 处 99 项、`+0x5a8` 处 2 项（`0xfec0/0xfec8`）、`+0x5c0` 处 5 项。
**两侧都不越界**。

---

## 3. `sub_241180` 不是分配器（任务第 3 问）

```
241180: b9401002  ldr  w2, [x0, #16]      ; rd
241184: aa0003e1  mov  x1, x0
241188: b9400803  ldr  w3, [x0, #8]       ; cap
24118c: f9400000  ldr  x0, [x0]
241190: f8625800  ldr  x0, [x0, w2, uxtw #3]   ; 无 count 检查、无空判断
241194: 11000442  add  w2, w2, #1
241198: 6b03005f  cmp  w2, w3
24119c: 1a9f1042  csel w2, w2, wzr, ne          ; rd 回绕
2411a0: b9001022  str  w2, [x1, #16]
2411a4: b9401422  ldr  w2, [x1, #20]      ; count
2411a8: 51000442  sub  w2, w2, #1         ; 可以变成负数
2411ac: b9001422  str  w2, [x1, #20]
```
即"环形自由表弹出"，返回值是池块指针（固定 0x5e8 池），**不做任何分配**，也没有 `count==0` 检查。
计数变成负数后仍继续按 rd 回绕取值 = **重复交出同一批块指针（别名/UAF 型重复使用）**。
但调用点只有 4 处（`0x2413ac/0x2413c8/0x2413f0/0x241414`），全部在 `sub_241344` 内、且被 `sub_240e78` 门控
（要求 `count ≥ c1+c2+c3+1 ≥ 1`），所以在计数不可推大的前提下**空弹不可达**。

`sub_240ea0`（push）同样无 `count < cap` 检查（`0x240ec4 add w1,w1,#1; str`），理论上可把 count 顶到 cap 以上；
`sub_241038` 的回收路径会 push，但每次 push 前都有对应 pop，本轮未找到可放大 count 的文件路径。

---

## 4. XML 属性值拷贝（任务第 4 问）

属性表（`sub_242934`，17 项）+ 长度检查原语：

| 处理器 | 检查 | 实际写入 | 目标偏移 / 邻接间距 |
|---|---|---|---|
| `0x241d84` | `strlen ≤ 0x88` | `memcpy(&a1[2],s,len)`, `a1[len+8]=0` | 0x000，间距 0x0ac ✔ |
| `0x241e04` | `≤ 0x3f` | 同上 | 0x0ac，间距 0x48（8+63+1=0x48）✔ 精确贴合 |
| `0x241f04` | `≤ 0x20` | 同上 | 0x0f4（间距 0x2c）/0x1b0 ✔ |
| `0x241e84` | `≤ 0x40` | 同上 | 0x148，间距 0x4c ✔ |
| `0x241f84` | `≤ 0x12` | 同上 | 0x194/0x1dc ✔ |
| `0x242004` | `≤ 0x10` | 同上 | 0x1f8/0x22c ✔ |
| `0x241d04` | `≤ 4` | 同上 | 0x274，间距 0x10 ✔ |
| `0x2422d8/0x242384/0x242430` | `strlen == 0x10/0x20/0x40` | 十六进制解码 8/16/32 字节 | 0x130/0x250 ✔ |
| `0x241b4c` | 纯十进制数字 | `a1[1] = (u32)v4`，随后才检查 `v4>>32` | 数值字段（0x214/0x248）✔ |
| `0x241be8` | 纯十进制数字 | `field_0x4 = (short)v4`（16 位截断，无范围检查） | 0x21c/0x224 ✔ |

结论：**`StringAttribute<N>` 的 N 与字段间距逐项精确匹配（含结尾 NUL），没有固定数组溢出**。
数值路径只有"截断后落库"的问题（`0x241b4c` 先写 `a1[1]` 再校验高位），影响字段语义，不影响相邻内存。

---

## 5. `0x23091c` / `0x230920` 是否吞掉错误（任务第 5 问）

- `0x23091c` = `ret`；`0x230920` = `mov w0,#0; ret`；两者位于 ctx vtable `0x422db0` 的 `[0]`/`[8]`。
- 本轮确认 **expat 的 start/end 回调不经过这两个槽**（走 reader vtable `0x423d40`），
  所以它们**不是**"把 XML 事件吞掉"的静默路径。
- 但 `0x2312bc` 的失败分支是静默的：
```
2312bc: sub_240e78 → 若为 0 且 sub_241344 返回 0，只调 sub_240218(2, file, 0x47, 0)
2313xx: 之后仍无条件执行 (**(*ctx[1]+0x10))(ctx[1], profile, count)
```
即**池填充失败只记日志，随后照样继续后续虚调用**，不向上返回错误。
这是"错误不改变控制流"的实例；在计数不可放大的前提下只导致 profile 数据不完整，未构成本轮可利用点。
- `0x230920`（return 0）被 `vtable[8]` 的调用者当作"成功/未变更"处理时同样是弱错误处理，未定位到直接后果。

---

## 6. `sub_241344` 全貌（供后续复核）

```c
uint sub_241344(manager, u32 slot, u32* profile) {
  for (;;) {
    if (sub_240e78(manager, profile)) {
      obj = pop(manager+0x30);                              // 0x2413ac
      for (i=0; i<profile[0x284]; i++)                       // ≤99
          *(u64*)(obj+0x288+i*8) = pop(manager+0x30);        // 0x2413c8
      for (i=0; i<profile[0x5a0]; i++)                       // ≤2
          *(u64*)(obj+0x5a8+i*8) = pop(manager+0x30);        // 0x2413f0
      for (i=0; i<profile[0x5b8]; i++)                       // ≤5
          *(u64*)(obj+0x5c0+i*8) = pop(manager+0x30);        // 0x241414
      sub_240bc4(obj, profile);                              // 逐块 memcpy 0x25c
      push(manager+0x18, slot);                              // 空闲槽环
      *(u64*)(manager->[0x10] + slot*8) = obj;               // 0x241440
      return ok;
    }
    if (!manager->[0x2c]) break;                             // 空闲槽环为空
    sub_241038(manager, pop(manager+0x18));                  // 淘汰并回收
  }
}
```
`sub_240bc4` 的 `for(i<c1) memcpy(dst[i], src[i], 0x25c)` 里，`dst` 是刚弹出的池块、
`src` 是 profile 的 `+0x288+i*8`；因 `c1 ≤ 99` 而源数组恰有 99 项，**不读到下一字段**。

---

## 7. 未决项（下一步优先级）

1. **`ctx->vtable[2]` 的实参绑定（最高优先级）**
   `0x2421e0`（Material 结束）反编译为
   `(**(void**)(*ctx + 0x10))(ctx, *(u64*)(reader+0x38) /*store*/, reader+0xf918, *(u32*)(reader+0x30))`，
   而 `sub_2312bc(a0=ctx, a1=u32, ...)` 把 `a1` 当**槽位下标**用于
   `0x241440 str x20,[x0, w25, uxtw #3]`（`x0 = manager->[0x10]`）。
   若 `a1` 真是 store 指针低 32 位，则该 str 是**野写**；若反编译参数次序有误、实为
   `store->[0xc]`（Material 序号），则受 `store+0` 的 `≤0x3a96` 检查保护。
   需要：对 `0x2421e0` 逐指令核对 `x1..x3` 装载（`ldr/ldp` 现场），确认后即可对 §0 表格定稿。
2. **`sub_241464` 的槽位搬移**：`0x2414a4` 起循环上界写死 `0x3a94`(=14996)，
   访问 `slot_table + 0x1d4a0/+0x1d4a8`（index 14996/14997）。若 `pool_size/0x5e8 < 14998`，
   这是一处**常量越界读写**（8~16 字节），但需先拿到 `config+0x10`（pool 字节数）的实际常量来源
   （`sub_230564` 的第三参数，调用链在 `0x23f820` / `0x2477b4`，本轮未取到外层常量）。
3. `sub_240ea0` push 无 `count<cap` 检查：需要构造"回收路径多 push"的时序才能放大环 B count，
   目前只有 `sub_241038` 一条回收路径，未找到放大机会。
4. 未做：动态验证（无 VM/真机运行），因此 §0 的"不可达"是**静态上界证明**，不含运行时对象复用/并发
   （媒体加载可能多线程并发解析同一 manager）导致的竞态。

---

## 8. 证据清单（`evidence/`）

| 文件 | 内容 |
|---|---|
| `full_dis.txt` | `aarch64-linux-gnu-objdump -d` 全量反汇编（758,566 行），所有引用地址可 grep 复核 |
| `vt.py` | vtable/指针表 dump 工具，按 `.rela.dyn` 的 `R_AARCH64_RELATIVE(1027)` / `ABS64(257)` / `GLOB_DAT` 解析 |
| `dis_243a2c.txt` | `XML_ParserCreate/SetUserData/SetElementHandler/XML_Parse` 与 canary 原指令 |
| `dis_243b78.txt` | start/end 跳板原指令 |
| `dis_240e78.txt` | 容量检查 9 条原指令 |
| `dis_241180_2411b4.txt` | 环 pop/push 原指令（含无空检查） |
| `dis_241344.txt` | 三处指针写入 + 回绕索引原指令 |
| `dis_233004.txt` | ctx `{0x422db0,a1,outer+0x58}` 构造与 `sub_2424e8` 调用 |
| `dis_counters.txt` | 三个计数的 `cmp/b.hi/str` 钳位原指令 |
| `dis_23148c.txt` | 槽位查询/`sub_242578`/`sub_241344` 调用点 |
| `dec_*.c` | 逐函数反编译：`241344 240e78 241180 2312bc 23148c 233004 2424e8 2427c0 242860 242288 242148 24210c 242194 2421e0 2438a4 2434f8 2432bc 2433cc 2434a4 243a18 240ed0 240fc4 240a00 241c84 241d04 241d84 242004 241e04 241f04 241e84 241f84 241b4c 241be8 242934` |
| `vtable_423d70.txt` | `0x423c80..0x423f48` 指针表全 dump（reader/state/ctx 虚表与分发表） |

复现要点：
```bash
B=final/a7m5-qemu/runtime/original-usr/lib/libmpr.so
aarch64-linux-gnu-objdump -d $B > full_dis.txt
python3 evidence/vt.py 0x423d40 8 "reader vtable"
python3 evidence/vt.py 0x422db0 16 "ctx vtable"
python3 evidence/vt.py 0x423dd0 8 "start dispatch table"
```

---

## 9. 附：唯一仍可疑的"野写"候选（必须先关闭）

`0x2421e0`（Material 结束）现场原指令（`dis_233004.txt` 同区段可复核）：

```
24222c: d29f2302  mov  x2, #0xf918          ; profile = reader+0xf918
242230: ...       ldr  x1, [x0, #56]        ; x1 = *(reader+0x38) = store
2422xx: ...       ldr  x0, [x0, #64]        ; x0 = *(reader+0x40) = ctx
2422xx: ldr  x3, [x0]                       ; ctx vptr = 0x422db0
2422xx: ldr  x3, [x3, #0x10]                ; vtable[2] = 0x2312bc
2422xx: blr  x3                             ; f(ctx, store, profile, *(u32*)(reader+0x30))
```
而 `0x2312bc` 把第 2 实参当 **u32 槽位下标**：
```
2312xx: ...  bl sub_240e78(manager, profile)
2312xx: ...  bl sub_241344(manager, a1, profile)
241440: f9400a60  ldr  x0, [x19, #16]        ; manager->slot_table
241444: f8395814  str  x20, [x0, w25, uxtw #3]   ; slot_table[a1] = obj   ← 野写若 a1 是指针
```
两种解释：
- (A) 反编译参数次序有误，实际 a1 = `store->[0xc]`（Material 序号，`sub_233004` 把 DB 查询结果
  `sub_223ad4` 的返回值写进 `store+0xea80`），受 `store+0` 的 `≤0x3a96` 检查保护 → 无问题；
- (B) 反编译正确，a1 = store 指针低 32 位 → `str x20,[slot_table + (store&0xffffffff)*8]`
  是**指针值可控但地址不可控**的野写（必然崩溃，不构成稳定利用，但会掩盖真实根因）。

关闭方式：对 `0x2421e0` 的 `x1/x2/x3` 装载逐条核对（`ldr x1,[x0,#56]` 之后的 `mov` 链），
确认第 2 实参寄存器在 `blr x3` 前是否被重新赋成 `ldr w?,[store,#0xc]`。
本轮因预算用尽**未完成**，标记为 blocked。
