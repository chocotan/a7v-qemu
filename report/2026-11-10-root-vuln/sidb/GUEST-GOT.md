# M5 QEMU guest：真实 GOT → `system()` 执行（2026-11-11）

范围：本地隔离 A7M5 QEMU guest（`app=True, minimal_sd=True`，虚拟 SD 只读/一次性副本）；
未接真机、未写真实 SD/固件。**本文件记录的是 guest 内的 GOT 分派与
`system()` 语义验证，不是“SD 卡自动 repair → root”的整机链证据。**

## 0. 结论

在 M5 QEMU guest 中，测试程序：

1. 加载真实 guest `libmpr.so`；
2. 直接把 `strnlen@GOT` 写成 guest libc 的 `system` 地址；
3. 调用 `libmpr+0x1f2a78`（首条语句为 `strnlen`），命令串为
   `busybox cat /proc/self/status`；
4. 真实 guest `/bin/sh` 执行了该命令，输出：

```text
Uid:	0	0	0	0
Gid:	0	0	0	0
CapEff:	000001ffffffffff
```

程序随后正常返回（`FN_RET=1031`、`GG_RC=0`），未崩溃。

这证明：

- guest 的真实 libc `system()`、`fork/exec`、`/bin/sh` 和 `/proc` 路径可用；
- GOT 槽写入到 `system` 后，真实内核环境下能取得 **root 命令回执**；
- **但** 本测试是测试程序自己写 GOT，不是 `sidb::Update`/卡上 DB 自动触发，
  不能据此把“SD 卡 → root”标成已确认。

## 1. 证据

| 项 | 路径 / SHA-256 |
|---|---|
| QEMU run | `final/a7m5-qemu/runtime/runs/guest-got-20261111-130232-513477/` |
| console（含 Uid/Gid/Cap） | `console.log` SHA-256 `d8d2923ae7bb172a7a2ea387cab4e84527a6716191c9b6745fa52cfe4585ab74` |
| run JSON | `guest-got.json` SHA-256 `4384160e945b91dca4f5d11136823638fea1881031be91da3de06c7cb2ef837a` |
| 测试二进制 | `runtime/research/sd-sidb-budget-20261111/guest_got_system`；`f14f8f1d9255614a8061d27f48e23e20545139a1edaf01325a521aeef88911f0` |
| 源码 | `.../guest_got_system.c`；`0f3d72def9e99e2cdb2680655de1463f02d4c230acf0678a94a12084222d6a44` |
| 运行器 | `.../run_guest_got.py` |
| 启动器 | `Guest(app=True, minimal_sd=True, sd_image=sd-1g-two-partition-rce.img)` |

关键输出（节选）：

```text
GOT_SYSTEM_BEGIN
DLOPEN_OK
BASE=0x7ff73ea000 SYSTEM=0x7ff7e99598
GOT_WRITTEN
Name:   busybox
Uid:    0   0   0   0
Gid:    0   0   0   0
CapEff: 000001ffffffffff
FN_RET=1031 a=0 b=0
GOT_SYSTEM_END
GG_RC=0
```

## 2. 与 `UPDATE-GATE` 的关系

`UPDATE-GATE.md` §5.1 已在主机 Unicorn 上证明：

```text
DB → sidb::Update → Conv → CreateStringRecord → 真实 strnlen@GOT 改写
  → 真实 strnlen@PLT → system 地址（x0="id"）
```

本文件补的是 **guest/真实内核下的 system 语义**，但入口仍是测试程序直接写 GOT。
下一步应把 §5.1 的 `Update`/DB 部分搬进 guest，或在 guest 中加载卡上 DB；
只有那样才能把“自动 repair → system → root”写为整机链。

## 3. 边界

- guest 进程本身已是 root；本测试验证的是 **GOT 劫持后的 system 执行**，
  不是权限提升。
- 测试程序直接写 GOT，不经过 SD 卡、Fsys、SIDB Load/repair 或 `Update`。
- 虚拟 SD 是一次性副本；未接真实设备、未写真实卡。
