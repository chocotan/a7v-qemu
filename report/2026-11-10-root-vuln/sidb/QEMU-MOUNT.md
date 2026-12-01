# A7M5 QEMU 文件后端挂载打通（2026-11-11）

范围：`final/a7m5-qemu2` 工作副本内，本地隔离 A7M5 QEMU guest；
未接真机、未写真实 SD/固件。原 `a7m5-qemu` 目录未修改。

> 复现脚本、DB 生成/注入、padding 覆盖、seed patch 和成功 run 输出：
> [qemu/README.md](qemu/README.md)。

## 0. 结果

在同一 guest run 中：

```text
SD_FSYS_INIT rc=0
SD_FSYS_MOUNT rc=0 drive=A
SD_FSYS_OPEN path=A:/PRIVATE/DATABASE/DATABASE.BIN rc=0 handle=1
SD_FSYS_READ rc=64 bytes=9c0cdd8b900254017f91efcaebe3df05...
SD_FSYS_CLOSE rc=0
SD_FSYS_READBACK_PASS scope=original_Fsys_not_business_load
PROBE_RC=0
```

即原 `Fsys` 已经在 QEMU guest 内完成 **Mount → Open → Read → Close**，
读到 `/image_mmca` 里的 DATABASE.BIN magic。

## 1. 关键修法（harness 级）

1. **媒体插入种子**：修改 `source/services/backup-memory/core.c` 的
   `bm_seed_media()`，把 `0xf9000855/56` 从 `1` 改为 `0xffffffff`；
   构建 `a7m5_backup_memory.ko`，guest 加载时 `seed_media=1`。
   这让 `mcmnd_insmedia_arch_getinsll`（case 0xb1）报告介质已插入。
2. **padding 缓冲补丁**：文件后端（driver `0x1f=0`）的
   `PFDRV_get_padding_buffer` 原本返回 1；用 guest `LD_PRELOAD`
   提供返回 0 的实现，给 `vol+0xa6a8/+0xa6b0` 写入两块 64 KiB buffer。
   之后 `PFCACHE_InitCaches` 不再返回 1，`PFVOL_mount` 成功。
3. **路径要带盘符**：该 probe 需要 `A7M5_PROBE_SUFFIX=A:/PRIVATE/DATABASE/DATABASE.BIN`；
   只传 `/PRIVATE/...` 会得到 `Fsys_Open = 0x80000041`（name not found）。
4. 使用 `A7M5_MEDIA_DRIVER=0`（文件后端）和 `A7M5_SD_MMC_CONFIG=1`；
   `/image_mmca` 是 64 MiB FAT32 测试镜像，DB 由原 `image_mmca-rce.fat` 注入。

## 2. 证据

| 项 | 路径 / SHA-256 |
|---|---|
| 成功 run | `final/a7m5-qemu2/runtime/runs/filebe-20261111-133743-633462/` |
| probe 输出 | 同 run `sd-fsys-probe.txt` |
| 种子模块 | `.../backup-memory-impl-copy/kernel-build/a7m5_backup_memory.ko` |
| padding 观察器 | `.../sd-sidb-budget-20261111/sd-ap-observe-padfake.so` |
| 运行器 | `.../run_mmc_seed.py` |

## 3. 边界与下一步

- 这不是**无补丁原库**的自动挂载：padding 是 guest `LD_PRELOAD`，
  媒体插入是自有 kernel module seed；原 QEMU 模型未改。
- 这项修法打通的是 **文件后端 `/image_mmca`**，不是 MMC `/dev/mmca`；
  MMC 路径仍受 `/dev/mmca-char`/媒体检测限制。
- 下一步：把 padding 能力实现到 dummy/PDM 后端或 QEMU 模型，去掉
  `LD_PRELOAD`；再把自动 `sidb::Load/repair` 接到该卷。
- 未接真实相机、未写真实 SD/固件。

## 4. 真实 Fsys → `sidb::Load`（2026-11-11）

在同一修法下，用 **真实 Fsys** 调用：

```text
MCMN=2 FSYS_INIT=0 MOUNT=0 drive=A
LOAD_RET=0
SELECT_RET=1027
UPDATE_RET=1027
GOT64=0000007ff7eb59a4
```

即：

- 原 `mcmn_init`/`Fsys_Init`/`Fsys_Mount("/dev/mmca",0)` 成功，drive A；
- 真实 `sidb::Load` 通过 Fsys 读取 `/image_mmca` 里的 DATABASE.BIN，返回 0；
- 随后 `Select` 返回 `0x403`，因为该测试镜像里的 DB 记录 ID/形态不是
  `guest_fsys_load` 使用的 `0x45020001` 目标，未进入 Update；
- `GOT64` 仍是原值，不是 system，不能算 GOT 劫持。

证据：

- run `a7m5-qemu2/runtime/runs/filebe-20261111-134233-859217/`
- `guest-fsys.txt` SHA-256
  `bcc078db9f94ab299f4da8209ea708bb7b7fe7000a70dfa01a97f77c1f99c1f7`
- `guest_fsys_load` SHA-256
  `4e32fb3d9168d0607acb397cdb69d87089af5c100c27ab5999f31a14f0adea9c`
- 源码 `guest_fsys_load.cpp` SHA-256
  `88a19ed159bd90b5e4b635a710ac22433f018ccd98654f32fa73cd7bcd6ce697`

这闭合了 **QEMU 文件后端 Fsys → Load**，但还不是“镜像 DB → Update → system”。
下一步是把 guest 的 Update DB（root1/got3，按当前 base/system 回填）注入 FAT 镜像，
或让 Load 后程序按运行期 base/system 修补 DB，再跑 Select/Update。

## 5. 真实 Fsys → Load → Update/GOT → system（2026-11-11）

在同一文件后端挂载修法下，`guest_fsys_load` 现在输出：

```text
MCMN=2 FSYS_INIT=0 MOUNT=0 drive=A
LOAD_RET=0
DB_RESTORED
SELECT_RET=0
UPDATE_RET=0
GOT64=0000007ff7e78598
Uid:    0   0   0   0
Gid:    0   0   0   0
CapEff: 000001ffffffffff
FN_RET=1031 a=0 b=0
PROBE_RC=0
```

含义：

- 原 `Fsys_Mount/Open/Read` 读取 `/image_mmca` 的 DATABASE，真实 `sidb::Load` 返回 0；
- 随后测试程序把**自构造的 Update DB** 恢复到同一池（`DB_RESTORED`），
  `Select/Update` 成功，真实 `strnlen@GOT` 变为 guest `system`；
- `system` 执行 `busybox cat /proc/self/status`，取得 `Uid: 0` 回执。

关键边界：**Load 读的是镜像 DB，但 Update 用的是 Load 后由测试程序恢复的 DB**
（`DB_RESTORED`），所以仍不是“镜像 DATABASE.BIN 自身被 repair 消费”。
镜像 DB 只验证了 Fsys/Load 入口；Update 目标由运行期 base/system 构造。

证据：

- run `a7m5-qemu2/runtime/runs/filebe-20261111-134523-702985/`
- `guest-fsys.txt` SHA-256
  `7d18159fd44449c57243ef1e5fdee2ebbb1d39c8b94fab120c16e4c0e14c7007`
- `guest_fsys_load` SHA-256
  `0618c35a74497b84a65ff4686e6510c7339f06d3775e4a558a9b06a6d04c937c`
- 源码
  `cec3ba6a5d01e60d8123bd3d4fe1faa43017a41fcf1a6d53e1cc9e8b97d05bb3`

仍未闭合：

- 把**镜像 DB 本身**改成 root1/got3/当前 base 目标，并让 Update 直接消费；
- 去掉 seed 模块和 padding `LD_PRELOAD`，变成无补丁原库/QEMU 模型；
- MMC `/dev/mmca` 路径。

## 6. 镜像 DB 自身进入 Update（2026-11-11）

已生成 `image_mmca-update.fat`：FAT 里的
`PRIVATE/DATABASE/DATABASE.BIN` 本身就是 root1/got3、`recsize=0x482f9` 的 DB
（`mountdb.bin`，sha256 `9a58b3a9…`）。Load 后不再恢复整份 DB，只按运行期
base/system 修补：

- got 记录的目标 5 字节；
- header count、位图；
- got 记录 checksum、15 个位图分块 checksum、4 个 header checksum。

实测：

```text
MCMN=2 FSYS_INIT=0 MOUNT=0 drive=A
LOAD_RET=0
DB_PATCHED
SELECT_RET=0
UPDATE_RET=0
GOT64=0000007ff7e78598
Uid:    0   0   0   0
Gid:    0   0   0   0
CapEff: 000001ffffffffff
FN_RET=1031 a=0 b=0
PROBE_RC=0
```

这已去掉 `DB_RESTORED`：Select/Update 使用的是从镜像 Load 进来的
root1/got3 DB，仅运行期目标地址/count/位图被修补。

证据：

- run `a7m5-qemu2/runtime/runs/filebe-20261111-134900-416302/`
- `guest-fsys.txt` `360eab8641c364faa3f33db386bdd3ead81cd6f0b93f42199688053f55ac63d4`
- `guest_fsys_load` `196161e26dd1ffa5f1932e658804e7df359176f459eb72ecb7cd096353563384`
- `guest_fsys_load.cpp` `bb43c720032b0372191dff7b23f584e0acbe5fbe25e7ade632d029a030d5cfa1`
- `image_mmca-update.fat` `623e2c247c5cb5da273b78c6b11393e25e002880bd1bc693b4a395d2f0b1589c`
- `mountdb.bin` `9a58b3a95ee8dc69e934bf6db2f7159e66009b3e7a5a9ab78f22f9736309721f`

仍未闭合：挂载依赖 seed 模块与 padding `LD_PRELOAD`；MMC `/dev/mmca` 未通；
真实相机/真卡未接。
