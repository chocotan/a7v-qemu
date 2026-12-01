# 主会话追加核验记录（2026-11-10，第二轮）

## 1. 未知/不匹配扩展名 → `__assert_fail` 直接 abort（DoS，低severity）

`stillutil::creater 0xe9e1c`：

```c
if (a0 != 1) {           // JPEG
  if (a0 != 2) {         // RAW/ARW
    if (a0 != 4)         // HEIF
      __assert_fail("0",
        "/home/jp10239/git-work/build/git_root/BuildWorkSpace/Mpr-Library_201H/"
        "userspace/app/still/stillutil.h", 0x6b,
        "libstill* stillutil::creater(mpr::StillType)");   // no-return
```

类型来自 `sub_e9ea8 0xe9ea8`：只看扩展名，`.JPG`→1、`.ARW`→2、`.HIF`→4、`.WAV`→8、**其它→0**。

因此：
- `.WAV` → `creater(8)` → assert；
- `.MP4` / `.TXT` / 无扩展名等 → `creater(0)` → assert。

结论：**只要这些文件名被 `getRecordInfo 0xeb158` 处理（而不是先被数据库分类过滤），AP 会 assert abort**。
仅 DoS，不是 root。可达性取决于上层是否只对 DB 标记为 still 的记录调用 `getRecordInfo`（未枚举完，按 candidate）。
M5 未定义 NDEBUG（断言字符串与 `__assert_fail` 调用都在二进制里）。

## 2. HEIF 越界写确认是栈 + canary 门控

`0x336f94` 的 `a1 != 0` 分支：

```asm
337044  mov  x21, x2          ; 调用方缓冲
33704c  mov  x2, #0x1cc
337054  bl   memset
337058  add  x23, sp, #0x58   ; 栈缓冲
337078  bl   memset
337084  mov  x2, x23          ; 传给 0x33448c 的是栈缓冲
337088  bl   0x33448c
3370f8  mov  x2, #0x1cc
3370fc  bl   memcpy           ; 成功后才回写调用方（有界）
```

canary `[sp,#552]` = `sp+0x228`，缓冲 `sp+0x58` → 偏移 `0x1d0`。写指针向上、步长 12，必须先踩 canary。
`0x33448c` 只有这一个调用点（`0x337088`），所以不存在“同一段代码写堆”的旁路。

## 3. MEDIAPRO 池对象实际大小 = 0x5e8（由释放路径反推）

`sub_241038 0x241038`（归还路径）对每个池对象执行 `memset(v2, 0, 0x5e8)`，
并把它压回环形自由表；池对象指针数组内联在 profile 结构里：

```c
v3 = *(void**)(((long*)a0)[2] + a1*8);            // profile 对象
for (i=0;i<[v3+0xa1];i++)  v2 = *(void**)(v3 + 0x288 + i*8);  memset(v2,0,0x5e8);
for (i=0;i<[v3+0x168];i++) v2 = *(void**)(v3 + 0x5a8 + i*8);  memset(v2,0,0x5e8);
for (i=0;i<[v3+0x16e];i++) v2 = *(void**)(v3 + 0x5c0 + i*8);  memset(v2,0,0x5e8);
```

`sub_241344 0x241344` 用同一组偏移/计数，但写的是 `v4`（刚从自由表弹出的池对象，0x5e8 字节）：

- `+0x288 + i*8` → 可用 0x360 字节 = 108 项；
- `+0x5a8 + i*8` → 可用 0x40 字节 = 8 项；
- `+0x5c0 + i*8` → 可用 0x28 字节 = 5 项。

`sub_240e78 0x240e78` 只检查 `(a1+a2+a3+1) <= 环形自由计数`（`[a0+0x44]` = ring+0x14），
**没有逐数组上限**，也没有 32 位加法溢出检查。

含义：
- 若计数由 XML 控制且**不**制造加法回绕，则受“自由对象数”约束，最多约 121 项，仍在 0x5e8 内 → 不越界；
- 若制造回绕（如 `0x1000 + 0xFFFFEFFF + 0 → 0`），第 1 个循环可控越界约 0x8000 字节（写入值为池对象指针），
  但第 2 个循环的 0xFFFFEFFF 次写入会迅速打穿映射 → **崩溃**，难以成为可控写；
- 因此当前判断仍是 **DoS 优先**，除非计数并非来自 XML 或存在“只让一个循环大”的组合（未找到）。

以上为静态推断，`mediapro/` 子代理正在逐函数核对计数来源。

## 4. MEDIAPRO blocked 项已由主会话闭合（2026-11-10 第三轮）

子代理留下的唯一未闭合项：`0x2421e0`（Material 结束）调用 `0x2312bc` 时，第 2 实参
究竟是 `store->[0]`（Material 序号）还是 store 指针低 32 位（后者 ⇒ `0x241440 str x20,[slot_table+w25*8]` 野写）。

主会话逐指令核对 `0x2421e0`：

```asm
2421e0  stp  x29,x30,[sp,#-48]!
2421f0  mov  x19, x0              ; x19 = reader
2421f4  mov  x0, x1               ; x0 = element name
2421fc  add  x1, x1, #0xab0       ; "Material"
242204  bl   memcmp               ; 名字不匹配则跳过
24220c  ldr  x1, [x19, #56]       ; x1 = reader+0x38 = store 指针
242214  ldr  x0, [x19, #64]       ; x0 = reader+0x40 = ctx
24221c  ldr  x2, [x0]             ; x2 = ctx vptr (0x422db0)
242220  ldr  w1, [x1]             ; ★ w1 = *(u32*)store = store->[0]，不是指针低 32 位
242224  ldr  w3, [x19, #48]       ; w3 = reader+0x30
242228  ldr  x4, [x2, #16]        ; x4 = vtable[2] = 0x2312bc
242230  add  x2, x19, #0xf918     ; x2 = profile
242234  blr  x4                   ; 0x2312bc(ctx, w1, profile, w3)
```

关键指令是 `0x242220 ldr w1,[x1]` —— **解引用 load**，取的是 store 对象首字段（u32），
不是指针本身截断。该字段在同函数稍后（`0x24223c..0x242250`）被检查/递增：

```asm
24223c  mov  w0, #0x3a95          ; 14997
242240  ldr  w20, [x21]           ; w20 = store->[0]
242244  cmp  w20, w0
242248  b.hi <error>              ; > 14997 拒绝
24224c  add  w20, w20, #1
242250  str  w20, [x21]           ; 递增回写
```

而 `0x2312bc` 内部把 `w1` 原样传给 `0x241344(manager, w1, profile)`（`0x2312f8 mov w1,w22; bl 241344`），
后者用 `a1` 做 8 字节槽位下标写 `manager->[2]` 槽表；槽表按 14998 项（`0x3a94*8=0x1d4a0`）分配。

结论：**`a1` 是受 `≤0x3a95` 门控的解析器内部计数（store->[0]），不是指针位；不存在野写**。
MEDIAPRO 方向维持"无可控写"结论，该 blocked 项闭合。

剩余未决（维持子代理标注）：`0x241464` 槽位搬移循环上界 0x3a94 是否与 pool 字节数
（`config+0x10`）匹配——若 pool 更小是常量越界读写 8~16 字节；需要 `sub_230564` 第三参的
外层常量来源（调用链 `0x23f820`/`0x2477b4`），本轮未取到。

## 5. MEDIAPRO 槽位表常量已闭合（第三轮，主会话）

子代理第二项剩余疑点：`0x241464` 槽位搬移循环上界 0x3a94（访问 slot_table+0x1d4a0/+0x1d4a8，
即 index 14996/14997）是否与分配的 pool 字节数匹配。

主会话定位池管理器构造 `0x240fc4` 与初始化 `0x240ed0`，逐指令核对：

```asm
; 构造 0x240fc4(manager, pool_base(x1), pool_bytes(w2))
240fd4  mov  w0, #0x5e8           ; profile 对象尺寸 1512
240fd8  str  w2, [x19, #8]        ; +0x08 = pool_bytes
240fdc  udiv w2, w2, w0           ; pool_bytes / 0x5e8 = 池对象数
240fec  str  w2, [x19, #12]       ; +0x0c = 池对象数
240fe4  mov  x0, #0xd4b0 ; movk x0,#0x1,lsl#16   ; x0 = 0x1d4b0 = 120,016
240ff0  bl   _Znam                ; slot_table = new u64[0x1d4b0/8]
240ff4  str  x0, [x19, #16]       ; +0x10 = 槽位表 ★ 分配恰为 15002 项
240ff8  mov  x0, #0xea58
240ffc  bl   _Znam                ; ring = new u64[7499]
241004  str  x0, [x19, #24]
241008  mov  x0, #0x3a96          ; 14998
24100c  str  x0, [x19, #32]
241014  ubfiz x0, x20, #3, #32    ; 池对象数*8
241018  bl   _Znam
24101c  str  x0, [x19, #48]
```

初始化 `0x240ed0` 用 `memset(slot_table, 0, 0x1d4b0)`（与分配精确相等），随后把全部池对象
压入环（`0x240f84..0x240fa8`，上界 `[x19,#12]`=池对象数）。

搬移循环 `0x241464` 的最高访问：`str x4,[x3,#8]`，`x3 = slot_table + 0x1d4a0` ⇒ 写
`slot_table+0x1d4a8` = **index 15001 < 15002**，在界内；`0x2315dc` 的 `0x3a96` 检查、
`0x242244` 的 `0x3a95` 门控均与 15002 项槽位表一致。

**结论：MEDIAPRO 槽位表无越界读写，该方向全部疑点闭合（无写原语）。**

## 6. 第三轮：DMM 写候选闭合 + infoleak 新线索复核（主会话）

### 6.1 DMM memcpy 候选（infoleak2 报告的 4b）——闭合为"不可达"

infoleak2 发现 `stillplay::_set_raw_main_decode_param 0xebb58` 在 `0xebcac` 有
`memcpy(dst_DMM, get_if_t+0x370, get_if_t+0x368)`，且 `app_arw::get 0x34adfc/0x34adf4` 会把
TIFF tag `0x2010` 的 count/offset（`sub_ecf8c` 返回，**无 clamp**）写入这对字段——若可达，
这是"文件长度 → 定长 DMM 堆缓冲 memcpy"，**无 canary 保护**，比 HEIF 栈写更直接。

主会话逐层核实：

1. **调用点确认存活**（此前 kuna xrefs 报 0 引用是因为调用走 PLT `0x92870`）：
   `0xec76c`（∈`_play 0xebe9c`）与 `0xefca0`（∈`_read_data 0xeddac`）两处 `bl 0x92870@plt`。
2. **唯一文件驱动写入者在 app_arw::get**：全库扫描 `[x+872]/[x+880]` 写入点，
   文件来源的只有 `0x34adfc`（count，无 clamp）与 `0x34adf4`（data_ptr）；其余是 ctor 默认值/电影区/模板。
3. **app_arw 类在本固件中从未实例化**（决定性）：
   - vtable `0x426b20`（slot+0x20=`0x34ad90` get，+0x30=`0x344b94` analyze）；
   - 全库 adrp/add 扫描：无任何指令计算出 0x426b20；
   - `.rela.dyn` 扫描：无任何 GOT/数据槽持有 0x426b10/0x426b20（对比：libarw 的 vptr 经
     `0x428550`（RELATIVE→0x4264c0）+0x10 安装，模式完全不同）；
   - 原始字节搜索 0x426b20/0x426b10 仅命中 `.rela.dyn` 自身的 r_offset（即 vtable 自己的槽）；
   - 无直接 `bl 0x34ad90`。
   ⇒ app_arw 是共享代码库（Mpr-Library）在**拍摄侧产品配置**使用的类，本构建无构造点 ⇒ 死代码。
4. **卡上文件路径的兜底**：libjpeg/libarw/libheif 的 get 均不写 +0x368/+0x370 ⇒ 保持初始化默认（0/null）；
   `_set_raw_main_decode_param` 在 `0xebbc8 ldr w0,[x20,#872]` / `0xebbd0 ldr w0,[x20,#368]`
   任一为 0 即走错误路径返回 2，**memcpy 不执行**。

**结论：DMM 写候选闭合为 unreachable（死类），不构成写原语。**

### 6.2 infoleak2 其余结论（子代理，主会话抽查复核）

- HEIF vtable 真值：`+0x50=0x337154`（空桩）、`+0x58=0x33a334`、`+0x60=0x33a3b0`、`+0x68=0x33a830`；
  16 槽逐指令审：均只操作 `AREA_MULTI_LIST_T*`，不接触 `get_if_t` ⇒ 无转发泄露。
- `GetPartialObject 0xe14cc`：读长 = 驱动回报 `read_buf_size`（`RequestBuffer 0xec60c` msg type 3）+
  剩余请求 + bufSize 三重钳位 ⇒ 无 OOB 读回显。
- `GetFileDataWithObjInfo 0xbd7b0`（L5）：ExtInfo 段由 `s_ExtInfo.size`（固定 `new[0x434]` 的实际写入量）+
  剩余空间钳位（`0xbd940/0xbd988`）⇒ 否证。
- `PublishPublicKey 0x3585b8`：回包只有状态码 0/0xBD；输出 = tmpfs `/tmp_mpr/*` + 卡上 `PUB_INFO.TAR`（公开证书）⇒ 无内存回传。
- `MtpwObjectManager::GetThumb 0xdd4e4`：全镜像无调用者、无 .so 导入 ⇒ 死代码；活路径 `MrpwGetThumb 0xf64dc` 走已钳位通道。

**三项 candidate-negative 全部闭合为否定 ⇒ HEIF 升级路径（canary 泄露）仍关闭。**

## 7. 第四轮主会话自查：pool_bytes 来源闭合（低风险项终结）

`0x230698..0x2306ac` 是池管理器唯一构造点：

```asm
230698  mov  x0, #0x48          ; manager = new(72)
23069c  bl   _Znwm
2306a4  ldr  w2, [x19, #16]     ; pool_bytes = outer->[0x10]
2306a8  ldr  x1, [x19, #40]     ; pool_base  = outer->[0x28]
2306ac  bl   0x240fc4           ; ctor(manager, base, bytes)
```

`outer+0x10` 由 `sub_230564` 第三参写入（`0x230568 str w2,[x0,#16]`），调用链经
`0x23f810/0x2477a4` 两个转发壳继续上溯。**该值只决定池对象数（= pool_bytes/0x5e8），
即环形自由表容量（`sub_240e78` 的 cap）；它不参与任何写偏移或写长度。**

而写侧两条界均与 pool_bytes 无关：
1. 池填充三循环的计数被 XML 处理器硬钳 99/2/5（第二轮 §2.3）；
2. 槽位搬移 `0x241464` 的访问由槽位表尺寸（固定 15002 项）界定（§5）。

另：`0x230668..0x230694` 用常量 `w1=0xb000` 构造两个 0x18 字节容量对象——同样是容量参数，
不参与写几何。**该项终结：pool_bytes 无论来自哪个常量，都不构成越界条件。**

## 8. 第五轮主会话自查：libmpr `.got.plt` 可写性（GOT 目标的前提）

`readelf -lW/-SW libmpr.so` 实测（注意：第一轮记录的 `GNU_RELRO 0x62bd700+0x95b900` 是 **appFw.so**，不是 libmpr）：

```
GNU_RELRO  vaddr 0x41ebe0  size 0xa420   → 覆盖 [0x41ebe0, 0x429000)
.got       0x426ff0..0x428fe8 (0x1ff8)   → 在 RELRO 内（重定位后只读）
.got.plt   0x428fe8..0x42db30 (0x4b48)   → 前 0x18B(.dynamic/link_map/resolver) 在 RELRO 内；
                                           PLT 槽 0x429000..0x42db30（~299 槽 × 8B）在 RELRO 外 ⇒ 运行时可写 ✔
.data      0x42db30..（.bss 0x4994a8..0x589d08，含 gp_db@0x506040）⇒ 可写
```

⇒ **libmpr 是标准 partial RELRO：GOT-PLT 槽运行时可写**；距 gp_db[1] 偏移 = delta + 0x429000±
（1.53 GiB + 4.3 MiB），在 32 位回绕窗口内。SIDB 写原语以 GOT-PLT 为目标在"可写性"上成立，
剩余问题只在旧值×部分覆盖的武器化组合（由 TARGETS.md 专项回答）。
