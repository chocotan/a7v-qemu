# M5 QEMU guest：`Update → CreateStringRecord → 真实 GOT → system`（2026-11-11）

范围：本地隔离 A7M5 QEMU guest（`app=True, minimal_sd=True`，虚拟 SD 一次性副本）；
未接真机、未写真实 SD/固件。**测试程序在 guest 内构造 DB、设置 SIDB 状态并直接调用
`sidb::Select/Update`；这不是 SD/Fsys 自动 repair，也不是整机自动链。**

## 0. 结论

测试程序在 guest 内：

1. 加载真实 `libmpr.so` 及依赖；
2. `mmap` 10 MiB 池在 `libmpr_base-0x61de8000`，按与主机 harness 相同几何构造
   DATABASE（root index 1、got index 3、`recsize=0x482f9`、`idx=0x4e7e`、
   32 位回绕到真实 `strnlen@GOT`）；
3. 设置 `sidb::gp_db/gp_onmem/g_dbStatus/g_msidconv`；
4. 调用真实 `sidb::Select(0x45020001)` 和 `sidb::Update`；
5. `Update` 返回 0，真实 GOT 变为 guest `system` 地址；
6. 调用真实 `libmpr+0x1f2a78`，其首条 `strnlen` 分派到 `system`；
7. `system("busybox cat /proc/self/status")` 真实执行。

关键输出：

```text
BASE=0x7ff6875000 SYSTEM=0x7ff7e99598
SELECT_RET=0
UPDATE_RET=0
GOT64=0000007ff7e99598
Uid:    0   0   0   0
Gid:    0   0   0   0
CapEff: 000001ffffffffff
FN_RET=1031 a=0 b=0
GG_RC=0
```

这补上了主机 Unicorn 的 `Update` 证据与 guest `system/root` 语义之间的桥：
**真实 guest 内，由 `sidb::Update` 驱动 `CreateStringRecord` 改写真实
`strnlen@GOT`，再经真实 `strnlen@PLT` 取得 `Uid: 0` 命令回执。**

仍不是“插卡自动 root”：DB 和 SIDB 状态由测试程序提供，`Fsys`/卡上
DATABASE.BIN/媒体加载没有参与；`Update` 的 `S-34` 前驱覆盖在 guest 内成功，
但整机自动 repair 未验。

## 1. 证据

| 项 | 路径 / SHA-256 |
|---|---|
| QEMU run | `final/a7m5-qemu/runtime/runs/guest-update-20261111-130828-444943/` |
| console | `console.log` SHA-256 `6d5ae571fd576673786844ebbf5c5024ea906de398ef948d3409aef4239dd821` |
| run JSON | `guest-update.json` SHA-256 `0cb9e62b08248131d60c7887d6d3ef3f6e5f7f25cf7e5532f89aa9b8c9312783` |
| 测试二进制 | `runtime/research/sd-sidb-budget-20261111/guest_update_exploit`；`d9193b0880258f0222302b3dd387e24e63a8f21480951df9b0d718088945e206` |
| 源码 | `.../guest_update_exploit.c`；`e91c44c35f8cac07baae43720d763d7afb1bc4445b13e90695a52fcdfb64b875` |
| 运行器 | `.../run_guest_update.py` |

## 2. 与直接 GOT 测试的区别

- `GUEST-GOT.md`：测试程序直接写 GOT；只证明 guest system/root 语义。
- 本文：改由 `sidb::Select + sidb::Update` 的真实路径写 GOT；
  DB、SIDB 全局状态和调用入口仍由测试程序提供。
- 尚未：`Fsys_Mount/Open/Read`、`sidb::Load`、自动 repair、卡上 DB 消费。

## 3. 边界

- guest 进程本来已是 root；本测试验证的是 **Update 驱动的 GOT 劫持后的 system 执行**，
  不是从非 root 提权。
- 测试程序自行构造 DB 并设置 `gp_db/g_msidconv/g_dbStatus`；不能写成
  “插卡即 root”。
- 虚拟 SD 仅用于启动 guest；DB 未从卡读取。

## 4. `sidb::Load` 尝试（历史负结果，已由后续成功修正）

尝试在 guest 内用 C++ 测试程序加载真实 libmpr、设置 Fsys stub，再调用
`sidb::Load` 后接 `Select/Update`。程序在打印 `BASE` 后、到达 `POOL`/`Load`
之前崩溃：

```text
GUEST_LOAD_BEGIN
PRE ... OK
BASE=0x7ff6a0a000 SYSTEM=0x7ff7e99598
SEGV (PC=0x7ff6c18a6c)
DABT (lower EL) (0x92000007) at 0x7f95658b04
```

`PC - BASE = 0x20ea6c`，位于 libmpr；`sidb::Load`、`Select`、`Update`
均未执行。失败点在 C++/预加载/构造阶段，尚未定位到 Fsys 或卡内容；
因此本轮不能把 Load/自动 repair 记为已尝试通过。

证据：`runtime/runs/guest-load-20261111-131354-858217/console.log`
`36109fc4a5dbce16b103ea7a97a138d105341b5ec8c183edd4bfcbbf0bb3304c`；
探针源码 `guest_load_exploit.cpp` `f6a41f3b…`，二进制 `206080c8…`。
一次性 `sd-card.img` 已删除，console 保留。

后续成功记录见 [GUEST-LOAD.md](GUEST-LOAD.md)：改为小 DB 先 Load、再改 count/位图供 Update，`LOAD_RET=0`。
