# A7M5 (ILCE-7M5) libmpr.so — RAW/ARW/TIFF IFD 解析链只读审计

- 目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`
- SHA256：`23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`
- 方法：`kuna` 反编译 + `aarch64-linux-gnu-objdump`/capstone 反汇编 + 手工解析 `.rela.dyn`/`.rela.plt`（vtable 中的 `R_AARCH64_ABS64` 槽在文件里是 0，必须按重定位解析，否则 vtable 会读错）。
- 只读，未运行 VM/真机，未修改原件。证据见 `evidence/`（48 个文件，144 KB）。

---

## 0. 结论（先给判定）

**没有找到”文件内容 → 可控写 / 函数指针覆盖 → root 代码执行”的完整链。**
ARW 路径目前的静态证据只支持：解析器在已读入的缓冲区内做 OOB **读** 或直接拒绝（DoS/解析失败）。
**不足以 root。**

已确认存在的可疑点只有一个可量化项：`0x33d014` 的 `elemsize(type) * count` 32 位乘法**无溢出检查**（F-1）。
但该函数的后续越界检查会把越界 entry 直接丢弃（返回 -1，不落表），因此单靠它拿不到写原语；
要利用必须找到“用 `count` 而不是用算出的 `size` 再做长度”的消费者，本轮**未找到**（未穷举，见 §5）。

置信度：可达性（`*.ARW` 扩展名 → libarw → analyze）**高**；
“无写原语”这一否定结论 **中**（覆盖了 IFD walker、XMP 扫描、app_arw 缩略图拷贝；未覆盖全部 Sony 私有 tag 消费者）。

---

## 1. 可达性：卡上文件如何进入 RAW 解析器

| 步骤 | VA | 证据 | 说明 |
|---|---|---|---|
| 类型判定 | `0xe9ea8` | `dec_0xe9ea8.c` | **只看扩展名**：`strnlen(name,0x105)` 后对末 4 字节 `strncasecmp`。`.ARW` → 2。不读文件头、不看 DB。 |
| 工厂 | `stillutil::creater` `0xe9e1c` | `dec_0xe9e1c.c` | type 2 → `operator new(0x13c0)` + `sub_337518` |
| 对象 vtable | `0x337518` | `d.py 0x337518` 反汇编：`ldr x0,[0x428550]; add x0,x0,#0x10; str x0,[x19]`；`0x428550` = `R_AARCH64_RELATIVE 0x4264c0` | 运行时 vptr = **0x4264d0**（libarw 函数表） |
| 分派 | `libstill::ana_if` `0x341740` | `dec_ana_if.c` + 反汇编 `0x34176c..0x34184c` | `ldr x2,[vptr+0x30]; blr` → analyze；成功后再 `ldr x4,[vptr+0x20]; blr` |
| analyze | `0x338138`（`0x426500`） | `dec_0x338138.c` + 反汇编 | 见 §2 |
| get | `0x337b14`（`0x4264f0`，`R_AARCH64_ABS64` 重定位） | `dec_0x337b14.c` | 分析成功后才调用 |

vtable 实测（重定位解析后，`evidence/vtable_0x4264d0.txt`）：

```
0x4264d0 +0x00 0x3371cc   +0x20 0x337b14  libarw::get
         +0x10 0x33713c   +0x28 0x337dfc
         +0x18 0x339374   +0x30 0x338138  libarw analyze
```

> 注：任务书里的 `0x426b20` 是 **app_arw** 的函数表（vptr 0x426b20，`+0x20 = 0x34ad90 app_arw::get`，`+0x30 = 0x344b94`）。
> **卡上 .ARW 走的是 libarw（0x4264d0），不是 app_arw。** app_arw 的 analyze `0x344b94` 里确实有一次
> `memcpyThreadSafe`（`0x344c18`），但它的长度来自 get_if 结构体字段（`[x20+0x1c0]`）与 `x20` 指针，不是 IFD 里的 count，
> 且目标端有 `dst_end` 参数，属于拍摄/写出侧，不构成本任务的输入面。置信度：中高（依据 vtable 槽位与 `0xe9e1c` 的对象构造）。

调用者 `mpr::stillplay::getRecordInfo`（`0xeb158`）实测：
`sub_e9ea8` → `Fsys_Open` → `operator new/0x35015c(0x40000)` → `sub_350e24`/`sub_e9f64` →
`Fsys_Read(fd,[sp+0xa8],[sp+0xa0])` → `stillutil::creater`（PLT `0x900d0`）→ 复制 0x30 字节参数块 →
`libstill::ana_if`（PLT `0x93ed0`）。**缓冲区上限 0x40000**（`0x35015c(0x40000,0)`）。

可达前提：卡上存在文件名以 `.ARW` 结尾的文件（大小写不敏感），且该文件被回放/索引路径选中。
**不要求文件头合法**，因此伪造任意内容 + `.ARW` 名字即可进入解析器。

---

## 2. `0x338138`（libarw analyze）实际做了什么

反汇编 `0x338138`：

```
ldr w24,[x1,#8]        ; type/len 字段
ldp x21,x23,[x1,#0x10] ; x21 = base 指针, x23 = 另一个指针
mov x0,#0x26f8 ; bl operator new
sub x23,x21,x23        ; size = x21 - x23
bl 0x349a00            ; 构造 RAW/IFD 解析对象（0x26f8）
bl 0x34b324            ; 解析驱动
...
ldr x0,[x19,#0x1370] ; ldr x0,[x0,#0x38] ; mov w1,#0x2bc ; bl 0x33c00c   ; 查 tag 700 (XMP)
bl 0x34b4b8 ; 0x1d060  ; 新对象
bl 0x34c1bc(x22, entry_value, 0x1000, 2, 0)
```

要点：
- 传给 IFD 解析器的 `size = base - end`（寄存器语义见 §5 未决项 U-1），**没有在这里对 `size` 做 clamp**；
  真正的边界在 IFD walker 内部（§3）。
- XMP 只看 entry 的 `value` 字段，**窗口固定 0x1000**，不取 IFD 里的 count/length。这是本轮唯一确认“长度不由文件决定”的复制路径。
- `sub_34c1bc`（`dec_0x34c1bc.c`）：`a3==2` 时跳过 `0x34bcf0` 的 JPEG APP1 定位，直接
  `for (v10=0; v10 < v2(=a2=0x1000); ++v10) strncmp(a1+v3+v10, "<?xpacket", 9)`。
  末尾最多读 `a1+0x1000+8` → 越过 0x1000 窗口 8 字节，但该窗口位于 0x1d060 的对象内部（padding 充足），**不构成可利用 OOB**，只是逻辑上的越界读。置信度：中。

---

## 3. 共用 TIFF IFD 核心（真正的边界逻辑）

### 3.1 `0x33bf34` ctor（`dec_0x33bf34.c` + 反汇编 `0x33bf34..0x33bfc8`）

```
stur x1,[x0,#-0x44]   ; x0=this+0x200, x1=0x0004_0000_0000_0200
```
→ `*(u32*)(this+0x1bc) = 0x200`（最大 entry 数 512）
→ `*(u32*)(this+0x1c0) = 0x40000`（IFD 区域上限 256 KiB）

其余布局：`+0x28` 字节序标记（堆上 1 字节）、`+0x30` base、`+0x38` end、`+0x48` 格式（4 = BigTIFF）、
`+0x4c` 标志、`+0x50` base_off、`+0x1b4` 0、`+0x1b8` 总大小。

调用方 `0x3427d0`（`dec_0x3427d0.c`，RAW 顶层 walk）：
```c
sub_33bf34(v6, endian, v10, v10 + (size & 0xffffffff), 2, 1, 0, a0[0xc]);
```
并且在构造子 IFD 前先做 `sub_34b21c(offset, size)` 校验。

### 3.2 `0x34b21c`（`dec_0x34b21c.c`）— 唯一的 offset/size 合法性检查

```c
if (size >= 8 && off >= 8 && off < size) return off <= size - 2;
```
即：**offset 必须 ≥ 8 且 < 总大小**，余量 ≥ 2。无符号，无符号比较正确。

### 3.3 `0x33d174` walk（`dec_0x33d174.c`）

```c
count = (fmt==4) ? read_u32(base) : read_u16(base);
if (this->max_entries /*0x1bc=0x200*/ < count) return -1;      // 条数上限 ✓
for (i=0;i<count;i++){ r=sub_33d014(this, p); if(r<0) return -4; if(r>=5) total+=r; p+=12; }
if (p - base > 0x40000 /*0x1c0*/) return -2;                    // 区域上限 ✓
next = read_u16(p);
if (base + (size-1) < next+3) return -3;                        // 下一 IFD 偏移 ✓
```
两处上限是**常量**，不由文件决定；`count` 有 0x200 上限。

### 3.4 `0x33d014` entry 解析（`dec_0x33d014.c`）— F-1

```c
count = read_u32(entry+4);
type  = read_u16(entry+2);
size  = elemsize(type) * count;          // ← 32 位乘法，无溢出检查
valoff= read_u32(entry+8);
data  = (size >= 5) ? base + (valoff - base_off)   // 32 位减法可回绕
                    : &entry[8];
if (base + (total_size - 1) < data + size - 1) {   // 末尾越界检查
     if (tag == 0x2001) { size = 0; goto out; }    // 0x2001 特殊放行，但跳过落表
     if (tag != 0xffffcd41) return -1;             // 其它越界 entry 丢弃
}
store 16-byte raw entry (tag/type/count/value)     // 0x33c95c
```

- **F-1（32 位乘法溢出）确实存在于 ARW 路径**：`0x33d014` 由 `0x33d174` 调用，`0x33d174` 由 `0x3427d0`（RAW 顶层）调用。
  `count` 完全来自文件（entry+4），`elemsize` 由 type 决定（1/2/4/8…）。`0x10000*0x10000` 等组合可回绕成小值。
- **但溢出本身不产生越界**：回绕后 `size` 变小，`data+size-1` 更容易落在缓冲区内 → 检查通过 → entry 被**当作合法**落表。
  危险在于后续消费者若用 `count` 重新计算长度（而不是用落表的 size），就会得到巨大长度。
- 若 `valoff < base_off`，`valoff - base_off` 在 32 位下回绕成 ~4 GiB，`data = base + 4GiB`，
  `data+size-1` 远大于 `base+total-1` → 被丢弃（除非同时 size 也回绕到极小，使 `data+size-1` 回绕不了 64 位、仍然巨大 → 仍被拒）。
  因此**负偏移不构成写/读原语**，只会被拒绝。
- 置信度：F-1 存在 **高**；“不可直接利用” **中高**（依赖消费者行为）。

### 3.5 落表与查表

- `0x33c95c`（`dec_0x33c95c.c`）：16 字节 entry 追加写；容量不足时走 `0x33c860`（扩容，`memmove/memcpy`，长度是**已有表项数 × 16**，不是文件字段）。
- `0x33c00c`（`dec_0x33c00c.c`）：按 tag 线性查 16 字节表，返回表项地址。

---

## 4. 复制点清单（RAW/ARW 范围 0x337000–0x34d000）

用 capstone 扫描全部 `bl` 到 `memcpy/memmove/memset/strncpy/strcpy/__memcpy_chk` 的调用点（脚本见 `evidence/copy_sites.txt` 的生成说明），逐一核对长度来源：

| 函数 | 复制点 | 长度来源 | 判定 |
|---|---|---|---|
| `0x33c860` | 0x33c8f8 memmove / 0x33c91c memcpy | 表项数 × 16（内部计数） | 安全 |
| `0x33c980` | 0x33cb60/0x33cbfc memcpy | 固定/内部 | 安全 |
| `0x33d014` | 无复制 | — | 只落表 |
| `0x339374` | 0x33994c memcpy 0x270；0x339978 memcpy 0x98 | **常量** | 安全 |
| `0x34b4b8` | 14 处 memcpy/memset | 全部常量（模板字符串 0x24a/0x42/0x4b/0x50/0x55 等） | 安全 |
| `0x34c64c` | 7 处 memcpy | 常量/固定头 | 安全（写头路径） |
| `0x341f10` | 0x342014… | 定长 EXIF 字段 | 安全 |
| `0x344b94` | `memcpyThreadSafe` | `[x20+0x1c0]`（get_if 字段，非 IFD） | app_arw，非卡上路径 |
| `0x33fd8c` | 0x3400e4 strncpy + 多处 memcpy | 常量 | 安全 |

`memcpyThreadSafe` = `0x34f8f0`（4 字节 `b 0x91fd0`）→ `mpr::dmac::memcpy` `0x34f730`：
先试 DMA（`mp_dmac` vtable `+0x10`，参数 `dst,src,len`），失败再走 libc `memcpy`。
5 参数形式为 `(dst, src, dst_end, src_end, len)`，调用点都带 `dst_end`，未见“长度直接取文件字段且无 end 检查”的组合。

---

## 5. 未决项（本轮时间用尽，未验证）

- **U-1**：`0x338138` 中 `size = base - end` 的两个指针来源（`[a1+0x10]` / `[a1+0x18]`）未与 `0xe9f64` 填充的 0x30 字节块逐字段对齐。
  若实际是 `end - base`，则一切正常；若是 `base - end`，`sub_34b1f0` 会收到负 size，需继续跟 `0x34b1f0` 与 `0x33d174` 的 u32 截断行为。
- **U-2**：未穷举 Sony 私有 tag 消费者（`0x9400/0x9401/0x201/0x202/0x111/0x117`）。
  `0x339374` 中已见 `0x2044`、`0x144`、`0xffffcd41` 的查表，但 `0x33c00c` 的 62 个调用点只抽查了 4 个。
- **U-3**：未确认 `0x34c1bc` 的第一个参数（entry value，u32）如何变成有效指针（疑似 `0x34b990/0x34bcf0` 内部加了 buffer 基址），这决定 XMP 扫描是否真的落在 0x1000 窗口内。
- **U-4**：`app_arw`（0x426b20）的实际构造点未定位（未找到写入该 vptr 的 ctor），因此“app_arw 只用于拍摄侧”是中高置信度推断，非实证。

## 6. 复现方式

```bash
python3 work/a7m5-raw/d.py 0x338138 0x1a0         # 反汇编
python3 work/a7m5-raw/vt2.py 0x4264d0 0x50        # 带重定位的 vtable
kuna decompile <lib> 0x33d014                     # 反编译
```
（`work/a7m5-raw/` 为本轮临时分析脚本，非交付物。）
