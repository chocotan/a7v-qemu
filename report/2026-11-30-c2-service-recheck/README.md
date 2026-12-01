# M5 主固件：C2 同族服务与 libJit 漏洞复核

2026-11-30。对象是用户指定的新解密 **ILCE-7M5 Ver.2.00** 更新包，以及同一包中的升级模块。
本轮不直接采信 `final/a7m5-re` 旧结论：关键存在性、可达性和否定结论均重新读取 M5 原指令。
C2 文档只用于定位，不替代 M5 证据。

## 结论摘要

1. **原包已完整解密并递归解包**，不是仅做流式检查。完整输出为
   `work/a7m5-fwtool-a7iv-check-20261130/unpacked/`，最终实占 **2,495,664,128 B**。
   `firmware.fdat`、`firmware.tar`、`updater.img` 与此前流式 SHA-256 完全一致，原包 SHA-256 未变。
2. **M5 存在与 C2 同型的 libJit 执行原语和 `..` 文件写穿越**，服务在 root 上下文启动；
   但文件命令权限为 `0x40`，正常路径要求先通过服务认证，**不是未认证 RCE**。
3. **M5 实际 `NinThread` 走 v2，不走 v1。** v1 导出函数及三组固定秘密仍在，且与 C2 同值，
   但不能直接复用 C2 的 v1 认证方法进入服务。
4. **确认一个认证前可用性漏洞**：v2 报文长度未经上限约束，触发 `new[]`、`xxjump2` 及 RSA 下游的多份动态栈分配。
   这在 RSA 验签前可达，静态上构成资源耗尽/进程崩溃 DoS；未宣称可控写或 RCE，未动态测崩溃阈值。
5. TESTCMD 任意场景路径、updater 配置命令注入等候选未形成可利用链，详见“候选与否定项”。

## 范围与证据

### Scope

授权来自设备所有者对本机固件的漏洞审查要求。范围为本地 M5 2.00 原包离线解包、
主系统 `libJiritsu.so` / `libsencore.so` / TestMode 场景路径，以及 updater 候选链复核。
未连接真实相机、未发 USB 包、未写设备/SD、未启动 VM、未执行 ARM 固件程序。
所有漏洞动态触发与真机权限均标记为未验证。

独立验收使用 **2 个工作线程、2 组检查**：线程一核对 Jiritsu/libJit/路径权限；
线程二核对 Senser v1/v2、认证前内存安全。主会话独立反汇编关键调用并整合。
两库身份：

| 文件 | M5 SHA-256 | C2 对照 SHA-256 |
| --- | --- | --- |
| `libJiritsu.so` | `30184363d95b1d14bab05c74a5179fb6a0ab284bbb3d8c8f66744f80daa81faf` | `87dc24912938be8dd59965e62306e79fdd8c672e10ed6f9734c88454b1d144a8` |
| `libsencore.so` | `eb36e752b06d968e9d73b611332649d42cd388fdb07a78e67ff532beb83f7a99` | `3362d4b6e03dc517b04f1eb04d4199ff16d33f6e8f1bfddce657a375778d79e7` |

M5 文件位于：

```text
work/a7m5-fwtool-a7iv-check-20261130/unpacked/
  firmware.tar_unpacked/0700_part_image/dev/nflasha15.gz_unpacked_unpacked/lib/
```

| E-id | source_ref | repro_command | content_hash |
| --- | --- | --- | --- |
| E-1 | 原始 `final/a7m5-re/BODYDATA.DAT` | `sha256sum final/a7m5-re/BODYDATA.DAT` | `098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6` |
| E-2 | `unpacked/firmware.fdat`、`firmware.tar`、`updater.img` | 对三个文件分别执行 `sha256sum` | 依次为 `2f4a80c097c6342c9f36114c30ca18c908815e8d0cb321091edc94a5c52f5778`、`f1203f52f28a7cf6e284ff665ffedf27f86f9b31df361c07b77f67672b10bf11`、`ee5426353d42ed3f3f40f38e92859a1c0ff0ec1b049d6408ee994e934d290dd0` |
| E-3 | `work/a7m5-c2-service-audit-20261130/` 原反汇编输出 | 下文 objdump 命令及 `SHA256SUMS` | 每文件完整摘要见 `SHA256SUMS` |
| E-4 | 新解出的 `/sbin/init2` | 读取该文件 `setup_senser` | 直接执行 `/usr/bin/sen.elf &`；服务库未见降权导入 |

## 发现

### F-1：认证前的无界堆/多重栈分配 DoS

- `severity`：**中（可用性）**
- `evidence_ids`：E-1、E-3，独立线程二
- `confidence`：高（静态指令链）；动态崩溃阈值为未验证
- `location`：`libsencore.so!xxstep2/xxjump2/NinThread/SEN_SSL_DecryptData_Using_RSA_PublicKey`
- `status`：`validated_static`，未做 USB 动态触发

实际链：

1. `xxstep2@0x17b38` 在 `0x17c28–0x17c2c` 直接读取报文 `+6` 的 32 位长度并保存，未设合理上限。
2. `NinThread@0xc838` 在 `0xcfbc–0xcfc4` 按此长度执行 `operator new[]`。
3. 同一长度在 `0xd020–0xd04c` 传给 `xxjump2@0x17cec`。
4. 累计收满后，`xxjump2` 在 `0x17e24–0x17e68` 按累计长度动态降低 SP。
   M5 有逐页栈探测，但没有长度上限，不能视为修复。
5. RSA 函数 `0x18100` 又在 `0x18140–0x18190`、`0x18214–0x18250` 做同规模动态栈分配。
   因而同一 attacker-declared 长度可造成多份栈空间同时存活。

该路径位于 RSA 验签成功之前。无需有效签名即可到达长度处理；大包栈分配需要先按声明长度累计发送数据。
未看到能把该缺陷直接变成可控写的证据，**定级为认证前 DoS，不定级为 RCE**。
修复建议：在 STEP 累计长度、堆分配、JUMP 和 RSA 下游统一设置协议允许的小上限，分配失败必须转化为协议错误而非异常终止。

### F-2：认证后的 libJit root 上下文代码执行原语

- `severity`：高（在取得服务会话后）；**不是未认证入口**
- `evidence_ids`：E-3、E-4，独立线程一
- `confidence`：高（原指令）；真机未执行载荷
- `location`：`libJiritsu.so!adj_cmd_set_file2@0xa744`
- `status`：`validated_static`

M5 原指令顺序：

```text
0xaa68  CFileAccess::open(path, 0x241)
0xaac0  CFileAccess::write(...)
0xaadc  CFileAccess::fsync()
0xaae4  CFileAccess::close()
0xaae8  检查 write 返回值等于请求长度
0xab08–0xab18  strcmp(path, "/tmp/jiritsu/libJit.so") == 0
0xab34–0xab3c  dlopen("/tmp/jiritsu/libJit.so", RTLD_LAZY)
0xab5c  dlclose(handle)
```

固定路径字符串在 `0x139d2`。`dlopen` 不调用 `dlsym`，共享库的 ELF 初始化代码即可执行。
`/tmp/jbusy` 存在性检查位于 `0xa998–0xa9b0`，缺失时拒绝该写入。
C2 的 `adj_cmd_set_file2@0x986c` 有同型顺序；这是跨二进制语义对照，不是直接套用 C2 地址。

权限表原始字节显示：`SET_FILE_PATH`、`SET_FILE2`、`GET_FILE2`、`FILE_DELETE2` 等文件命令均为 `0x40`，
没有发现免认证的文件写命令。因此该原语仍以服务认证为前置，不能单独形成初始访问。

### F-3：认证后的 `..` 任意路径文件写

- `severity`：高（与 F-2 同一认证边界）
- `evidence_ids`：E-3，独立线程一
- `confidence`：高（POSIX 路径静态闭合）
- `location`：`adj_cmd_set_file_path@0x9570`、`get_access_filename@0x9f14`、`CFileAccess::open@0xfe6c`
- `status`：`validated_static`

`adj_cmd_set_file_path` 只把反斜杠换成 `/`，字符掩码拒绝 LF、CR 和逗号；
没有拒绝 `.`, `..`, `/`，也没有根目录规范化。
`get_access_filename` 用 `strncmp(base, user_path, strlen(base))` 做前缀判断，保留 `..`。
非 `/mnt` 路径最终在 `0x10028` 直接调用 POSIX `open(path, flags, 0777)`。

例如 `/tmp/jiritsu/../../<目标>` 会由原样路径解析逃逸工作目录，实际写入范围取决于服务权限和挂载状态。
`dlopen` 则是原始字符串精确比较：**穿越后的别名路径能写文件，但不会触发 libJit 加载**；
触发加载仍须字面路径 `/tmp/jiritsu/libJit.so`。

### F-4：v1 固定秘密仍在，但实际入口走 v2

- `severity`：`n/a_re`（认证路线边界）
- `evidence_ids`：E-3，独立线程二
- `confidence`：高
- `location`：`libsencore.so!NinThread`
- `status`：`validated_static`

M5 同时导出 v1 `xxhop@0x17594`、`xxstep@0x17648`、`xxjump@0x17518`、`xxkick@0x177d4`
和 v2 `xxhop2@0x17964`、`xxstep2@0x17b38`、`xxjump2@0x17cec`、`xxkick2@0x178dc`。
v1 三组 512 B 固定秘密与 C2 逐组同值；报告不复制秘密内容。

但 M5 `NinThread` 在 `0xce38`、`0xcf60`、`0xd04c`、`0xd0ec` 分别调用 **v2** 函数，
未找到主系统其他 v1 消费者。RSA 成功后才进入 KICK 所需状态 2。
因此“密钥在库里”不能直接推出“可以用 C2 v1 工具通过 M5 服务认证”。

### F-5：KICK 的 6 字节源越界读（低）

- `severity`：低
- `evidence_ids`：E-3，独立线程二
- `confidence`：高（长度边界）；敏感信息价值未证
- `location`：`xxkick@0x177d4`
- `status`：`validated_static`，仅认证后路径

`0x1783c` 从输入 `+0x202` 取 u16 长度，`0x17840–0x1784c` 取 `min(输出容量, 声明长度)`，
随后从输入 `+0x0a` 复制。输出容量在 `NinThread 0xc90c–0xc910` 固定为 512，未看到输出溢出；
输入固定 516 B，源在偏移 10，因此最多越界读 6 B。
这是认证后的次要长度缺陷，**不是认证前信息泄露或 RCE 证据**。

## 候选与否定项

| 候选 | 本轮结果 | 原因 |
| --- | --- | --- |
| 免认证 TESTCMD → 任意场景名 `dlopen` | **不成立（所查路径）** | 场景名来自固定表；`libtestcmd_scn` 虽拼接 `/usr/scenario/<名字>.so`，外部消息并未直接提供任意名字；所需测试模块也未包含在新解出的 `/usr/scenario/` 中 |
| `JIRITSU_TEST_UI_VIEW` / `PARSER_CONTROL` 权限 0 | 未发现命令执行证据 | 权限 0 不等于 shell；未把名称当成漏洞 |
| v1 固定秘密 → M5 服务进入 | **未打通** | 实际 NinThread 使用 v2；RSA 验签及状态机存在 |
| KICK → 认证前信息泄露 | **不成立** | KICK 要求 RSA 成功后的状态 2；源越界最多 6 B |
| updater `exec_plugin.sh` / `udtrcfg.src` 修改后命令注入 | **未形成改包链** | 有执行点，但 UFP 写固件路径先对固件数据做 `VerifySignature`，再解密和 `updateData()`；修改脚本/配置不等于能过签名 |
| 已知 M5 旧报告结论 | **仅作线索** | 本报告不沿用其“只有 v2”或“无可利用入口”等笼统说法，按上述函数分别落证据 |

## 路径与复现

P-1（`path_type=callflow`）：
`STEP 声明长度 → NinThread new[] → JUMP 累计长度 → xxjump2 动态 SP → RSA 函数再两次动态 SP → 验签前资源耗尽`（对应 F-1）。

P-2（`path_type=callflow`）：
`已认证 SET_FILE_PATH → 保留 .. → SET_FILE2 → open/write/fsync/close → 固定路径 strcmp → dlopen`（对应 F-2/F-3）。

P-3（`path_type=solve`）：
`完整 DAT 解密 → FDAT/TAR/gzip/initrd 递归解包 → M5 libJiritsu/libsencore 原指令对照 → 分离认证前与认证后路径`。

主要复现命令（均只读目标二进制，输出为文本）：

```sh
M5LIB=work/a7m5-fwtool-a7iv-check-20261130/unpacked/firmware.tar_unpacked/0700_part_image/dev/nflasha15.gz_unpacked_unpacked/lib
OUT=work/a7m5-c2-service-audit-20261130

aarch64-linux-gnu-objdump -d -C --start-address=0xa744 --stop-address=0xabdc \
  "$M5LIB/libJiritsu.so" > "$OUT/m5-adj-cmd-set-file2.disasm.txt"
aarch64-linux-gnu-objdump -d -C --start-address=0x17518 --stop-address=0x177d4 \
  "$M5LIB/libsencore.so" > "$OUT/m5-senser-v1.disasm.txt"
aarch64-linux-gnu-objdump -d -C --start-address=0x17b38 --stop-address=0x17f48 \
  "$M5LIB/libsencore.so" > "$OUT/m5-senser-v2-step-jump.disasm.txt"
aarch64-linux-gnu-objdump -d -C --start-address=0xc838 --stop-address=0xd3ac \
  "$M5LIB/libsencore.so" > "$OUT/m5-nin-thread.disasm.txt"
aarch64-linux-gnu-objdump -d -C --start-address=0x18100 --stop-address=0x183a0 \
  "$M5LIB/libsencore.so" > "$OUT/m5-senser-rsa-decrypt.disasm.txt"
```

时间线：先流式验证同包 → 用户要求实际完整解包 → `fwtool unpack` 退出 0 并读回关键摘要
→ 两线程独立检查 Jiritsu 与 Senser → 主会话复核 RSA 分配、权限表、TESTCMD 和启动脚本 → 形成上述边界。

## 资产与剩余阻塞

完整解包保留给后续主固件审计，下一消费者是 M5 服务和 updater 漏洞链复核；
回收条件为后续分析完成且所有引用、运行实例和恢复依赖核清。
原反汇编和 `SHA256SUMS` 保留在 `work/a7m5-c2-service-audit-20261130/`。
updater 早期探针、失败日志和提取树保留在 `work/a7m5-updater-audit-20261130/`，不与本报告的通过项混记。
本报告只新增文本，未删除任何原始输入，**未执行回收**；精确空间和文件清单见工作目录资产账本。

剩余阻塞：没有有效 M5 v2 服务签名材料，未做真实 USB 会话、libJit 载荷执行、DoS 阈值或 updater 改包实验。
因此不能给出“M5 未认证 root 已打通”的结论；当前最明确的下一步是寻找 v2 验签前其他可控写/信息泄露，
或在合法服务会话中验证已确认的 libJit 原语。
