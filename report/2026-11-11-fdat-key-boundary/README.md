# A7M5 FDAT 2.00：新 fwtool 分支已可离线解密

> **2026-11-30 更新：** [DavidBuchanan314/fwtool.py 的 a7iv 分支](https://github.com/DavidBuchanan314/fwtool.py/tree/a7iv)
> 已新增 `CXD90201_k0` 密钥与解密器。固定到提交 `a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5`，
> 对下述同一 M5 2.00 原包的全数据流验证通过，见[第 7 节](#7-2026-11-30a7iv-分支实测更新)。
> 同日后续与 Downloads 下 `dev.tar` 比较：六个分区全部同摘要，更新包另有升级与默认资源，见[第 8 节](#8-与-downloadsdevtar-的实际差异)。
> 本页第 1–6 节保留 11-11 的历史检查范围与结果；其中“现有材料无法离线解密”不再适用于这次新增的公开密钥。

2026-11-11（历史记录）。只读离线复核：不连接相机、不启动 VM、不执行 updater、不写 SD。
输入为 `final/a7m5-re/BODYDATA.DAT`（ILCE-7M5 Ver.2.00，376,540,720 B，
SHA-256 `098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6`）
及既有 M5 设备提取树。结论与既有 [fdat90201/FINDINGS.md](../../runtime/research/fdat90201/FINDINGS.md)
一致，并补做全内存/全库扫描与可执行解密器。

## 结论

**解密算法和布局已闭合；原始 AES 密钥不在已提供的用户态固件/内存快照里，调用链指向 TEE。**
M5 2.00 的 FDAT 使用 **AES-256-CBC nopad + TEE hwkey slot 0**；
`libupdatersec.so` 只把 `keyno=0` 传给 `SKD_CipherInit`，真正的 32 字节密钥由
TEE 安全世界解析。已提供的普通世界镜像和 314 MB AP 内存快照中没有该 key 的 raw 字节；未提供的 `nflasha9`（`/sec`）、`nflasha13`（updater storage）和加密的 `tee-raw.bin` 不在否定范围。
因此仅凭本包/本机提取树无法离线解出明文；需要 TEE/OTP 侧材料或真机 root 让 TEE 解密后取输出。

## 1. 原生布局（相对 FDAT chunk 起点）

| 偏移/范围 | 含义 |
|---|---|
| `0x000..0x1ef` | 496 B 首部密文；解密后前 4 B 是块头，`+4` 为 `UDTRFIRM` |
| `0x1f0..0x1ff` | 首部 16 B IV |
| `0x200..N-1` | 正文 CBC 密文，按 1024 B 块（最后一块 512 B） |
| `N..N+0x0f` | 正文 16 B IV，`N = FDAT_size - 0x190` |
| `N+0x10..N+0x18f` | 384 B 签名区（格式记录，不执行验签） |

`N = 376,540,160`；正文长度 `N-0x200 = 376,539,648 = 367714*1024 + 512`。
每块明文前 4 B 为 `u16LE checksum + u16LE size/end`；`checksum` 是 `+4` 起 payload
的 16 位和，`size` 低 15 位，最高位为末块标志。

## 2. 调用链与 keyno

`libupdatersec.so::getUpdateFirmwareHeader_setfirm@0x2dd0`：

1. `searchFDAT_withinfo` 定位 FDAT 并读 `0x204` B。
2. `FirmwareDecrypterInitialize@0x25c4` 尾调 `SKD_CipherInit(ctx, 1, 0, IV, 0)`。
3. `libInfraCryptCore.so::SKD_CipherInit@0x70394` 构造 `type=3 (hwkey)`、
   `keyno=0`、`decrypt`、`AES-256-CBC nopad`。
4. `0x70560 -> 0x6c9b4 -> 0x6c6f8` 进入 `teelib_cipher_init`，打包
   `paramTypes=0x1511`，发 `TEE_IOC_INVOKE=0x8010a403`。
5. 正文在 `0x200` 用尾部 IV 重新初始化；同一 keyno。

用户态参数里没有 32 B 密钥，只有 `keyno=0`。`crypter.elf` 的 `updtool` 走
AES-GCM `keyno=8`，与本包 FDAT 不是同一条路径。

## 3. 已执行的排除（均为否定结果）

| 候选来源 | 结果 |
|---|---|
| fwtool 11 个既有 crypter（含 CXD90057_k0/k8） | 全部首块校验/魔术失败 |
| 既有 32 B 常量 + native 布局（k0/k8/k45/k14、SHA256("") 等） | 无 `UDTRFIRM` |
| 简单 KDF（重复、SHA256、IV 混合、异或） | 无 |
| M5 `appFw.so`（118,539,240 B）全 16/32 B 滑窗 | 无 |
| p1/main updater、`libInfraCrypt*`、`libsecvlt`、TA、`sdfileinput` 等 | 无 |
| A7C2 `libInfraSKD.so`（7,611,988 B，Wibu） | 无 |
| A7M4 `CXD90057_Mira` / `CXD90058_Cetus` BootROM | 无 |
| **M5 WBI 全快照 314,712,064 B（1,225 段逐字节展开）** | 全 16/32 B raw 滑窗无命中 |
| `tee-raw.bin` / `bl31.bin` 已知 key 解密 | 无 ELF/OP-TEE/低熵输出；镜像为加密态 |

WBI 快照已由既有 `tools/a7m5_wbi.py` + `sony-lz77.c` 展开；本次只读扫描
`runtime/research/wbi/decoded/section-*.bin`。快照中没有 `UDTRFIRM`，也没有
FDAT 首块密文/IV，说明该快照不是“已读取本包”的 updater 现场，不能据此反推 key。

## 4. 可执行解密器与正控

`work/a7m5-fdat-probe/decrypt_m5.py` 接受 32 B key，按上述布局解密并逐块校验；
首块魔术、块和、末块标志任一不成立就拒绝写输出。

- 负控：用 `key_cxd90057_k8` 解真实 M5 2.00 → `wrong key: UDTRFIRM not found at header+4`，无输出。
- 正控：`self_test.py` 生成同布局合成包，用已知 key 加密；
  `decrypt_m5.py` 输出 1,000 B，SHA-256 `e1d823c147828c031be059f1459bc719542ed88ad48d50305064357eca7d150f`，
  与期望逐字节相同。说明布局/分块/校验逻辑正确，唯一缺口是真实 key。

## 5. 要继续解密所需的最小输入

1. `nflasha9`（`/sec`，TEE secure storage）的镜像；其中可能有 FDAT key 的 persistent object。
2. `nflasha13`（updater storage）镜像；`MODE_FILECRYPT` 的 `libInfraSKD.so` 可能在此，不在 p1 initrd。
3. `tee-raw.bin` + BL31/BootROM/OTP 的解密材料，或可运行真实 TA 的 TEE 环境。
4. 真机 root：让原 updater/TEE 解出 FDAT 明文后 dump；这不要求导出 key。

只有 1/2 还不够：`/sec` 的对象通常受 TEE SSK/HUK 保护；若对象明文，才能直接读。
在缺少上述任一条件时，不能把“数学上可能”写成“已解出”。

## 6. 复现与资产

```sh
cd /home/choco/Downloads/20261009sony7c2
PYTHONPATH=final/a7m4-qemu/runtime/analysis/vendor/host-python \
  python3 work/a7m5-fdat-probe/probe.py
./work/a7m5-fdat-probe/scan_keys work/a7m5-fdat-probe/head.bin \
  final/a7m5-qemu/runtime/original-usr/lib/appFw.so
./work/a7m5-fdat-probe/scan_wbi16 \
  final/a7m5-qemu/runtime/research/wbi/decoded/section-*.bin
PYTHONPATH=final/a7m4-qemu/runtime/analysis/vendor/host-python \
  python3 work/a7m5-fdat-probe/self_test.py
PYTHONPATH=final/a7m4-qemu/runtime/analysis/vendor/host-python \
  python3 work/a7m5-fdat-probe/decrypt_m5.py \
  work/a7m5-fdat-probe/synthetic.dat work/a7m5-fdat-probe/synthetic.out \
  --key 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f
```

本次新增仅 `work/a7m5-fdat-probe/`（1.1 MiB，含脚本、头 512 B、合成正控和 TA 的只读副本），
已回收重复解包树 21,275,020 B；未修改原始 DAT/分区镜像/WBI 解码产物。

## 7. 2026-11-30：a7iv 分支实测更新

**适用于本地 ILCE-7M5 Ver.2.00 更新包的离线解密。** 上游 README 仅列到 M4，但源码已加入
`Cxd90201Crypter` 和 `key_cxd90201_k0`。直接使用未修改的该分支解密器，外层 CRC、FDAT 明文头 CRC、
全部块的校验与末块标志均通过。本轮只流式消费解密结果并计算完整 SHA-256，未写出固件明文，也未递归展开文件系统。
不能将这一结果扩展为修改后回包、相机验签或刷写成功；对应 `encrypt()` 明确抛出 `Encryption not supported`。

### 范围与证据

本轮授权来自用户对指定 GitHub 分支是否适用 M5 更新包的询问。范围为上游只读源码核查、
本地既有原包离线验证及本专题更新；网络仅访问公开 GitHub 源码。未连接设备、写 SD、启动 VM、执行 updater 或发布内容。
使用两个独立工作线程，分别完成上游源码与本地历史证据核查，共两组检查；全包执行与证据整合由主会话完成。

| 证据 | 路径与身份 | 复现方式 |
| --- | --- | --- |
| E-1 原包 | `final/a7m5-re/BODYDATA.DAT`；376,540,720 B；SHA-256 `098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6` | `sha256sum final/a7m5-re/BODYDATA.DAT` |
| E-2 上游源码 | `work/a7m5-fwtool-a7iv-check-20261130/upstream/`；commit `a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5`；`fdat.py` SHA-256 `7a89bf89d71c118f31e33321aa5c72d4bd0484b4d9918e07284dd7be578d4643`；`constants.py` SHA-256 `eabc7be36ce27ab77984129034d6b9f460a2db9d1e6dccbb9a105290b4bc66cb` | `git -C work/a7m5-fwtool-a7iv-check-20261130/upstream rev-parse HEAD` |
| E-3 实测输出 | `work/a7m5-fwtool-a7iv-check-20261130/verification.log`；进程退出码 0；SHA-256 `5fef18260fbaf75c155924945452d0566452222c5332b9ad95a317c2768265a4` | 下述 `verify.py` 命令；验证脚本 SHA-256 `1449c6ce1635e34c00b440624ef128c350f3574c4a4736f7967cdfd387e70b6b` |

固定源码：[解密实现](https://github.com/DavidBuchanan314/fwtool.py/blob/a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5/fwtool/sony/fdat.py#L215)、
[密钥条目](https://github.com/DavidBuchanan314/fwtool.py/blob/a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5/fwtool/sony/constants.py#L20)。

### 实测数据与结论链

| 项目 | 结果 |
| --- | --- |
| 原包身份与外层 CRC | 通过；FDAT 密文区 376,540,560 B |
| 自动选择的解密器 | `CXD90201_k0` |
| 解密头 | `UDTRFIRM`；model `0x50030020`；region `0x1`；version `2.00`；头 CRC 通过 |
| 全部解密数据 | 375,069,184 B；SHA-256 `2f4a80c097c6342c9f36114c30ca18c908815e8d0cb321091edc94a5c52f5778` |
| firmware 区 | offset 229,888；374,839,296 B；SHA-256 `f1203f52f28a7cf6e284ff665ffedf27f86f9b31df361c07b77f67672b10bf11` |
| updater 区 | offset 512；229,376 B；SHA-256 `ee5426353d42ed3f3f40f38e92859a1c0ff0ec1b049d6408ee994e934d290dd0`；开头为 `hsqs` |
| 原件保护 | 执行前后完整 SHA-256 相同，inode、长度、mtime 未变 |

F-1（`severity=n/a_re`，`evidence_ids=E-1,E-2,E-3`，`confidence=high`，
`location=fdat.py:Cxd90201Crypter`，`status=validated`）：指定分支可解密本地这个真实 M5 包。
F-2（`severity=n/a_re`，`evidence_ids=E-2`，`confidence=high`，
`location=fdat.py:Cxd90201Crypter.encrypt`，`status=validated_static`）：该路径不支持加密回包。
P-1（`path_type=callflow`）：`readDat` 验证 UFU/CRC → `decryptFdat` 自动选择 `CXD90201_k0`
→ `readFdat` 验证头与元数据 → 流式读到 EOF，触发全部块校验/末块标志检查并计算 SHA-256 → 再核原包完整 SHA-256。

时间线：11-11 的旧版工具候选均失败；11-30 核查发现当前分支新增 CXD90201；
同日固定源码并完成真实包全数据流验证，随后更新本专题。历史失败记录不回填为成功。
此前关于 TEE 调用链的观察保留；“未在已扫描材料中找到 key”仅对当时输入成立，不能证明公开代码以后不会出现有效密钥。

### 复现与实际用法

复现本轮已执行的无明文落盘验证：

```sh
cd /home/choco/Downloads/20261009sony7c2
TMPDIR="$PWD/work/a7m5-fwtool-a7iv-check-20261130/tmp" \
  PYTHONDONTWRITEBYTECODE=1 \
  python3 work/a7m5-fwtool-a7iv-check-20261130/verify.py
```

如需完整解包，该版本 CLI 的入口如下；**本轮未执行此递归解包命令**，下游归档/文件系统展开尚未验收。
执行前按实际输出峰值检查空间，输出目录必须独立且不存在已有待保护内容：

```sh
cd /home/choco/Downloads/20261009sony7c2
TMPDIR="$PWD/work/a7m5-fwtool-a7iv-check-20261130/tmp" \
  PYTHONDONTWRITEBYTECODE=1 \
  PYTHONPATH="$PWD/final/a7m4-qemu/runtime/analysis/vendor/host-python" \
  python3 work/a7m5-fwtool-a7iv-check-20261130/upstream/fwtool.py unpack \
    -f final/a7m5-re/BODYDATA.DAT \
    -o work/a7m5-fwtool-a7iv-check-20261130/unpacked
```

本轮 `unpacked` 目录未创建。未测试其他 M5 版本；不声称具备签名生成、验签或可刷写能力。
上游出现 Python 正则转义 `SyntaxWarning`，本轮不影响执行，未修改第三方源码。

### 资产与恢复

工作材料保留在 `work/a7m5-fwtool-a7iv-check-20261130/`，供下一次复现使用；
`storage.json` 记录实际分配字节、可用空间、owner、下一消费者和回收条件。
源码抓取工具自动产生 `/tmp/pi-github-repos/runtime-faPxiv/fdbc721589728669473d04f1b7060178bf3b64fedf5f8b2ebc526b0ff16bdbb4`，
已复制到项目任务目录并逐文件完整 SHA-256 比对；原缓存归工具管理，未核定全部活引用，因此保留并标记待工具 owner 收尾。
本次未生成大镜像、固件明文、VM、socket 或租约；仅只读诊断，**未执行回收**。

报告修改前恢复点为 `final/a7m5-qemu` 的 git commit `75cf3d120d6739bab224b730be10fe2e6ecea682`，
旧文件 SHA-256 `cac6c0363140821d052572da2b0358131f5fe688de0be06c501ff5aa72224258`；可从该提交读取原文件。

## 8. 与 Downloads/dev.tar 的实际差异

**六个系统分区内容全部相同；两个归档的用途、组织层级和附加资源不同。**
本轮按用户明确的 `/home/choco/Downloads/dev.tar` 比较，其大小为 816,962,048 B，
完整 SHA-256 为 `9c9a946b5197344febab3f729cf4576e01f4b2a8aeaedaa31ea6a8a2acd857f9`，
与 `final/a7m5-qemu/dev.tar` 的副本完整摘要一致。
这不是只凭名称或文件时间判定相同；更新包的五个 gzip 分区均流式展开并比较长度及完整 SHA-256。

### 分区与结构

| dev.tar 成员 | 更新包 firmware TAR 内成员 | 长度（展开后，B） | 完整 SHA-256 比较 |
| --- | --- | ---: | --- |
| `dev/nflasha1` | `0400_updater/dev/nflasha1` | 31,989,760 | 相同 |
| `dev/nflasha3` | `0700_part_image/dev/nflasha3.gz` | 53,564,416 | 相同 |
| `dev/nflasha5` | `0700_part_image/dev/nflasha5.gz` | 93,401,152 | 相同 |
| `dev/nflasha7` | `0700_part_image/dev/nflasha7.gz` | 6,499,328 | 相同 |
| `dev/nflasha8` | `0700_part_image/dev/nflasha8.gz` | 28,619,776 | 相同 |
| `dev/nflasha15` | `0700_part_image/dev/nflasha15.gz` | 559,457,280 | 相同 |

`dev.tar` 有 29 个普通文件，集中在 `dev/` 下，含上述六个分区，以及直接列出的
`vmlinux.bin`、`initrd.img`、BL31、TEE、DSP、辅助处理器和无线组件。
它适合当前 QEMU 导入器组装系统树；归档只含部分分区，不能称为完整闪存或设备个体状态备份。
`dev/PackageVersion.txt` 是 Qualcomm 无线组件构建清单，不用于独立认证 Sony 商品版本。

更新包的 firmware TAR 有 99 个普通文件，除了这六个分区，还有以下顶层资源；
完整 FDAT 明文另有 229,376 B 的 updater SquashFS 区，独立于 firmware TAR：

- `0100_config/`：`mount.conf`、`gzip_list.txt`、`udtrcfg.src`、`big_backup.conf`。
- `0300_partconf/partinf.conf`：分区配置。
- `0110_backup/`：`MainDest.txt` 及不同区域命名的 `SYSARGO-DSLR/RS/*.bin` 资源。
- `0800_appli/setting/`：`DmmCfg.bin`、`linux.dtb`、公钥、日志与其他默认资源。
- `0800_appli/tmp/`：默认账户/服务配置、字体、图标和初始化目录。
- 分组 `.sum` 清单、Darwin、镜头、许可证及 I2C 组件更新材料。

这些资源没有作为独立顶层树出现在 `dev.tar`；不能据顶层清单断言其中每个文件都不存在于其分区内部。
同样，Backup 命名的升级资源不等于已读取真机当前 Backup bank、个体校准或 TEE 安全存储。
主系统 `/`、`/usr` 等分区完全同摘要，因此从这些镜像提取的主程序/库不会因这次 FDAT 解密而变成另一版本。
更新包的新增分析价值主要在升级流程、默认初始化和附加资源；尚未将这些材料集成进当前 QEMU。

### 证据、复现与边界

本轮范围为用户指定两个归档的离线只读比较；未生成解包树、分区副本或修改任何原件。
主会话完成 TAR 解析和所有普通成员摘要；两个独立线程分别复核 dev.tar 用途与 FDAT/DRF 层级，共两组检查。

E-4：`work/a7m5-fwtool-a7iv-check-20261130/dev-comparison-expanded.log`，退出码 0；
SHA-256 `2b7938be7dca3dbd003230e42288979d965ba54b46d5c4082cb47c126fe34d47`。
该文件记录 29/99 个普通成员的路径、长度、完整摘要，及五个 gzip 完整展开摘要与对应 dev.tar 成员。
E-5：比较脚本 `compare_dev.py`，SHA-256 `307177882cca0385a3e4ba470e7337f30ea8e49df9893df3c4d3c4266172a491`。
F-3（`severity=n/a_re`，`evidence_ids=E-4,E-5`，`confidence=high`，
`location=六个nflasha分区`，`status=validated`）：六个完整镜像均相同。
F-4（`severity=n/a_re`，`evidence_ids=E-4`，`confidence=high`，
`location=firmware TAR 顶层`，`status=validated`）：更新包保留 dev.tar 顶层没有的升级与默认资源组织。
P-2（`path_type=callflow`）：核两个 dev.tar 完整摘要 → 读取 dev.tar 成员摘要
→ 原包 FDAT 解密 → firmware TAR 流式枚举 → 五个 gzip 校验完整结束及 CRC → 比较展开长度/SHA → 消费剩余 FDAT 到 EOF。
时间线：用户明确 Downloads 路径 → 直接成员比较发现压缩布局 → 增补五个 gzip 展开比较 → 六分区全同 → 更新本节。

```sh
cd /home/choco/Downloads/20261009sony7c2
TMPDIR="$PWD/work/a7m5-fwtool-a7iv-check-20261130/tmp" \
  PYTHONDONTWRITEBYTECODE=1 \
  python3 work/a7m5-fwtool-a7iv-check-20261130/compare_dev.py
```

初次仅比较未展开成员的成功记录保留为 `dev-comparison.log`，不回填为已展开比较。
新增仅小型脚本、两次原输出、报告恢复点与 `comparison-storage.json`；未执行回收。
恢复本节追加前的报告使用 `work/a7m5-fwtool-a7iv-check-20261130/report-before-dev-comparison.md`，
SHA-256 `bfc450de46b929aef8bba41dab908c063655ad01f2d31c11c29dd6960b0590fb`。

## 9. 2026-12-02：`a7m5-qemu` 已改为直接使用官方更新包

本节记录工程输入切换，不改写第 1–8 节的历史结论。范围为本机隔离 QEMU；未连接相机、未写 SD、
未生成或签名回包、未执行 updater，也未把新增资源集成进运行时。

### 变更

| 位置 | 变更 |
| --- | --- |
| `tools/a7m5_assets.py` | `prepare` 输入由 `dev.tar` 改为官方 `BODYDATA.DAT`；校验固定 SHA-256、`CXD90201_k0` 与版本 `2.00`；只从解密流中取 firmware 区，再只取六个分区（`nflasha1` 原样，其余 `.gz` 展开） |
| `tools/a7m5.py` | `prepare --firmware`，默认项目内 `BODYDATA.DAT`（指向 `final/a7m5-re/BODYDATA.DAT` 的相对符号链接） |
| `tools/a7m5_vm.py` | launch 记录字段 `archive_sha256` → `firmware_sha256` |
| `vendor/fwtool/fwtool/sony/` | 固定上游 `a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5` 的 `constants/dat/fdat`；原 FAT 子集与其本地排序补丁保留 |
| prepared manifest | `rootfs_recipe` 2 → 3，`archive_sha256` → `firmware_sha256` |

原 `predict` 阶段的 `dev.tar` 依赖、其 SHA 校验和 tar 成员校验已从代码删除；`dev.tar` 文件本身未改动，
旧 prepared 以改名方式保留为 `runtime/prepared-dev-tar-v2/`（2.3 GiB），作为回退点。

### 证据

| 证据 | 路径与身份 |
| --- | --- |
| E-6 prepare | `runtime/official-firmware-20261202/prepare.log`；退出码 0；SHA-256 `eedb8f79debcb58497a10e329befcc83ec831115816664581e2197149d499506` |
| E-7 manifest | `runtime/prepared/manifest.json`；`firmware_sha256=098290…293d6`，`rootfs_recipe=3`；SHA-256 `d4607c91e06359a1d251d463de592235464158c451e1babb0d9a897a47d39564` |
| E-8 根树比对 | `runtime/official-firmware-20261202/root-compare.log`；1476/1476 条目，新增 0、缺失 0、内容变化 0；SHA-256 `42844f7f7291084d487205ce71137b760b8c766370994193cb963372ade8cf71` |
| E-9 启动 | `runtime/runs/20261202-002320-110564/`；`result.json` guest_ready=true、命令 rc=0；`shutdown.json` qmp_quit=true、returncode=0、无信号；串口 `Linux 5.15.179-scel-rt84 … /version.txt 35020_04.2026041302`，Uid/Gid 0 |
| E-10 QEMU 身份 | 重建后 `runtime/qemu/build-receipt.json` 与二进制同为 `b5125a3ecff074f5fac52ab4cd2d3508fce88a5ecdd99cce372c68b278aa7066`；日志 `runtime/official-firmware-20261202/build-qemu.log` |

六个分区在官方包与旧 `dev.tar` 两条路径上摘要相同（准备日志中的 manifest `partitions` 与旧
`runtime/prepared-dev-tar-v2/manifest.json` 逐项相等）。因此根树逐文件相同的结论不是只凭文件时间或名称。
`root.cpio` 的容器摘要不同（`fb2180…` 对 `76bff1…`），因为成员时间戳随来源包变化；消费的是解出的根树，
其 1476 个条目（含符号链接目标）内容全部相同。

### 边界与未做

- 只验证启动到原内核 root shell；原 AP 主页/MENU 的像素验收 gate 仍指向历史 launch 根，
  未因本次输入切换重跑，也不把旧像素收据扩展为“在官方包上重新验收”。根树逐文件相同是当前依据。
- `updater.img` 与 `0800_appli/`、`0110_backup/` 等新增资源未集成；没有以它们改变 `/setting`、`/tmp` 或 Backup 初态。
- 上游该提交 `encrypt()` 抛 `Encryption not supported`；未做改包、验签或刷写。
- 重建 QEMU 时发现既有 `runtime/qemu/build-receipt.json` 落后于 2026-11-17 的二进制（patch/DTC/归档摘要未变）；
  `./build-qemu.sh` 重建后二进制摘要未变，收据刷新为一致值。该历史不一致不是本次固件切换引入的。

### 独立验收与复核修正

两个独立只读线程，两组检查，均未修改工程：

| 线程 | 检查组 | 结果 |
| --- | --- | --- |
| 静态身份 | 代码/入口/第三方固定/文档/单测 | PASS；25 host tests 通过；`dev.tar`、`ARCHIVE_SHA256`、旧 tar 成员校验在代码中零命中，剩余 `archive_sha256` 仅 QEMU 源码构建身份 |
| 运行证据 | 原件身份、六分区/根树比对、启动收据、QEMU 摘要、DoS 复制、账本 | PASS；1476/1476 条一致、`diff -r` 与逐文件 SHA 相同的 172 个 DoS 报告文件；账本仅任务目录一项目测时差 |

复核提出的两项实质问题已修正：准备失败时原实现会保留解密出的 `firmware.tar`，现在成功与失败路径都删除该中间件（其余 staging 保留供诊断）；分区大小上限改为流式累计检查，超限在写入过程中中止，不再等整个成员落盘。README 的对应表述已改为成功/失败路径分别说明。

一项保留的既有边界（非本次引入）：启动身份只核对 `runtime/prepared/manifest.json` 与 `firmware_sha256`，不会在每次启动重算六个分区摘要；manifest 与 prepared 树被同时改写不在当前威胁模型内。另确认 `runtime/qemu/build-receipt.json` 由 `source/check-build.py` 写出（`./build-qemu.sh` 调用），不是手工文件。
