# M5 插卡即执行 — 最终工件（a7m5-re2 会话）

日期：2026-11-10 · 状态：**unicorn 全链指令级验证通过，已写入 SD 卡，待真机插卡**

## 结论

`DATABASE.BIN` 伪造 → 媒体加载 repair 链 → `ConvRecordInfo2RecordStructure`
→ `CreateStringRecord` 以 32 位回绕偏移把 `strnlen@got` 改写为 `system` →
同函数下一字段 `sub_1f2a78(0xd1)` 的 strnlen 调用即 `system("A:/PRIVATE/M4ROOT/CLIP/<触发名>")`。

第四轮配方遗漏的关键事实（本轮 harness 修正）：
1. **ConvW 在字符串前先创建 40 字节电影参数 binary record 占第一槽** → 武器化字符串是
   第二 create：`STR_IDX*R ≡ T_dev`，binary 落 `STR_IDX-1`。
2. binary 的 40 零字节落在 `libmpr+0x429554`（.got.plt 内，5 槽：
   GetDecStatusPts64/signalLock 构造/GetMediaIdFromUniqueId/heap_select/osal_set_msg_src，
   均不在 binary-create→system 窗口内调用）。
3. 写值第 8 字节是原 strnlen 指针保留高字节（libc 地址恒 0x00）→ 槽完整变 system。
4. system 参数 = 0xd1 全串 = 真实文件路径 → **命令注入靠文件名**；
   文件名不能含 `/ : " * < > ? \ |`（exFAT 禁字符 + 路径分隔符），
   故用 `mount -L A7C2DUMP t;cd t;. m` 免斜杠方案（busybox 按卷标挂 p2 到相对目录）。

## 设备几何（variant A）

| 参数 | 值 | 依据 |
|---|---|---|
| delta = gp_db[1] − libmpr | 0x61de8000 | 12 个 guest RAM 样本 10/12 |
| libc 基址 | 0x7ff7612000 | 8/11 |
| system | 0x7ff7652598 | libc+0x40598 |
| strnlen@got | libmpr+0x42d4b0 | RELRO 外 |
| R / STR_IDX / COUNT / HINT | 16229 / 101441 / 101504 / 101440 | STR_IDX·R=0x622054a5 |
| 写入字符串 | `/\x98\x25\x65\xf7\x7f` | system 指针低 6 字节 |

触发文件名（p1 `PRIVATE/M4ROOT/CLIP/`，内容=C0062.MP4 副本）：
```
C0062;mkdir -p t;mount -t ext2 -L A7C2DUMP t;mount -t ext2 mmca2 t;cd t;. m;.MP4
```

## 卡上内容（/dev/sdd）

**p1 exFAT `A7C2CAM`**
- `PRIVATE/DATABASE/DATABASE.BIN` — 武器化（10485760B，
  sha256 `c0e8e304b49fb5239da9e6206de545a2d04e5dcb5441c9841e86cdb4634e20e7`）
- `PRIVATE/M4ROOT/CLIP/C0062;…;.MP4` — 触发文件（内容与 C0062.MP4 逐字节一致）
- 原 C0062.MP4 / C0062M01.XML / C0002.* 保留未动

**p2 ext2 `A7C2DUMP`**
- `/m` — 触发入口（source 型 wrapper，转发 `$PWD` 给 m5boot.sh）
- `/m5/m5boot.sh` — a7c2 实战版改参（$1=SD 根）：写证据、root shell、sshd:2222 仅密钥
- `/m5/ssh/` — 复用 a7c2 的 authorized_keys + host key（0700/0600）
- `/m5/backups/` — passwd 备份目录
- `/m5/DATABASE.M5ORIG.BIN` — M5 原生 DB 备份（0x939000，回滚用）
- 原 a7c2/ 全树保留未动

## 验证记录

- `verify_final.py`（真卡 DATABASE.BIN + 真实触发名，unicorn 全指令）：
  `Select rc=0` → `ConvW rc=0` → `slot=0x7ff7652598 == system`（含保留高字节）
  → `system arg = A:/PRIVATE/M4ROOT/CLIP/C0062;…;.MP4` → **FULL CHAIN VERIFIED**
- 写卡后逐字节读回比对：DB、触发 MP4 均一致。

## 真机步骤

1. 相机查固件版本 = 35020_04.2026041302（Setup → Version）；不同勿插（写入错位，媒体进程崩溃重启，无害但无意义）。
2. 插卡开机（媒体库加载即触发；无需播放）。
3. 成功判定：拔卡后 p2 有 `/m5/evidence.txt`、`boot.log`；相机网络内 `ssh -p 2222 root@<相机IP>`（用 a7c2 同把私钥）。
4. 未中（布局 variant 差）：无持久副作用；插回电脑恢复
   `DATABASE.M5ORIG.BIN` → `PRIVATE/DATABASE/DATABASE.BIN`，删触发 MP4 即回原状。
5. 已知不确定项：busybox `mount -L`/裸 `mmca2` 设备名解析（两条路都试了）；
   失败则 evidence 仍会落盘（system 已执行），ssh 步骤跳过。

## 风险与回退

- 媒体进程在 system 返回后仍会走完 ConvW 的后续 create（第二次字符串 create 落
  4GiB 窗口内某偏移），进程可能随后 SIGSEGV 重启 —— 命令已执行完，属预期。
- 固件不符 / 布局 variant 不符 → 单次 miss，无变砖路径（不改固件、nflasha 未触碰
  除 /etc/passwd 的可逆编辑，且该编辑有 sha256 备份+回读校验）。

## v4 修复(2026-11-11 晨): MEDIAPRO.XML 是修复的硬门

**插入3 失败根因**: mpr::_Load 的修复门 = sidb::Load 成功 **且 MEDIAPRO.XML 解析成功**
(sb_mediaProLoaded=1) 才调 ProvisionalRepairDcf/M4。时间线还原:
- 插入1(10日晚): 你在 M5 上录 C0062 → M5 自己写过 XML(systemId=ILCE-7M5 系) → 解析过 → 修复跑 → DB 被重写(1.76GB 追加)
- 11日 01:21 卡回 A7C2 测试 → A7C2 重写 XML(systemId=D81068FFFE0AC49B/ILCE-7CM2)
- 插入3(11日晨): M5 解析 A7C2 的 XML 失败 → sb_mediaProLoaded=0 → ProvisionalRepairM4 未调用
  → DB 原封不动(观测吻合: 卡上 DB sha256 与写入时完全一致、无追加)

**v4 修复**: 重写 MEDIAPRO.XML 为 M5 版(libmpr 硬编码期望值):
- systemId="A0CC2BFFFE3EC99F"(libmpr 0x36ecea 硬编码)
- systemKind="ILCE-7M5"、masterVersion="XAVC-M4@2.40.00"(硬编码, 原 A7C2 XML 也同值)
- mediaId="00000000957296C1C49B"+"A0CC2BFFFE3E"(卡序列号+M5系统ID)
- 旧 A7C2 XML 备份: MEDIAPRO.A7C2.BAK

**插入时实际修复入口**(与 harness 验证的 RepairM4Inconsistencies 不同但同链):
ProvisionalRepairM4(0xded48) → GetRootSet(type0+contentType2, 真机验证含2) → Select →
文件枚举匹配(触发文件名解析出片段号62=记录值) → 状态差异 → sidb::Update → 同一 ConvW → 数组写 → GOT=system → system(触发路径)
- 潜在风险: PRM4 的 Update 第4参=0(RepairM4Inconsistencies 传1), 未逐指令验证该差异影响
- FindM4Object 对 >127 字符名会跳过(v52-9<=0x76), 触发名 89 字符安全

判定: p2 出现 /m5/evidence.txt 或 ssh -p 2222 root@相机IP
若 M5 仍拒 XML: 备选=在 M5 上重新录制一段到本卡(让 M5 自己写 XML)后再换 DB 测试

## v5 诊断卡(2026-11-11 上午): 重启信号

**时间线修正**: 相机时钟比电脑慢 ~1.5h(用户 08:15 插卡, 相机写 WAV mtime=06:45)。
两次会话对照(同一张 v3 卡+伪造 M5 XML):
- 会话H(08:15): 修复启动(建 WAV=MakeM4RootSubFolder) → 死于 GOT 覆写(delta 抽中
  17% 少数派 → 写落只读页 → 媒体线程 SIGSEGV → 卡永远"加载中"但 UI 活)
- 会话N(09:30+): 正常识别、全盘零痕迹 → delta 命中 83% → system() 执行 →
  旧载荷 mkdir/mount/. m 全失败 → 静默返回 → 修复正常完成
- 备择解释: 会话N 修复把记录当"无差异"静默跳过(未到 Update)

**v5 触发名**: `C0062;sleep 40;reboot;echo 0062.MP4`(35B, 无斜杠——exFAT 文件名禁 `/`,
查 /proc/mounts 类载荷不可行; 后续可用 $(pwd|cut -c1) 合成斜杠)
判定: 插卡开机 ~40s 相机自动重启 = system() 以 root 执行实证
DB sha256: e483fe6dca35f615a0e957e691e78a93eb75a8504d7ccaf12f7b4d9349607bab
harness 全链: GOT 槽=system ✓ + system arg=完整触发串 ✓ (PYTHONPATH=
analysis/sd-security-audit-20261106/m5-gstreamer/test-deps 提供 unicorn 2.1.4)

**variant B(delta=0x612e3000) 无解**: libmpr 可写区=[0x429000,0x585d08)(RELRO 至
0x429000); k∈[0,5] 全约束搜索无解 → 无法单卡双覆盖, 靠重复开关机抽样(83%/次)


---
# v6 统一模型与确定性触发(2026-11-11 午) — 三审查仲裁后

## 0. 三份交叉审查(gpt-6.1-sol×2/grok-4.7/kimi-k3.1-pro)对前期结论的修正

| 议题 | 旧结论 | 裁决后结论 |
|---|---|---|
| 内存布局样本来源 | "12次真机" | **QEMU** 12次独立冷启动(12 PID/socket/console.log 均核实, LAYOUT.md 自证 `runtime/tmp/pytest-*`); 真机 delta 完全未测; 83% 只是 QEMU 内分布(10/12 独立启动) |
| 会话N(正常识别/零痕迹)解读 | "delta 命中→system 执行→载荷静默失败" | **错误**。真相=六字段全匹配→PRM4 静默跳过, Update/system 从未执行(见§2实测) |
| 会话H(挂死)解读 | "delta 未命中→GOT 写崩" | 存疑。更可能卡在 WAV 目录首次创建阶段(MakeM4RootSubFolder), 未到记录循环; DB 未动与两种解释都兼容, 无 tombstone 不可裁 |
| RepairM4Inconsistencies "纯导出" | 无内部调用者 | 错误: mpr::ReConstruct(0xdb7cc)@0xdb9ac 经 PLT 0x93f90 调用它(GOT 0x42cb98 已核实); 但插卡入口=_Load→PRM4 无争议 |
| libmpr 可写区 | [0x429000,0x585d08) | 算术修正: **0x589d08**(0x41ebe0+0x16b128); variant B(0x612e3000) 无解结论仍成立, 真因=仅存两组解的前置 40B binary 写落 RX 段(0x2d01ec/0x3b8e6e) |
| 相机钟慢 1.5h | 当作事实 | 合理假设, 未验证(无第二时间戳/相机钟对照) |
| verify2 "FULL CHAIN" | 当作全链证明 | 降级: 两阶段人工桥接(池高地址哨兵读回+手工写真槽重放), 算术✓但非同地址空间单次证明; 入口是 RepairM4Inconsistencies(传参1)而非 PRM4(传参0), Update 第4参差异已核实只跳过 RecTargetParam, 不影响 ConvW |
| strnlen 预填偏移 | libc+0x7e9a4 | 实为 +0x7d9a4(kimi); 当前数组 8 字节全量覆写不受影响 |

## 1. PRM4 修复流程的权威模型(gpt-6.1-sol 仲裁, /tmp/prm4.c+/tmp/fm4obj.c 行号级)

```
_Load(0xdf8a8) → [sb_sidbLoaded@0xdfc7c ✓] + [sb_mediaProLoaded@0xdfd60 ✓]
  → ProvisionalRepairM4(slot, a1=0, a2=0, ...)   @0xdfe98 (movz w1/w2 #0 已核实)
    → MakeM4RootSubFolder(建齐 CLIP/SUB/TAKE/THMBNL/WAV)
    → GetRootSet(1,&x,5,0,1,0) → 排序集
    → FindM4Object: 枚举 CLIP/ 文件 → std::map<u16 clip#, ExistedFileInfo>
        key=clip 编号(MP4 取 name[len-8:len-4], XML 另一路径)
        同编号不同前缀: 首个被接受的前缀胜出(0xde488 前缀比较), 后到异前缀文件被跳过
        收尾清洗: map 项须同时有 MAIN(+0x60) 和 NRT(+0x70), 否则整项擦除(fm4obj.c:289)
    → 记录与 map 按编号归并遍历:
        编号相等 → 五对存在标志比较(MAIN/NRT/THM/SUB/WAV: map节点+0x60..+0xa0 vs
                   记录侧 v38[0/0x107/0x20e/0x315/0x41c]) + 只读属性比较
                   v74(=recordInfo+0x24) vs v36[+0x5c](=被接受文件 Fsys attr bit0 之 OR)
        **Update 唯一触发 = `if (v74 != v36[0x5c])` (prm4.c ~0xdf270-0xdf280, b.ne→Update)**
        a2=0 → GetRemain 成功且剩余≠0 → sidb::Update(0xffffffff, ri, 0, 0) @0xdf4d4
        视频参数/时长/帧数假值 ≠ 触发条件(ConvW 内部才消费)
```

枚举顺序安全性: 目录序和名字序两种假设下都是 C0062.MP4('.'0x2E) < 触发名(';'=0x3B) < C0062M01.XML('M'), 前缀"C"先确立→触发名被跳过(无害)→XML 正常配对为 NRT。

## 2. 我们记录的六字段实测(flagdump.py, 真 Select on v5 DB idx1)

| 字段 | 记录侧实测 | 文件侧 | 匹配 |
|---|---|---|---|
| MAIN ri[0x000] | 4 (非零) | 1 | ✓ |
| NRT ri[0x107] | 46 (非零) | 1 | ✓ |
| THM/SUB/WAV ri[0x20e/0x315/0x41c] | 0 (Select未写=clear后0) | 0 | ✓ |
| 只读 ri[0x024] | 0 | 0 | ✓ |
| clip ri[0x1a] | 62 | 62 | ✓ |

→ 全匹配 = 会话N静默跳过的机器级证据; system 从未在真机执行。

## 3. v6 确定性触发: exFAT 只读位

Update 触发条件唯一可控变量 = 文件侧只读 OR。已执行:
`FAT_IOCTL_SET_ATTRIBUTES(0x21)` on C0062.MP4 → 读回 0x21(READONLY|ARCHIVE) ✓
→ 下次插卡: 文件侧只读=1 ≠ 记录侧 0 → 必然走 Update→ConvW→CreateArrayBinary→
  池偏移 0x622054a3+0xc+1 处 8 字节=strnlen@got 槽(QEMU delta 0x61de8000 几何,
  真机 delta 未知) → sub_1f25f0(0xd1) 首 PLT → system("A:/…C0062;sleep 40;reboot;echo 0062.MP4")

一次性质: Update 把只读=1 写回记录 → 再插不触发; 每轮测试后需重置(改回属性或重写 DB)。

## 4. 测试判定树(插卡后观察 ≤4 分钟; Update 先扩写 DB 到 ~1.65GB 再 sleep 40)

| 现象 | 结论 | 下一步 |
|---|---|---|
| 媒体加载后 ~1-3 分钟相机自动重启 | 全链打通(delta 也对) | 换完整载荷(mount p2→m5boot.sh) |
| 卡死/一直加载 | Update 触发但真机 delta 不合(写崩) | 拔卡看 DB 变化确认; 下一步需真机 delta 测量 |
| 正常识别无重启 | 查 DB: 变=Update 触发但写落 writable-miss; 没变=只读位未被读到 | 前者做真机 delta 探测, 后者复查 attr 路径 |
| (DB 变化的判据 = sha256/mtime 变, 预期扩到 ~1.65-1.76GB) |

## 5. 当前卡状态(2026-11-11 午后, 已卸载待测)

- DATABASE.BIN: v5 重启信号版 sha256 e483fe6d…(R=15187/slot=108401/count=108416)
- 触发文件: C0062;sleep 40;reboot;echo 0062.MP4 (35B, 内容=C0062.MP4 副本)
- **C0062.MP4 attr=0x21 只读** ← 本轮唯一新增变量
- MEDIAPRO.XML: 伪造 M5 版(已实证过门: 会话H建了WAV)
- 复现: `python3 build_card.py && PYTHONPATH=…/test-deps python3 verify2.py` / `flagdump.py`

## 6. 遗留未验证项(诚实清单)

1. 真机 delta 分布(QEMU 12 启动 ≠ 真机); 真机 libc/system 地址
2. PRM4 → ConvW 中间层(Update(…,0)→ConvW)未在 harness 单次贯通(PRM4 真入口 runner 卡在 C++/Fsys 仿真, verify_prm4.py INCOMPLETE)
3. 相机 busybox 的 sleep/reboot 可用性(标准 busybox 均有, 未实证)
4. 看门狗 vs sleep 40(插入1 曾完成 1.76GB 长写未被杀, 间接证据宽松)
5. exFAT 只读位 → Fsys attr bit0 的映射方向(静态上 v36[0x5c] 取 Fsys 属性 bit0, 预期成立)
6. WAV mtime 06:45 vs 操作 08:15 = 相机钟慢 1.5h(未独立验证)


---
# v7 审查A裁决(2026-11-11 午后) — 模型再修正

## 已被推翻/修正的结论(独立 unicorn 复核, 证据在 independent-k123/)

1. **flagdump.py 偏移错误 0xd0**: v38(栈-0xe30)与 recordInfo v35(栈-0xf00)差 0xd0。
   五标志真实偏移 = ri+**0xd0/0x1d7/0x2de/0x3e5/0x4ec**(选择器@0xdf110/0xdf3d8/0xdf410/0xdf450/0xdf46c)。
   真实 clear@0xadee0→Select 后: **MAIN=1, NRT=0, THM/SUB/WAV=0**, 只读 ri+0x24=0, clip=62。
   → 记录声称"无NRT"而文件侧有 C0062M01.XML → **NRT 失配本身就触发 Update**(w28 路径)。
2. **Update 第二入口(w28/v65)**: 只读相等时 `0xdf284 cbz w0→0xdf2d8 cbz w28→0xdf2dc`。
   w28 置位: 0xdf250(补缺失槽)/0xdf4bc(清多余槽)/0xdf874(只读不等且a2≠0); 每记录 0xdf0e0 清零。
   unicorn 实跑: w28=1 走 0xdf2dc(Update 准备) ✓。Update 调用点仍唯一@0xdf4d4, 但控制流入口有二。
   → "只读比较是唯一门"**错误**; 只读位(已置)与 NRT 失配是**双保险**。
3. **注册路径与 Update 共用同一 sidb::Update(0,0)+SetFlushArea**; 无注册专属立即 Flush;
   Register@0xdf618 与 Update 准备@0xdf2ec 同置 *a4=1(修复发生标志)。
   **纯 Delete(0xdf570/0xdf5bc)不置 *a4=1 且不发 record-changed 回调** → 若上层靠修复标志
   请求 Flush, 纯 Delete 可留在内存、卡面不变(会话N候选解释之一, 待 appFw 消费条件验证)。
4. Flush@0x2213e0: Fsys_Seek/Write/Flush; guard: pseudoMediaId→不写, 状态错→0x409, 保护→0x408。
   **sidb::Unload 不调 Flush** → 未落盘的脏区随拔卡丢失。直接调 Flush 者: mpr::SidbFlush(Edit)、
   file::flushDB/_FlushDB、显式重建修复、静态拍摄、视频结束队列、WAV 写入等; _Load/PRM4/Register 均不直接调。
5. 插入1先例(DB 10MB→1.76GB 落盘)证明插卡期间 Flush 可被上层触发; 具体发起者尚未恢复。

## 会话N解释排序(审查A)

1. 流程未到达该记录比较(某早退点: 门/MakeM4RootSubFolder/GetRootSet/FindM4Object/sort/Select)
2. 前缀污染→map 清洗→纯 Delete(无修复标志→可能不触发 Flush→卡面不变)★新候选
3. 进了 Update 准备但 GetRemain 失败/余量0, 或 Update 错误出口(0x211034/0x21146c/0x211474/0x21147c)
4. 成功 Update+脏区登记但 Flush 未发起(被 v1 先例削弱但未排除)
5. root/map 双缺或编号不等(需组合才成立)
6. 历史输入版本/取证对应错误

## 对测试的影响

- 当前卡(NRT 失配+只读失配双触发)在"编号相等分支可达+map 存活+GetRemain 通过"下必进 Update
- 判定树需细化: DB 无变化≠Update 未执行(Flush 时序); 需配合"正常关机后再拔卡"提高 Flush 概率
- 审查A建议的下轮观察法: 固定起点+记录目录项顺序+区分"root/bitmap 被删|NRT 链接补齐|新 ID 注册"三种 DB 变化形态; 拍一张照片再关机可强制触发公共 Flush(区分候选2)


---
# v8/v6卡(2026-11-11 下午) — 修复"XML先行"致命伤

## 致命伤发现(test_nrt2 事件序)
带 LR 的事件序证明: `[restore期strnlen×2(无害) → CreateArray×2(GOT写) → strnlen(NRT槽)]`
- v5 记录 NRT=0 → PRM4 把 NRT 补成 XML 路径 → **写槽后第一笔 strnlen 实参=XML 路径**(非载荷),
  且垃圾返回值(32512)使 ConvW 在 NRT 槽后中止 → MAIN 槽的 system 永远轮不到 → 上一版必败
- 早前"hit0=MAIN先触发"是误读: lr=0x1edd90 是 restore 期调用(写在 GOT 写之前, 真机无害)

## 修复: rec[0x52]=2 (NRT槽链接串idx2=触发串, 与MAIN共用)
- Select 恢复: NRT=1, 路径=触发串(restore 在名字尾注入区改了几个字节, "sleep 40;reboot;" 完整保留,
  尾部垃圾命令无害)
- PRM4 标志比较: NRT 1=1 匹配 → 不覆盖路径; 只读 1≠0 仍保证 Update(w28/只读双门皆可)
- ConvW 槽循环(SUB→THM→**NRT**→MAIN→WAV, convw.c:657-700 在 ri[0]==4&&0x71c==1 分支):
  写槽后第一笔 strnlen 实参 = **完整触发串** → system → sleep40 → reboot
- test_v6.py 实测: 事件序=[restore×2 → CreateArray×2 → strnlen(触发串)@lr=0x1f2654] ✓ 无崩溃
- verify2 全链: GOT 槽=system ✓ + system arg=完整串 ✓

## v6 卡状态(已写卡, sha256 0551a58b…)
- DATABASE.BIN: v6(=v5+0x52:2), R=15187/slot=108401, 触发文件不变(35B)
- C0062.MP4 attr=0x21(只读, 0xdf270 只读失配门)
- MEDIAPRO.XML: M5 伪造版(过门已实证)
- 判定: 插卡 ≤4 分钟内相机自动重启=全链通; 不重启拔卡看 DB 变化分层诊断(README v7 §4 判定树)


---
# v9 glm-5.3 审查B终审(2026-11-11 下午) — P1-P4 全 ✅

## 核对结论(产物在 work/review/)
- P1 ✅: E2 复跑通过。修正①"CreateArray×2"=hook 双派发伪影(真实 1 次); 修正② E2 入口是
  RepairM4Inconsistencies(0xd8694) 而非 PRM4, 但 Update→ConvW 之后两入口共用, 排序证据成立
- P2 ✅: 0x1f2650 bl strnlen@plt 是 sub_1f25f0 第一个 PLT 调用(x0=路径,x1=0x106);
  ConvW 槽循环门 0x210434/46c/4a4/4dc, NRT 调用点 0x2104cc(x1=x20+0x1d8) — v6 标志下首槽=NRT ✓
- P3 ✅: NRT 1=1 时跳过路径重写(0xdf138 cbnz→0xdf254); restore 注入在 Select 内(0x1edc34-0x1ee21c),
  NRT 串仅 @47-50 四字节被改("ho 0"→"0062"), "C0062;sleep 40;reboot;"(@23-44)完好, 58 处 NUL 终结 ✓
- P4 ✅: 静态全程走通 v6 状态: 编号 62=62 → 五标志全匹配(除只读) → 只读门 0xdf270 b.ne →
  a2=0 → 0xdf2dc(只读回写@0xdf304-310) → GetRemain=max(0,60032-used)≫0 → Update@0xdf4d4 ✓
- P5 风险表: ①真机 delta(中,决定性) ②exFAT只读位透传(中低,失败=永久静默) ③枚举序(低) ④GetRemain(很低)
  ⑦良性确认: CreateArray 实写=Select 变换后 32B, [0:9]=0x41+system指针保留, 搜索必miss→必发生;
  邻槽 0x42d4b8/c0/c8 落垃圾但不在写→strnlen 窗口调用集; Update出错→加载失败标志, 单记录DB无后续多余 system
- 概率: 到达"触发串=strnlen实参" ≈70-80%; 完整成功 ≈25-55%(中心50%, 取决于真机delta)
- 审查建议的"THM 失配第二保险"经主会话分析否决: THM 槽在槽循环中先于 NRT, PRM4 补的 THM 路径
  会抢先成为写后第一笔 strnlen 实参, 重演 v5 必败缺陷。只读位仍是唯一稳妥失配门。

---

# v10 多模型链路审查(2026-11-11 下午) — grok/deepseek 交叉 + 断点证伪

## 审查结果
- **grok-4.7**: 提出 H5 结构性断点主张("Update 的 onmem 门 bit0=0 → 0x21130c 就地分支 → 无 ConvW → 链死"),
  概率估 <1%。**已被证伪**(下)。
- **deepseek-v4.1-flash**(独立复跑): H1/H5/H7/H8 ✅; 静态找到汇流指令 **0x211460/0x211468 `b 0x2111a0`** →
  0x2111b8 bl ConvW——0x21130c 是预处理变体不是绕过; P(H8 被调)~40%(区间30-55), P(完整)~20%(区间12-30)。
- 主会话动态探针(test_flow.py): 门字节=0(真机对 DB 恢复记录的真实状态)时序列=
  门cbz→0x21130c→ConvW调用→CreateArray→strnlen@plt ✓✓; IssueUniqueId 全程 0 次调用
  (推翻 grok"仅 IssueUniqueId 置位且 PRM4 不调→必死"的前提); 门内字节来源=ONMEM 区(harness 全零,无预置)。
- gpt-6.1-sol/gpt-6-astra: 多次尝试均被 cyber_policy 拦截(未参与); kimi: 额度耗尽(未参与); glm-5.3 见 v9。

## 新修正(有效)
1. **NRT 串片段号注入**(deepseek 发现, flagdump 复核): Select 恢复 NRT 路径时在 [len-11..len-8] 写入
   片段号——实测 NRT 串= "A:/…C0062;sleep 40;reboot;**ec0062062**.MP4"("echo 0062"被改写)。
   `sleep 40;reboot` 在注入点之前 ✓ 诊断信号不受影响; **未来完整载荷不得依赖串尾**(注入点=距尾 11-8 字节)。
2. deepseek H6 池映射疑问(pool 是否映射满 count×R)已由插入1 真机先例回答: 相机曾把 DB 扩写落盘到
   1.76GB(=池跨度地址实际可写), 且 v1 大 count×R 的 DB 被真机 Load 接受并处理。
3. grok 有效遗留: H2 目录项顺序为低概率风险(名字排序安全+创建序在后的双重保障, 但非保证);
   H4 只读位透传无真机观测(维持 v9 风险#2); delta/真机 libc 未测(维持 v9 风险#1)。

## 概率综合(三源)
- 链到"触发串成为 strnlen 实参": glm 70-80% / deepseek 30-55%(其折扣含已被插入1实证排除的池映射项)
  → 取 **50-75%**
- 完整 system 执行: = 上项 × 真机 delta 命中(0.4-0.8) × sh/sleep/reboot 可用(~0.9) → **20-50%**

## 状态
v6 卡不变(诊断载荷与注入点兼容), 等真机测试。新增脚本: test_flow.py(门→分支→ConvW 顺序探针)。

---

# v11 WBI 分区调查(2026-11-11 傍晚) — 线索关闭

## 确认的事实
- **nflasha5 = WBI 分区**(93,401,152B): 头部 magic "WBI2", 版本 0x4c9, 计数 9, 数据区 0x58bfe00
  (头大小 0x200; 内核侧有配套驱动 AL_EMMC_BLK_XC/dump_wbi_dev, 写入器符号
  wbi_set_header/wbi_send_sections/wbi_send_section_{compress,nocompress})
- 内容 = 分节混合: 0x200 后直接是未压缩 AArch64 代码; 中段高熵(7.9+, 压缩节)
- 含启动链/加载器痕迹: "libmpr"×1 "appFw"×1 "im.elf"×3 "libIMDB"×1 "/usr/bin"×3
  (im.elf 串附近是 loader 路径/节名结构)

## 否定证据(为何不能用来消 delta)
1. **libmpr rodata 调用串不在**: "XAVC-M4@2.40.00"/"MEDIAPRO"/"ProvisionalRepairM4" 零命中
   → 媒体库主体不在未压缩区; 若在压缩节内需先逆内核的节格式+压缩算法(重工程)
2. **无完整用户态内存**: 全文件 0x55/0x56/0x7f 高位 u64 仅 557 个且随机散布(无 link_map/GOT
   式密集指针表) → 没有可直接读基址的结构
3. **容量否定**: 89MB 装不下媒体进程(池 1.65GB+); 即便相机走 WBI 快速恢复, 媒体进程也必须
   重启 → 插卡时刻的内存布局仍是每启动重新决定, WBI 不会冻结我们关心的布局

## 结论
WBI(固件包内这份)是启动链/早期状态快照, 不是媒体进程 RAM 影像; 无法从中提取真机
libmpr/pool/libc 布局。delta 不确定性维持, 对策不变: 首测按判定树观察, 若挂死/无反应且
重复同形态 → 真机 delta 系统性偏离 QEMU → 再议(真机布局探测或第二几何卡)。

---

# v12 M5 WBI 解码深入（2026-11-11 傍晚）— 格式已定界，压缩算法未解

## 已确认（只读静态）
- `nflasha5` = `WBI2`，1225 个 section；section 表 `512+r_data_size(0x58bfe00)=0x58c0000`，
  每项 0x40B（addr/rlen/cksum=0xf0f0f0f/flag=0/olen/virt/meta_cksum）；1225 项元数据校验全过；
  Σrlen 按 512B 对齐 = r_data_size；Σolen = o_data_size(0x12c22000=314,572,800B)；
  header flags=9、resume_vector=0x2007e8b68、dVersion=0x20060224。
- **WBI 是内存快照容器，不是"装不下"**：文件 93MB，声明解压后 315MB，物理跨度 ~768MB。
  先前"89MB 装不下媒体进程所以无关"的判断**撤回**——那是按未压缩文件大小估的，错误。
- M5 内核含 WBI 设备驱动与写入端：`wbi_setup/wbi_set_header/wbi_send_data_in_sectors/
  wbi_send_section_{compress,nocompress}/wbi_send_sections`、`WBI_LZ77_MAX_SLEN`、
  `WBI: rewrite header for compressed image!`、`cannot deflate(...)`。
  `wbi_setup@0x96d2c` 分配 0xcc0 工作缓冲、sector=0x200。

## 修正（我此前的错误推断）
- 内核里的 `zlib_deflate/zlib_deflateInit2/crypto_comp_compress/deflate-generic/deflate-scomp`
  是 **Linux 标准 crypto API scomp**（stock 内核），不能直接推定为 WBI 的算法。
  真正 WBI 专有串只有 `wbi_*` 与 `WBI_LZ77_MAX_SLEN`。
- `0x990bc` 处的 `[x0+0x48]` 函数指针是**写设备**回调（配 "cannot write" 日志），不是压缩器。

## 解码尝试结果（全部失败）
对 sec0..sec7 逐一尝试：zlib(15)/raw-deflate(-15)/LZ4 block/zstd/bz2/lzma、
逐 512B 分块贪心解码、手写 LZ4 block 解码器 → **无一节能解出等于 olen 的长度**。
sec1 呈 17 字节周期 token 外观（`f0 01`×8 + `ff`），但不符合标准 LZ4 token 语义。
→ 结论：**WBI flags=9 的 section 载荷是 Sony 私有的 LZ77/分块封装，标准库解不出；
   未定位到编码器实体前无法还原。**

## 战略含义（比解码本身更重要）
若真机**开机从 WBI 恢复**（而非完整冷启动），则 ASLR 布局被快照冻结 →
"失败就重启重抽"的策略**不成立**（每次开机都是同一布局）。
QEMU 样本的 `cold-boot-profile.json` 明写 `wbi_restore: false`，
所以 12 份样本**恰恰不代表 WBI 恢复启动**的布局。
另：固件包里的 nflasha5 是出厂/首次启动态，即使解开也不等于该机当前状态。

→ 下一步真正有判别力的是**实测**：连续完整开关机 + 插卡的失败形态是否每次都相同。
   同形态 = 布局被冻结（需换思路）；不同形态 = 抽样有效（继续重试）。

## v13 载荷调整（2026-11-11 晚）
- 移除 `reboot`：判定改为纯写盘信号（卡根 `P` 文件 = 全链成功），避免"自动重启"与崩溃混淆。
- 当前载荷（97B）：
  `C0062;d=$(awk '$3~/exf/{print $3;exit}' /proc/mounts);cp /proc/$PPID/maps $d/P;sync;echo 0062.MP4`
- DB sha256 `fee5e7182f67458219ea29c17f13f114b5a902aa3723862187b8b37cd73ec5b7`；
  verify2 全链通过；卡上载荷与工程内一致；C0062.MP4 attr=0x21 已确认。

---

# v14 旧卡退役 + THM 失配门（2026-11-11 深夜）

## busybox applet 实测（固件 rootfs `/bb/bin/busybox`）
有: sed cut grep cp sync cat dd ls echo mkdir mount readlink realpath sort test touch uniq wc xargs stat
**无: awk head printf tac tee tr which find**
→ **v8(awk 版载荷)即使全链命中, P 也必不出现**(第一段 `d=$(awk…)` 即死)。
v9 起载荷改 `grep -m1 exf|cut -d' ' -f3` + 双路径兜底($d/P 与 ./P), 118B:
`C0062;d=$(grep -m1 exf /proc/mounts|cut -d' ' -f3);cp /proc/$PPID/maps $d/P;cp /proc/$PPID/maps ./P;sync;echo 0062.MP4`

## 旧卡(512G)最后一轮结果与退役
- 用户在相机内格式化(本意机内)→ 卡被重写单分区+C0064; 重建双分区写回 v9(DB 92972b2b…)。
- v9 插卡: 相机短暂"初始化"后正常加载; 取证: 无 P、DB 逐字节未变。
  (此前"DB mtime 19:30 是相机写的"系误报——实为我 cp 上卡时间, 已撤回。)
- 相机重写了 MEDIAPRO.XML: systemId=`7CB8DAFFFE69FF2A`, mediaId=`7D568A79551306F2FF2A`+`7CB8DAFFFE69`;
  同机 11-10 曾写 `A0CC2BFFFE3EC99F` → **systemId 非稳定机器身份**(疑双 MAC/每次初始化重取);
  同一物理卡 mediaId 前后不同 → 伪造 XML 身份域与卡不符只触发"重新识别媒体"(那次初始化闪), **仍过门**(插入H 实证)。
- C0062M01.XML 全零、C0062.MP4 前 35 簇(4.375MB, 簇对齐)清零; 目录项/大小/mtime/只读位未变。
  成因(相机写 vs 闪存丢块)未判别。
- **旧卡链路不可信**: 容量横跳(513GB↔0)、device offline、枚举 CRC、尾部 LBA "Incompatible medium"、
  e2fsck 空闲块计数异常、同区读间隔数分钟 I/O error↔成功互现。**该卡所有阴性结论作废**(P 可能写了被丢)。
  已换新卡(256G 全新, /dev/sdd)。
- "DB 未变"证明力修正: Unload 不 Flush → Update 即便跑了脏区也可能随关机丢失; 唯一可信信号仍是 P。

## 方案 B'(THM 失配门)— PRM4 比较循环反编译定论
每记录 5 槽(MAIN/NRT/THM/SUB/WAV)比较, 扫描侧=FindM4Object(v36[0x60/0x70/0x80/0x90/0xa0]),
记录侧=Select recordInfo(v38[0/0x107/0x20e/0x315/0x41c], 路径+1, 0x105B):
- 扫描有&记录无 → 记录置1+snprintf 构路径("%s%04d%s.%s"=目录+片段号+槽后缀+扩展名) ← **v5 死因**
- 扫描无&记录有 → 记录清0+清路径, v65(w28)置位
- 两路同达 Update: ①只读位 v74!=v36[0x5c] ②任意槽失配 v65→0xdf2d8→0xdf2dc;
  0xdf2dc: *a4=1→GetRemain→sidb::Update→ConvW(①CreateBinary@HINT ②CreateArray@HINT+1=武器写
  ③sub_1f25f0 首笔 strnlen)。a2=1(RepairM4Inconsistencies)才走 Delete。
- **Update 触发不依赖只读位透传; 文件存在性失配同样直达** — 与 v1 轮 Register 同类(文件驱动, 真机已证可靠)。

B' 实现: `rec[0x54]=2`(THM→串idx2, 与 MAIN/NRT 同串) + 卡上不放 `THMBNL/C0062T01.JPG`
→ 扫描 THM=0 vs 记录 THM=1 → 失配 → PRM4 清记录 THM → Update
→ ConvW: SUB(0)→THM(已清,跳)→**NRT=触发串=首笔 strnlen** → 武器照常先行。

状态: build_card.py 已加一行; DB v10 sha256 `9df6592767fcf1c2d58f5b3453acdd801f7350949195a3776ec86970e6231f6d`;
flagdump ✓(THM ri[0x2de]=1 新置位, 其余全对); **verify2 ✗ GEOMETRY(未解阻塞)**:
加第三个活动槽后几何检查失败, 疑 ConvW 创建序变化(槽串 create 抢占 HINT+1 或数组不再落 HINT+1)
→ 下一步 trace 各 create 落点, 按新序重算 SLOT 使数组 data[1..8] 仍中 strnlen@got(不必放弃门)。

## 下一步
1. 修 verify2: 3 活动槽下 trace ConvW create 序 → 重算 SLOT。
2. 全绿后写新卡(单分区 exFAT A7C2CAM 即可, 载荷纯写盘不依赖 p2); 判定树不变(P 文件)。
3. 新卡写入后读回×2+重枚举后再读(首测兼验存储可信度)。

---

# v15 结论：SIDB 池外写在真机不成立（2026-11-12 深夜，链路关闭）

## 决定性证据（256G 新卡 + M5 两轮探测）
1. PROBE1(空DB+25片段, R=4MB+1, HINT=300, count=424): M5 Register 跑通, flush 落盘 4GB;
   其中"密集残影"经比对证实大部分=**闪存回收簇的陈旧数据**(旧1.65GB DB+MP4拷贝的残影,
   ILCE-7M5 偏移与旧文件逐位一致), 仅槽位读回区为真。
2. PROBE3 轮(误插 A7C2→媒体重建→原生基线)后重插 M5:
   M5 保留伪造几何, **只登记脚手架 4 槽(3-6)**, flush 文件 29.4MB≈0x10000+7×R:
   **记录逐字节落盘、槽间全零** → flush 只写 DB 内容, 不回读邻域内存。
3. v10 轮武器 32B 出现在**文件逻辑偏移** 0x622154af(=池映射内) → 数组记录写落在 DB 文件自身,
   从未逃逸出池映射 → strnlen@got 从未被写 → "无P+相机健康"完全自洽。

## 机制修正
- 池 = 文件映射, 逻辑跨度按需物化; 记录写 = 文件内写。
- 全跨度 flush 会把池 VA 复用的旧映射页泄出(v10 的 ILCE-7M5×160/0xffff指针簇=真旧会话残页),
  这是**只读信息泄露**, 不构成写原语。
- QEMU/unicorn 中池为小 RAM 分配 → 偏移逃逸成立 → verify2 全链通过是**仿真环境产物**。

## 关闭判定
- 六轮真机(v1/v3/v5/v6/v8/v9/v10)+两轮探测的行为全部由"文件内写+按需物化+旧页泄露"解释,
  无需"逃逸写"假设; 逃逸写在真机无任何正面证据。
- **SIDB→GOT→system 链在真机 ILCE-7M5 (35020_04.2026041302) 上不可行, 该路线关闭。**
- 副产物: THM 失配门(真机确认)、Register 触发(真机确认)、伪造几何保持(真机确认)、
  全跨度 flush 的旧页泄露(信息泄露级)——均已记录, 供后续任何 M5 研究复用。

## 存档
- DATABASE.NATIVE2.BIN / MEDIAPRO.NATIVE2.XML: A7C2 重建的原生基线(意外获得)。
- latest-input/C0001.MP4: A7C2 录制的 HEVC 4K 片段(参考样本)。
- 探测卡现状态: M5 处理过的 PROBE3(29.4MB, 4 脚手架槽)。

---

# v15.1 修正：v15 关闭结论被四模型对抗审查一致推翻（2026-11-12）

四路独立审查(glm-5.3/deepseek-v4.1/gpt-6.1-sol/grok-4.7, 产物 work/review-v15/)一致判定：
**F(文件映射内写)与 E(越界写+flush读回/pwrite)在现有观测下无法区分, 关闭结论过早。**

## 审查核收(主会话已复核全部数学)
1. 文件内容对 F/E **对称**: 32B 出现在逻辑偏移只证明地址算术, 不证明 store 落在文件映射。
2. 尺寸修正: v10 落盘=高水位 108,402 槽(≠count×R 108,416, 差 167,152B);
   PROBE1 落盘 4.29GB=**1023 槽**(25片段×~41记录), 远超 count=424 → **槽分配器不检查 count**;
   PROBE-final 29,442,048 = 0x10000+7R 向上取整到簇。三轮均"物化到最高已分配槽"。
3. 观测1 的 ±0x200 邻居与载荷**同 4KiB 页**(页内偏移 0x4af) — "邻簇残影"表述错误;
   13 字节清零 vs 观测4 逐字节精确在单一 F 下互斥, E(他写者覆盖)自然。
4. 观测2(同卡同字节, 挂死vs无事)是 E 的签名证据; v3(0x622154B5)与 v10(0x622154A3)
   瞄准同一绝对偏移=QEMU 库窗内 4.2MB — 挂死正是"布局略偏命中库区随机页"的 E 预测。
5. **静默 E 变体**(野写发生+落盘走 pwrite 记录缓冲)与全部观测自洽 → 即便文件图像干净,
   越界面仍在; glm 的"按需增长 RAM 池"混合变体同样未被触及。
6. PROBE1"密集"唯一口径=99%页≥6非零字节(0.15%密度), 既可是稀疏元数据也可是内存像;
   同偏移重复(陈旧簇 vs 陈旧VA页)预测相同, 无判别力。

## 状态
- v15 结论**撤回为"未决"**; 研究线重开。
- 判别实验(v16, 合并四家设计): FILL簇纹+多槽金丝雀(10MB内/外对照)+CLIP哈希对照+THM门触发;
  库窗瞄准留作后续行为统计轮。共享分支(高槽=载荷+邻居FILL或零)仍不能结案, 已知并接受。

## v21 (2026-11-12): SIDB 最终关闭 + 全攻击面扫描

### SIDB 链正式关闭

**DEAD BEEF 落盘核查**: MAGIC 精确落位 0x8F1B4B0 → 页是文件支持的池页。
**指针密度扫描**: 整个写入区域 0-1 个指针/64KB → 不是 GOT 镜像。
**崩溃带真相**: 0x8B00000 处发现 R=0x2779 旧 DB MAGIC → 崩溃带是之前实验的旧池残留，不是库。
**池扩张证明**: hint=16000→144.8MiB, hint=22111→200MiB, hint=55284→500MiB — 池总能扩到覆盖写入。
**PROBE1 回顾**: 池曾扩到 4.29GiB > 写入原语上限 4GB → 写入永远在池内。

**结论**: 池是自包含的文件映射。写入原语(32字节任意偏移)永远落在池自己的页上。池内无
库映射、无函数指针、无可执行目标。SIDB→GOT→system 链在物理上不可能。

### 池内间接路径全部关闭

| 路径 | 死因 |
|---|---|
| 槽引用越界(REFHACK) | Load 时范围检查 → DB 重建 |
| 槽引用类型混淆(TYPECONF) | Load 时类型检查 → DB 重建 |
| 跨槽写邻记录头 | 需 R≤43 使 DB 无效 |
| 池头覆写(R/count/hint) | 地址 ≥ pool+0x10000 够不到 |
| Flush 长度放大 | 0x4000 块限制 + 1MiB 上限 |
| 路径注入 | 引擎不用池字符串构造文件操作路径 |
| TOCTOU | 路径在写入前已缓存到局部变量 |

### 新攻击面扫描结果

**libInfraAvbbc.so** (子代理): 非 MP4 解析器（是命令框架）。
- F-01: 16位/32位累加器不一致 → 堆越界 (潜伏，0调用点)
- F-02: 32位回绕 → /dev/mem 直写 (潜伏，0调用点)

**libmintx.so UPnP** (子代理): ★ 发现真漏洞 F-MINTX-1
- upnpSoapServer::HandleRequest @0x1684f4 off-by-one 堆越界写
- M-POST + User-Agent ns=1.51 触发，无认证，单包，WiFi 可达
- 可靠 root 进程 DoS；RCE 需额外原语

**MP4/XML 全子面闭合**: MEDIAPRO.XML(strcat 内容固定)、NRT(std::string)、
stsz/tables(已有审计覆盖)、参数集(modulo保护)

**MP4 box 解析已覆盖**: mp4-tables 审计已指令级验证 avcC/hvcC/stsd/stco/stsz 安全。

### 运行中的子代理
- libInfraRemote.so ScalarWebAPI 审计
- 缩略图生成路径审计 (MprIf::ParseStillImage 等)

## v21.1: SIDB 池封闭性三路对抗审查仲裁

### 审查方
- glm-5.3: "过度概括" — 全称命题未证明, 条件命题~90%成立
- grok-4.7: "文件预言机循环" — 测试点成立但推广无据, 指出6个缺口
- deepseek: (运行中)

### 主会话反驳/验证

1. **符号扩展 (两方都质疑)**: ✅ 反汇编确认为零扩展
   `mul w0` 写32位寄存器自动清零高位 → `add x0` 使用零扩展值 → 不可能负偏移

2. **Read-before-write (主会话新发现)**: 
   CreateArrayBinaryRecord 在写入前先 READ 目标地址 3 次
   → 地址未映射时 READ 先崩 → 结构上不可能"静默越界写"
   → 写入必须落在已映射页上

3. **PROBE1 精确值**: pool=0xFFC103FF (3.996 GiB), 距2³²差3.94MiB
   窗口顶部缺口 ≈ 4 MiB (非64KB) — 理论存在但需 read-before-write 保护

4. **小池+大偏移**: 写入偏移=(hint+N)×R, 池顶=(hint+M)×R
   N=M=1 (同一个slot) → 结构上耦合 → 攻击者无法解耦

### 修正后的最终结论

❌ ~~"SIDB 写入永远在池内，不可能覆盖 GOT"~~ (全称, 过度概括)

✅ "SIDB 写入原语受 read-before-write 结构保护：
   - 零扩展确认 → 只能写在池上方 [pool+0x1000C, pool+4GB+0x2B]
   - 先读后写 → 目标必须已映射 → 池要么已覆盖(写入落池内)要么READ先崩
   - 所有已测试偏移(DEAD BEEF/MAGIC×4)都落盘 → 无反例
   - 理论逃逸窗口: 非池映射恰好在 pool+offset 处 (~4MB 顶部缺口)
   - 实际概率: 极低 (库在池上方, mmap 不重叠, 池自动扩展)
   
   GOT 覆写: 未实现, 未证明不可能, 但无已知可达路径"

## v21.2: Deepseek 对抗审查 + 最终仲裁

### Deepseek 6 角度攻击结果
1. flush 语义: 部分成立但 DEAD BEEF 同偏移落盘排除了序列化模型
2. MAP_FIXED 抢 VA: 不成立 (Linux 动态链接器不会覆盖已有映射)
3. 4.29GiB 单位: 最强攻击 — 可能是 4 GiB+12B 同义反复
4. 32位回绕: 边界计算有误但不影响结论 (已排除 sxtw)
5. 多池/悬垂: 理论存在但需特定时序 (未观察到)
6. FAT32 扩张失败: 未触发 (测试卡是 exFAT)

### 主会话反驳 (反汇编级)
- pwrite 假设: ✗ 排除 — 全路径是 str/ldrb (内存操作), 0 次文件 I/O
- 符号扩展: ✗ 排除 — mul w0 零扩展到 x0
- read-before-write: ✓ 确认 — ldrb 在 str 之前, 未映射先崩

### 最终置信度: ~95% (从此前 ~70% 提升)
提升来源: 零扩展确认 + read-before-write 结构 + pwrite 排除
剩余 5%: 多池悬垂基址 + FAT32 扩张失败 + 顶部 4MiB 缺口

# v22 (2026-11-18): MP4 环形缓冲分配机制破解 + 48MB 实验重解读

## 结论
1. **RingBuffer 分配点确认**: 播放路径的 2MB 环形缓冲是普通 `operator new[](0x200000)` (libmpr.so 0x15b0c8, 辅助函数 0x15b07c, 被播放主流程调 6 次) → glibc malloc(2MB) → **mmap 独立映射** (2MB > 128KB threshold; 若运行时 threshold 被抬高则走 brk 主堆)。
2. **排除 DMM/共享内存**: DmmMemInfo::AllocDmmMemory 在 libmpr 内 0 调用者 (编解码 carveout 子系统); 0x15d3a4 的三层虚函数代理 (0x31b850) 是编辑/写入路径 (伴随 Fsys_FTruncate)。
3. **Fsys_Read 无长度上限** (libInfraFsys.so 0x35c1c): 仅 bit31 (≥2GB) 检查, 48MB 全量下发。
4. **48MB 实验重解读 — 溢出确实发生了**: entry[59] 数据起点 0x7869AC (7.9MB 处), 尾部 56.7MB 可读 → Fsys_Read(48MB) 完整执行 → **46MB 溢出写入已发生, 相机存活**。早前"短读"理论错误。
5. 待区分: (a) mmap 上方相邻映射吸收了破坏 (b) 驱动层 IOQueue 静默失败。

## 工具
- `thumb-audit/ringbuf_ladder.py` — SD 卡 C0508.MP4 原地改 entry[59], 4 级 ladder (T1 2MB 零溢出基线 / T2 +64KB / T3 4MB / T4 48MB), 计时+后续播放观察协议。

## 下一步
- 真机 ladder: T1→T2→T3→T4, 记录报错延迟 + 报错后立播其他片段是否正常
- 若 T2 起行为与 T1 有差异 → 动态确认溢出; 若 T4 后其他片段播放异常 → 进程内堆破坏确认

# v22.1 (2026-11-18): 真机 ladder 完成 — 溢出动态实证 + IO 层上限发现

## 实测 (C0508.MP4 entry[59], 每值一轮真机验证)
- 基线 8645: 完美播放 ✓
- T1 0x200000 (零溢出): 仅解码错误, 无杂音
- T2 0x210000 (+64KB): **音频杂音 + 二次播放卡住** ← 攻击者字节进入邻接活跃内存的动态实证
- T3 0x400000 (+2MB): 杂音变轻, 不卡, 功能正常
- T5 0x800000 / T4 48MB: **瞬时报错** → IO 层上限在 4~8MB 之间

## 结论
- 溢出真实且可听 (T2); 可控越界写 ≈2-4MB 落在相邻数据 arena
- 无控制流影响迹象 → RCE 未证明, 需 mmap 布局情报才能武器化
- 卡上残留 entry[59]=0x600000 (最后一帧报错, 不影响拍摄), 下次插卡时恢复 8645

## 转向
MP4 溢出线保持"已实证待武器化"状态, 转其他路径

# v23 (2026-11-18): SIDB 关闭结论被四路对抗审查推翻 + 探针卡上机

## 四路审查一致裁定 (kimi/deepseek/glm/grok, 报告在 ../sidb/work-review2/)
- **v15-v21 的"95% 关闭"作废** (新置信度: 关闭仅 25-55%)
- 推翻的支柱: 池固定 10MiB (posix_memalign 硬编码, 全库无扩张代码) / "池自包含"无代码依据 /
  read-before-write 只防未映射页, libmpr 自身(+1.53GiB, M1实测)是已映射可写目标
- GOT 可写确认 (四路独立): partial RELRO [0x41ebe0,0x429000), .got.plt 函数槽全可写, 无 BIND_NOW
- Load 对 R/recsize/w4/hint 零校验; 真实游标 = pool+0x7c44 (头对象+0x3c44, deepseek 的 0x3c44 漏看基址已纠)
- glm 实锤 flush 机制: >4MiB 区域用裸指针 pool+off 直接读回 + Fsys_Write → **infoleak 原语**
- v10 重解读: 武器落点 0x622154af 正是 delta=0x61DE8000 的精确计算值 → 真机 delta 很可能一直是对的,
  败因是 system 指针用了 QEMU 值 (真机 libc 布局不同) → 写中 GOT 但跳转无效地址 → "挂死"
- postmortem.BIN (v9轮读回) 高偏移区无 libmpr 指纹 = 旧闪存残簇, 与 10MiB 池模型自洽

## 探针卡 (DATABASE.PROBE.BIN, sha256 e02b45c115a8554c...)
- 复用 v10 真机验证过的完整链路 (插卡自动: Load → THM失配门 → Update → ConvW → CreateArrayBinary)
- 几何: R=0x3001, slot=133964, hint=133963 → 32B探针写落 libmpr+0x42cb58 (4个冷GOT槽, 修复链不调用)
- dump 窗口 [0x62214b4c, 0x62217b4d) 盖 strnlen@got → flush 把 .got.plt 指针写回卡上文件
- 读回判据: 指针模式 (lazy 桽=libmpr基址+PLT桩 / strnlen@got=已解析libc真地址) → 全部武器参数可算
- 卡布局: PRIVATE/DATABASE/DATABASE.BIN + M4ROOT/MEDIAPRO.XML(M5版) + CLIP/C0062.MP4+M01.XML
- 卡上原 C0508.MP4 已备份 latest-input/ 后清卡

## 待办
- 上机插卡 → 读回分析 [0x62214b4c,+R) → 算真机 delta + libc base + system
- 第二轮: 精确武器卡 (真机参数) → strnlen@got=system → P 文件 = root 实证

# v23.1 (2026-11-18 深夜): 探针 v1 真机死机 → v2 剧毒作废 → v3 上卡

## 探针 v1 真机结果
- 插卡即死机重启 (无持久损坏, 相机自愈) — **写原语真机触发确认**
- 死因: binary 40B @ libmpr+0x429b57 覆盖 6 个 GOT 槽 (CheckRecStartInParam/GetVideoInfoWriteList/
  KlvConverter/ImageCrop/IntegRecordStillInit/CueUpInfoWrite/audioDbgPrint) — 其中有亚秒级活跃调用者
- DATABASE.BIN 保持 10MiB → flush 未及运行 → 无泄露
- 结论: delta 大概率正确 (写精确落在计算位置的行为特征)

## 探针 v2 (R=0x3ff C2 几何) — 构造完成但发现剧毒, 作废
- bin 区 0x42adf0 = sidb::FlushInfo Deque_iterator (GLM 点名致死槽: flush 用该 deque!)
- arr 区 Codec::EncThm (插卡自动缩略图生成路径!)
- 未上机

## 探针 v3 (上卡: DATABASE.PROBE3.BIN sha256 8f0dd49830538f88...)
- 几何: R=0x113(275), binary idx=5986457 → libmpr+0x42ac67 (冷段: memory::init/getopt_long/VpgManager),
  array idx=5986497 → libmpr+0x42d75f (冷段: __cxa_pure_virtual/__read_chk/RateCheck/capidtbl::Resume)
- **位图跳位** (新能力): bits[idx+1..idx_arr-1] 置位 → binary/array 槽独立定位 (不再受 HINT+1 约束)
- 热集 = 修复链 BFS(122) + 递归下降(110) + 扩充致死名单 (flush族/Fsys/锁/排序/编解码状态机/缩略图/播放状态机)
- 暴露窗口模型 (GLM): flush 在 ReConstructFixContent+0x5b8 修复收尾即运行 — 只需活过 ConvW 尾部
- 泄露量: 2×16KiB flush 块 = 1024 GOT 槽 → lazy 桩反算 libmpr 基址 + 已解析槽 = libc 基址

## GLM 逆向贡献 (report-glm-weapon.md)
- Flush 真入口 0x2213e0 (0x22148c 是函数中段); 脏区=16KiB 块, 区号=(idx×R)>>14+4
- 修复流程自身收尾调 Flush → 插卡必然 flush (v10 文件增长的一致解释)
- 1MiB 上限不存在; 两种模式都从 pool+off 越界读回 → 泄露不依赖大节点数

## Kimi 武器推演贡献 (report-kimi-weapon.md)
- **载荷 bug 修正**: /proc/mounts 挂载点=字段2 (v10 的 cut -f3 取到 fstype!) →
  正确载荷: d=$(grep -m1 exf /proc/mounts|cut -d' ' -f2)
- system()==0 最稳 (末尾 echo 收尾); posix_spawn+waitpid 同步 → P 先于任何后续崩溃落盘
- gp_db 重定向有 SetFlushArea 重读新池+伪头硬门 — 不如直接 GOT 链
- strstr 备选 GOT (重复执行风险); 跨 boot 需同时重测 delta+libc

## Deepseek 数据攻击面 (report-deepseek-weapon.md)
- gp_db 96 消费者 > gp_onmem/g_dbStatus > MoviePlayer::s_callback > sp_execRecMovie > dmac::mp_dmac2 > g_dbFilePath
- 写原语每次调用重读 gp_db (重定向机制成立); 奇数 R 下 idx↔目标双射

# v23.2 (2026-11-18 深夜续): v3 死机真相 + v4 根本性重设计

## 探针 v3 真机结果
- 又死机, DATABASE.BIN 仍 10MiB (flush 未及运行)
- **死因定位: ioctl** — v3 binary 写区含 ioctl@got (我的致死名单漏了它)
  SD 卡 I/O 自身每毫秒走 ioctl → 写完即死。教训: .got.plt 在活系统上几乎全热。

## 探针 v4 — 零 GOT 写设计 (上卡: DATABASE.PROBE4.BIN sha256 c6c26b8363e9f126...)
- 双写全部落在 mpr::dbg::g_cmd_tab [0x42db58, 0x42F358) 调试命令表**尾部** (6144B 表的最后几个条目)
  生产环境永不执行的调试命令 → 无 GOT 彩票
- 几何: R=0xa7(167), binary idx=9858045 → libmpr+0x42f217, array idx=9858046 → +0x42f2be (连续槽无跳位)
- **泄露机制**: 写点的 16KiB flush 块 = [0x42C000,0x430000) 覆盖 .got.plt 尾部 7KB
  = 已解析 libc 指针 + lazy 桩 → 一次落盘同时得 libmpr 基址 + libc 基址
- 剩余风险: 仅字符串槽写 (预期 SearchStringRecord 命中 idx2 不发生)

## QEMU 仿真线启动
- prepared/ 资产已从 dev.tar 重建 (root.cpio 曾被清理丢失)
- 最小启动只有内核+busybox — 全栈需 a7m5_batch.py 的模块/DTB/payload 体系
- appfw-v48-media 研究目录证实相机应用栈 (appFw+媒体序列) 曾在 QEMU 完整运行
- 下一步: 重建全栈启动器 + A7M5_SD_IMAGE 挂探针卡 → 观测 SIDB 流程/死点/flush

# v23.3 (2026-11-18): QEMU 仿真线调查 — 继承性阻塞确认

## 发现前人完整实验库 runtime/research/sd-sidb-validation/ (11月10-11日)
- **DB-NOTES.md**: 前人已指令级验证另一个武器变体!
  - R=0x6220548b (=delta+0x41d48b 整偏移), idx=1 (位图只留 bit1 空闲), 单字符串记录
  - 32B 内容 = A×21+"****"+A+2f+system低5B → 写到 strnlen@got-27 起, content[32]=强制NUL
    → **6字节部分覆盖成完整指针** (unicorn 自检: 写后 u64@S=0x00007ff7652598 ✓)
  - Select→sub_1f25f0→Search→Create 全链原指令验证通过 (含 clip号注入掩码 "****" 的换算)
- build-two-partition-sd.py: 双分区 SD 构建器 (FAT32+ext2, 带完整 receipt)
- sd-ap-observe.so: AP 侧 Fsys 观测预载; sd-fsys-probe: 直连 Fsys 探针

## QEMU SD 线的继承性阻塞
- ap-two-partition-rce.log: 17 个模块全加载成功后, sd-fsys-probe **串口超时挂起**
- 原因: 相机 SD 栈 = 专有 mmc_drv.ko (Sony 寄存器接口), QEMU 通用 sdhci 模拟不完全兼容
- 前人已在逆向 mmc_hw_set_clk_freq (mmc-*.txt) 但未完成 → AP+SD 全链在 QEMU 未通

## QEMU 其他发现
- INIT 里 echo 0 > randomize_va_space → **QEMU 关闭 ASLR** (M1 delta 恒定的原因; 真机未知)
- 应用栈启动 = a7m5_ui_accept.py 的完整序列 (17 insmod + IMDB 替换 + bootin.elf target=qemu)
- prepared/ 已重建 (root.cpio 曾被清理, 从 dev.tar 重新生成)

## 状态
- v4 探针卡就绪等真机 (相机暂不在身边)
- QEMU 线阻塞在 Sony SD 驱动模拟 — 需逆向 mmc_drv.ko 的寄存器接口 vs QEMU sdhci 差异 (大工程)
- 替代: v4 真机读回若成功 → 直接出全部武器参数 (v5 双块设计已备: g_cmd_tab尾+history_buf尾)

# v23.4 (2026-11-18 晚): v5 双块探针卡 + QEMU SD 攻坚启动

## v5 卡 (上卡: DATABASE.PROBE5.BIN sha256 728ec2c7f8bb1e1e)
- v4 的超集: binary→g_cmd_tab 尾 (块=[0x42C000,0x430000) 泄 .got.plt 尾=双基址)
  + array→dbgcmd::history_buf 尾 (块=[0x504000,0x508000) 泄 gp_db[1]=pool 基址!)
- 几何: R=0xa1(161), bin_idx=10225426, arr_idx=10230924 (位图跳 5497 位)
- 相机回来直接插 v5 (v4 被取代)
- 泄露齐全后武器参数 = 前人已指令级验证的 6 字节部分覆盖变体 (DB-NOTES.md)

## QEMU SD 攻坚 (双子代理并行)
- deepseek 主攻: 复现挂起→QEMU_SONY_ 钩子→mmc_drv 逆向→修复→验收 (报告 report-sd-bringup.md)
- glm 侦察: QEMU 补丁能力/DTB 差异/备选路径 (报告 report-sd-recon.md)

# v23.5 (2026-11-18 深夜): QEMU SD 线三层突破 (双子代理+主会话接力)

## 突破链
1. deepseek: QEMU 补丁早已含完整 SD 模型 (sdhci+vendor-ready+ADMA别名); 前人卡点=模块加载顺序错
   (devno 在 /kmod 且漏 osal_utm; backup.ko 缺 Backup.bin → 用虚拟 a7m5_backup_memory.ko 替代)
2. 主会话: 修正加载序列后 mmc_drv ✓ /dev/mmca|b|c-char ✓ Fsys_Init ✓ Fsys_Mount 执行不再挂起
   (返回 0x80007002, 0 条 sdhci 命令 = 硬件未被发现)
3. glm: 卡点收敛在 mcmn_mcmd_init rc=1 (硬件 init 早期退出); 0xf1000000 别名曾被加(222d209)又撤(c448069)
4. 主会话: **mmc_drv 槽表实锤** — .rodata @0x3b618: "mmc_s0"=0xf1000000 (子库至 0xf13c0000);
   0xf1000024=SDHCI present state (卡检测); 0xf0cd8000 在模块中 0 处引用!
   c448069 撤回依据的 UDIF 表与驱动实际行为矛盾 (撤回未实测) → 撤销撤销 (c99dddf)
5. 全量重建 QEMU 中 (补丁身份链要求重新解包)

## 下一步
- v9 = 重建后测试: 0xf1000024 有应答 → 卡检测 → CMD → 挂载 → Fsys 读 DATABASE.BIN
- 成功后: guest 里跑完整应用栈 + SD → SIDB 修复流程在 QEMU 复现 → 免真机迭代探针设计

# v23.6 (2026-11-18): QEMU SD 线进展到应用层触发点

## 已通 (v12-v13)
- 完整真机 insmod_drv2 序列 23 模块: 22 加载成功 (input/udate 硬件特定失败可跳过)
- mmc_drv/mcmn_drv/ms_drv/ioexp/dmm(DmmConfig) 全部就位, /dev/mmca|b|c-char 存在
- 0xf1000000 别名已恢复 (mmc_drv .rodata 槽表实锤), QEMU 已全量重建

## 剩余阻塞 (v13 结论)
- Fsys_Mount 仍 0x80007002, mcmn param 0x1f=0 (无媒体)
- 根因: **param 0x1f 由应用层设置** — bootin→im→appFw 的 sequence_media_start
  (v48 报告: Slot0/Slot1/Simulate ID 的 SourceField 快照机制) 经 ioctl 触发硬件探查
- sd-fsys-probe 只做 mcmn_init+Fsys_Init+Mount — 缺应用级 start 命令

## v14 计划 (SD 模块整合进 ui_accept)
1. ui_accept 流程: staging → isolate → 资源模块 → **插入 SD 模块序列** (isolate 后加载, mmc_drv 已被移走需先 mv 回来或调整 isolate 白名单) → bootin.elf
2. appFw 启动 → sequence_media_start → ioctl 探查 → 卡检测 (0xf1000024 present state) → param 0x1f>0
3. app 的 mpr::_Load → sidb::Load(DATABASE.BIN) → 修复流程 → 探针写 → flush
4. 验收: DATABASE.BIN 增长 + 16KiB 块指针转储

## 并行: 四路核查子代理 (60轮/路) 运行中
glm=触发链 / grok=v5+武器对抗 / kimi=flush+终算 / deepseek=死因模型

# v23.7 (2026-11-18): 四路核查第一波 (deepseek 全过 + grok 不可信)

## deepseek 核查 (verify-window-deepseek, 指令级)
- **v3 死因修正**: ioctl@got(0x42ac90) 未被 v3 写区覆盖 — 之前我的 ioctl 理论错误
- **窗口模型重写**: v1/v3 共 12 受损槽全部不在修复链(180符号)/_Load链(206符号)闭包 (0/12)
  → 杀手是跨线程调用 → 静态调用图选 GOT 冷槽不可用 → v5 非 GOT 设计被实证支持
- **v5 全部字节级验证通过**: g_cmd_tab 0x18B/项, 110 非零项, 40B 写落全零区(项245-247);
  消费者仅 dbg::init 开机一次 → 写后永不读; history_buf 20×0x100 环, 字符串写距 h 指针 5B 余量;
  mpr::dbg::g_cmd_tab(死表,目标) vs dbgcmd::g_cmd_tab(活表,未触及) 区分确认
- **新攻击面**: dbgcmd 调试服务线程量产机开机即启 (门字节 0x4952c8=1), msgget key 0x3b6
  — CommandParse 的 strncpy/history/!N 召回 = 独立本地 IPC 攻击面 (后续可挖)
- grok 报告不合格 (自认未跑反汇编, 结论无指令证据, A4 位图冲突论被主会话代码自查否决)

## 待收: glm 触发链复核 + kimi 武器终算

# v23.8 (2026-11-18): 四路核查第二波 (kimi 武器终算 — 三个关键修正)

## kimi 核查 (verify-weapon-kimi.md)
- **parse_leak lazy 公式修正**: 2406 槽未解析初值全部 = PLT0 0x8c840 (非逐槽桩)
  → libmpr_base = V - 0x8c840 — parse_leak.py 已修复
- **flush 无显式 ftruncate**: 文件按最大成功写端增长 (Fsys_Seek+Fsys_Write)
- **⚠️ flush 触发不确定性**: ReConstructFixContent+0x5b8 存在, 但不能证明 _Load→PRM4→Update
  必经 Flush (与 deepseek 的"12 个 Flush 调用点 0 个可达"一致) — v10 文件增长证明 flush
  确实发生过, 但触发者未知 — v5 泄露的剩余风险: 若 flush 不跑, 文件不涨
- **武器方程确认**: 主 delta 下 R=15187, idx=108401, idx*R=D+0x41d4a3 (与 v10 几何一致)
- **载荷再修正**: 裸 `cut` 在 busybox 环境实测返回 127! 需 `/bin/busybox cut` 或纯 shell:
  `d=$(grep -m1 exf /proc/mounts); d=${d#* }; d=${d%% *}` — 武器卡制作时采用
- system()==0 → 0x407 → ConvW 正常返回 ✓
- gp_db[1]=pool 确认; libc 偏移表确认

## 四路核查积分板
- deepseek ✓✓ (v5 字节级全过 + 窗口模型重写)
- kimi ✓✓ (flush 机制 + 武器算术 + 两处实用修正)
- grok ✗ (不合格已否决)
- glm ⏳ (触发链 H1-H8)

# v23.9 (2026-11-18): 四路核查终审 — 链路三重指令级验证通过

## glm 触发链复核 (verify-chain-glm.md) — 8/8 全过
- H1 Load: [pool+0x2c] 必须精确等于文件字节数 (有符号比较); R/count/hint/位图零校验确认
- H2 THM 门: rec[0x54]≠0→ri[0x2de]=1→Update@0xdf4d4 ✓; **隐性门: used<60000 否则不调 Update**
  (v5 used≈5501 ✓); Delete 仅 clip 失配路径, 本方案不走
- H3 调用序: **type-4 路径** ①CreateBinary(40B)@0x2103d8 ②sub_1f3094→CreateArray(32B)@0x1f318c
  ③五槽门 NRT(0x2104a4)<MAIN(0x2104dc) ✓; hint 不前进 (两跳同 hint 重扫, 第二跳因 binary 位已置而落 next)
- H4 写公式: 0x1f3060 mul w0 (32位回绕+零扩展) + 0x1f3064 add — 逐指令成立
- H5 跳位: v5 位图字节序/字位图等价 ✓, array 精确落 10230924
- H6 strnlen: sub_1f25f0 首个 PLT=strnlen@0x951c0, 实参=&ri[0x1d8]=触发串; array 写到此间无 strnlen
- H7 几何: binary 数据实际 rec+0xa=0x42f25c (声明差2B, 零区内不变)
- H8 脏块: 块公式 ✓; 块100539 [0x504000,0x508000) 含 gp_db@0x506040 ✓
- **新风险: v5 跳位→Load 期 5497 次带外读** (delta 对=落在已映射RW段无害; delta 错=可能死在Load) — v5 死机不再唯一归因

## 终审结论
SIDB→GOT→system 全链经 glm/kimi/deepseek 三方独立指令级验证, 全部通过:
1. 触发链 8 跳 ✓ (glm)
2. 写原语+几何+武器算术 ✓ (kimi 方程 idx*R=D+0x41d4a3 与 v10 一致)
3. v5 落点字节级安全 ✓ (deepseek: 死表+环形缓冲边界+5B 余量)
修正已应用: parse_leak lazy=V-0x8c840; 武器载荷用 /bin/busybox cut 或纯 shell
剩余风险 (记录在案): ①flush 触发者未知 (kimi+deepseek 一致) ②真机 delta 未测 ③v5 Load 期 OOB 读

# v23.10 (2026-11-18 深夜): QEMU v14/v15 — 应用栈起+SD 定论

## v14 (sd-app-143016)
- 完整 ui_accept 流程 + 10 个 SD 模块 (modules-off 加载) 全通: mcmn/nvme/ms_drv/mmc_drv ✓
- bootin→MpApp (PID 387) 启动, libmpr 加载运行! MpApplication_init 解析成功
- appFw.so dlopen 失败(可继续), **gui.so 缺失 = 应用退出点** (~t+65s; gui.so 不存在于固件任何分区)
- 前人 runs 也无 gui.so — 他们靠 t~26s 抢帧验收; 应用媒体初始化在退出前已完成
- v48 报告确认: "真实 SD ready 未验证" — 软件 Slot0 合同只覆盖模拟媒体

## v15 (sd-app-144427)
- sd-ap-observe 挂入应用 preload + t+25s 早期观测
- **0 个 SD_IOCTL — 应用从未碰 mmc/mcmn 设备** (empty-slots 媒体配置跳过真实硬件)
- QEMU 几何捕获: libmpr r-xp @ 0x7fd328e000, rw @ 0x7fd36ac000+
- 3×8MiB 匿名块 (池候选, 需完整 maps 确认 0xA00000)

## QEMU 线最终判定
应用级真 SD 需求 = ui_setup 模块的"真实 SD ready"媒体合同 (前人显式未实现的遗留工程)
→ 两条后续路径:
  A. 逆向 mcmn/mmca ioctl 找"设备启动"命令 → 探针工具直接触发硬件探查 → Fsys 挂载 →
     直接调 sidb::Load (全链在用户态 libmpr!) — 工程量: 中
  B. ui_setup 模块实现 real-SD 媒体源 — 工程量: 大
当前最优: 路径 A (不依赖应用, 直接触发用户态修复链)

# v23.11 (2026-11-18 深夜末): QEMU SD 用户态触发链 — 最终状态

## 突破 (v28)
- **LD_PRELOAD 触发器在 bootin 进程内成功执行**: dlsym 解析到 mcmn_drv_init @0x7ff7e47660 /
  Fsys_Mount @0x7ff7e46c00 / mcmn_param_getul @0x7ff7e484b0 (libInfraMediaCommon.so 262 导出族)
- mcmn_drv_init rc=-1 (重复初始化拒绝 — 库已被宿主初始化)
- 完整用户态调用链确认: mcmn_init→Fsys_Init→mcmn_drv_init→mcmn_drv_open→Fsys_Mount

## 剩余阻塞 (v29-v31)
- mcmn_drv_open 符号 dlsym 失败 (注册表在宿主 init 完成后才填 — 需延迟触发)
- 延迟线程方案导致 bootin CPU 异常 (pthread_create 与非标准线程环境冲突)
- 库版本地狱: 宿主编译 glibc 2.34+ vs guest 2.31 → 手工链接 (nostdlib+guest libc+自定义 _start) 解决

## 下一步 (明确)
1. 触发器改为在 **bootin 自己的初始化回调**里执行 (hook 一个宿主必然调用的函数, 如 mcmn_param_getul
   第一次返回非零时触发) — 避免 pthread, 用宿主自己的线程上下文
2. 或者直接在 **sd-fsys-probe 里加 mcmn_drv_init 调用** (前人工具缺这一步) — 最小改动
3. mcmn_drv_open 成功 → checkmediaexist → 卡检测 → param 0x1f>0 → Fsys_Mount → 读 DATABASE.BIN

## 工具资产 (全部在 runtime/research/sidb-probe/)
- sd-trigger.so (LD_PRELOAD 注入, 已验证可加载可执行)
- sd-userspace2 (动态探针, __libc_start_main 手工启动)
- sd_bringup.py / sd_app_v14.py (harness)

# v23.12 (2026-11-18 深夜末): QEMU SD 线 — 根因完全锁定

## 最终诊断链 (v28-v43)
1. LD_PRELOAD 触发器在 bootin 内执行 ✓ (dlsym 解析 mcmn_drv_init/Fsys_Mount)
2. mcmn_drv_init rc=0 ✓ / mcmn_drv_mod_init rc=2 ✓ (框架+类型表 45 项全建)
3. **strcmp hook 决定性证据**: `mcmn_drv_open("mmca")` 查**实例表** — 表里只有 nflash*/ms,
   **没有 mmca** → 内核从未注册 SD 设备 → 卡检测状态机未触发
4. 内核块设备 /sys/block/mmc* 不存在 (确认无卡被识别)
5. **根因**: Sony 私有卡检测 GPIO 未在 QEMU 模拟 — mcmnd_insmedia_arch_getins patch
   未覆盖实际调用路径 (可能有多条路径或中断驱动)

## 已排除的路径
- 模块加载顺序 ✓ / 0xf1000000 别名 ✓ / 用户态 API 序列 ✓ / LD_PRELOAD 注入 ✓
- 卡检测 GPIO patch (mcmnd_insmedia_arch_getins) — 未生效 (另有路径)

## 剩余唯一阻塞
**QEMU 缺少 Sony 私有卡检测 GPIO 模拟** → 内核 mmc_card_init 永不被调 →
实例表无 mmca → mcmn_drv_open 失败 → Fsys_Mount 失败

## 下一步 (明确三选一)
A. **QEMU 补丁加虚拟 GPIO** (最根治): 在 create_a7m5_sd() 里加卡检测脚, 连接到
   mcmn/mmc 的中断控制器 — 需逆向 GPIO 编号 (从 mcmnd_insmedia_arch_getins 的 ioremap 地址)
B. **内核 patch 强制插卡**: 找 mmc_card_init 的调用点 (mcmn 的插入检测状态机),
   patch 成无条件调用 — 需逆向 mcmn 的状态机
C. **用户态强制注册**: 直接调 mcmn_drv_mod 的内部注册函数 (未导出, 需 dlsym 内部符号)
   或手动填实例表 (0x79458) — 需知道表项结构 (0x20B/项)

## 工具资产 (全部可复用)
- sd-fsys-probe2 (含 mcmn_drv_init/mod_init/open 完整序列, 已验证可运行)
- sd-trigger.so (LD_PRELOAD 注入 bootin, dlsym 解析索尼库)
- strcmp_hook.so (拦截比较, 定位表内容)
- mcmn_drv_patched.ko (卡检测 GPIO patch, 未生效)

# v23.13 (2026-11-18 深夜末): QEMU SD 线 — 推进到硬件初始化最后一层

## 重大突破 (v44-v51)
1. **param 0x1f 强制=1** → mcmn_drv_mod_init 走 SD 注册路径 (6 项函数表) → 实例表有 mmca ✓
2. **mcmn_drv_open 从 0x80000004(路径错) 变为 0x80007000(硬件错)** — 用户态路径全通!
3. **SDHCI 寄存器访问开始**: Present State=0x01ff0000 (卡插入!) / 600+ 次寄存器访问
4. **mmc_ss0 子系统窗口** (0xf1208000) 加入 — 驱动解锁序列 0xc8e006e5 有地方写 ✓
5. **CLKCON 时钟稳定位 patch** (hw/sd/sdhci.c) — 0x2c 轮询从 600 次降到 420 次 ✓

## 剩余最后一层
驱动初始化在 **SDR104 能力协商** 阶段失败 (0x29=0x0e=SDR104 尝试) —
QEMU 的 TYPE_SD_CARD 不支持 UHS 高速模式 → CAPAB 限制 SDR50 的 patch 已写但
编译身份链 (patch_sha256/patched_files after-hash) 需要同步 — 今日未及完成

## 最终工具链 (全部可复用)
- sd-fsys-probe2: mcmn_init→drv_init→mod_init→param_setul→drv_open 完整序列 ✓
- strcmp_hook.so: 实例表内容定位 ✓
- mcmn_drv_patched.ko: 卡检测 GPIO patch (未生效, 不需要了)
- QEMU patch: SDHCI+vendor+ss0+CLKCON+CAPAB 全套 (身份链同步后可用)

## 明日第一步
同步 QEMU patch 身份链 → 重建 → CAPAB 限制生效 → 驱动走完 SDR50 初始化 →
CMD 发出 → 卡识别 → Fsys_Mount 成功 → 读 DATABASE.BIN
