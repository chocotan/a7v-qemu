# M5 QEMU guest：`sidb::Load → Select/Update → GOT → system`（2026-11-11）

范围：本地隔离 A7M5 QEMU guest；测试程序在 guest 内加载真实 libmpr，
用测试提供的 **Fsys stub** 让 `sidb::Load` 读取内存 DB，再走真实
`Select/Update` 和 guest `system()`。未接真机、未写真实 SD/固件。

## 0. 结论

guest 测试程序输出：

```text
GUEST_LOAD_BEGIN
BASE=0x7ff6a0a000 SYSTEM=0x7ff7e99598
LOAD_RET=0
SELECT_RET=0
UPDATE_RET=0
GOT64=0000007ff7e99598
Uid:    0   0   0   0
Gid:    0   0   0   0
CapEff: 000001ffffffffff
FN_RET=1031 a=0 b=0
GUEST_LOAD_END
GG_RC=0
```

已成立：

- 真实 guest `sidb::Load` 接受程序构造的 DB，返回 0；
- 真实 `sidb::Select`/`sidb::Update` 继续执行；
- `Update` 经 `CreateStringRecord` 改写真实 `strnlen@GOT`；
- 真实 `strnlen@PLT` 分派到 guest `system`，取得 `Uid: 0`。

## 1. 重要限制

这不是“卡上 DATABASE.BIN 自动进入 Fsys/Load/repair”：

- DB 由测试程序在 guest 内存中构造；
- `Fsys_Open/Read/Close/FindFirst/...` 是测试程序提供的符号 stub，
  不是原 `/dev/mmca` 或原媒体层；
- 为同时通过 `Load` 和 `Update`，程序先以 `count=3` 的小 DB 调用
  `Load`，成功后再把 header `count` 改成 `0x4f7e`、填位图，供
  `CreateStringRecord` 的 `FindNextIndex` 选择 `idx=0x4e7e`；
  这个“Load 后改 DB”是 harness 操作，不是卡上文件的真实形态；
- 未走 `mpr::RepairM4Inconsistencies`、`Fsys_Mount` 或卡上路径。

所以该结果闭合的是 **Load→Update→system 的 guest 逻辑与 root 回执**，
不是自动 SD 链。

## 2. 证据

| 项 | 路径 / SHA-256 |
|---|---|
| QEMU run | `final/a7m5-qemu/runtime/runs/guest-load-20261111-131628-738796/` |
| console | `console.log` `21a0242c2e4410692e8c6766f580b0854150e15eaa5888c1a76feabd15933e86` |
| run JSON | `guest-load.json` `9a2ea3a13a9f94382ca949c9494971af8ccf592d828b10f34d9b9f7bc121b675` |
| 二进制 | `runtime/research/sd-sidb-budget-20261111/guest_load_exploit` `91096250bf6bf21a29c8fb1eceb59b6963c30500e7548fdabe098dd95dcd4647` |
| 源码 | `.../guest_load_exploit.cpp` `82d93839ad4874e1b84296874796a2059d224ad82279486dcb8fb59ac35a2fa5` |
| 运行器 | `.../run_guest_load.py` |

## 3. 与前一版负结果的关系

早先 `GUEST-UPDATE.md` §4 记录的 `libmpr+0x20ea6c` 崩溃，原因是
**Load 遍历了为大 `FindNextIndex` 填充的 `count=0x4f7e` 位图/记录，
越过 10 MiB 池**。本轮改为小 DB 先 Load，再改 count/位图供 Update，
该崩溃消失。前一负结果保留为失败记录，不推翻。

## 4. 原 Fsys 的 media-insert/notify 复核（只读，2026-11-11）

针对“QEMU 插卡/热插拔是否足够”，复核了 M5 `libInfraFsys.so`：

- `pdm_disk_notify_media_insert 0x5ea64`：
  只做 `disk[408]=1` 和 `disk[472]` 序号递增，**不创建 PDM 表项、不注册 PFVOL 卷**；
- `pdm_disk_notify_media_eject 0x5ea0c`：
  只清 `disk[408]`、递增序号并调用 `pdm_part_notify_media_event(2)`；
- `PFVOL_GetVolumeFromDrvChar 0x8bf44`：
  只是按盘符取静态卷数组指针，不能补出未注册的卷。

因此：

- **仅让 QEMU 在运行中插入 SD 卡，或仅调用 `pdm_disk_notify_media_insert`，
  不会让原 `Fsys_Mount("/dev/mmca")` 变成成功**；还需要 PDM 表项/媒体驱动
  上报和 PFVOL 卷注册。
- 当前 `Fsys_Mount` 的 `0x80010002`/`0x80000000` 仍不能用“插卡”单独解释或修复。
- 本轮为只读反汇编结论，未启动 VM、未修改卡/固件。
