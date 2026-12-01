# QEMU/M5 SIDB scripts

这些脚本对应 `sidb/QEMU-MOUNT.md`、`GUEST-LOAD.md`、`UPDATE-GATE.md` 的结果。
原始验证在 `final/a7m5-qemu2` 工作副本内完成；原 `a7m5-qemu` 未改。

## 文件

| 文件 | 用途 |
|---|---|
| `guest_got_system.c` | guest 直接写 GOT → system 的验证 |
| `guest_update_exploit.c` | guest 内构造 DB、Select/Update → GOT → system |
| `guest_load_exploit.cpp` | Fsys stub + 小 DB Load，再 Select/Update |
| `guest_fsys_load.cpp` | 真实 Fsys 读镜像 DB，运行期修补 target/count 后 Update |
| `sd-ap-observe-padfake.c` | 文件后端 `PFDRV_get_padding_buffer` 覆盖 |
| `build_mount_db.py` | 生成 root1/got3 的 10 MiB 镜像 DB |
| `inject_mount_db.py` | 把 DB 原位替换进测试 FAT 镜像 |
| `run_guest_got.py` / `run_guest_update.py` / `run_guest_load.py` / `run_guest_fsys.py` | guest 运行器 |
| `run_mmc_seed.py` | 文件后端 + seed 模块 + Fsys 探针 |
| `guest_id.py` | guest 基础环境检查 |
| `seed-media-0xffffffff.patch` | seed 模块把 `f9000855/56` 改为 `0xffffffff` |
| `guest-fsys.txt` | 成功 run 的 Fsys/Load/Update/GOT/system 输出 |

## 复现顺序

1. 在 `a7m5-qemu2` 内构建 guest 探针：
   `bash build_guest_probes.sh`
2. 生成 DB：
   `python3 build_mount_db.py` → `mountdb.bin`
3. 以测试 FAT 为基础生成镜像：
   `python3 inject_mount_db.py <base.fat> <old DB> mountdb.bin image_mmca-update.fat`
4. seed 模块按 `seed-media-0xffffffff.patch` 修改并重建。
5. 运行：
   `A7M5_MEDIA_FILE=.../image_mmca-update.fat A7M5_OBS_SO=.../sd-ap-observe-padfake.so python3 run_guest_fsys.py`

## 诚实边界

- 挂载依赖 guest seed 模块和 padding `LD_PRELOAD`，不是无补丁原库。
- 当前是文件后端 `/image_mmca`，不是 MMC `/dev/mmca`。
- `guest_fsys_load.cpp` 在 Load 后按运行期 base/system 修补 target/count/位图；
  镜像 DB 是 root1/got3，但不是“完全不做运行期修补”。
- 没有真实相机、真实 SD 或固件写入。
