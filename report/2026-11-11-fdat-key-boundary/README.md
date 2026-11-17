# A7M5 FDAT 2.00：解密逻辑已还原，密钥边界在 TEE

2026-11-11。只读离线复核：不连接相机、不启动 VM、不执行 updater、不写 SD。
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
