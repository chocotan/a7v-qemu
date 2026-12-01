# SIDB `Update` 索引门与 root0 写链复核（2026-11-11）

目标：`final/a7m5-qemu/runtime/original-usr/lib/libmpr.so`，SHA-256
`23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a`。
方式：主机 Unicorn 原指令执行；未启动 VM、未接真机、未写设备/固件。
本轮只回答“`Select` 之后 `sidb::Update` 是否会把 root 记录送进
`ConvRecordInfo2RecordStructure → CreateStringRecord`”，不是整机链结论。

## 0. 结论

1. **root0 的旧 32B 路线到不了 `Update` 的核心写路径。**
   `sidb::Update 0x210f00` 在 `0x2110a8` 做
   `ands w23, w24, #0x1ffff`，其中 `w24 = recordInfo[+4]`（uniqueId）；
   结果为 0 时直接 `b.eq 0x211034` 返回 **`0x403`**。
   现有 `build-repair-db.py` 的 root 记录 index 0、uniqueId
   `0x45020000`，低 17 位为 0；实测 `Update` 返回 **1027 = 0x403**，
   命中只有 `Select`/`Update`，没有 `ConvRecordInfo2RecordStructure`
   或 `CreateStringRecord`。因此“repair root0 → Update → strnlen GOT”
   **不是已成立链**。
2. **非零 index 可以过门。** 把 root 放到 index 1、`Select` 用
   `0x45020001` 后，`Update` 返回 0，原指令命中
   `0x20f900 → 0x1f25f0 → 0x1f2248 → 0x1f23d0/0x1f2408`，
   说明 `Update` 确实消费了记录并进入 `sub_1f25f0/CreateStringRecord`。
3. **32B 地址载荷最初也确实被截断。** index 1、内容偏移 30 的用例中，
   `Select` 写出的 `recordInfo+0x1d8` 只剩 21 字节（`E:` + 19 个 `A`），
   `Create` 写到伪造目标的是截断后的 `A...****...` 记录，不是
   `98 25 65 f7 7f`；目标前 8 字节为 `51 5a 5a 5a ff ff ff ff`。
   内容偏移 14 的用例在 `0x1f25f0` 之后触发
   `UC_ERR_WRITE_UNMAPPED`（PC `0x60000224`），没有到 `CreateStringRecord`。
4. **新增：`Update → CreateStringRecord` 已能在伪造目标写出完整 5 字节地址。**
   把内容长度设为 `off+16`，`Select` 的输出长度为 `off+5`；取
   `off=24`，index `0x4e7e`、`recsize=0x482f9`，使
   `(u32)(idx*recsize)=0x6220548e`（32 位回绕），并填满
   `1..idx-1` 位图、让第一次 `FindNextIndex` 返回 0：
   `Update` 返回 0，命中 `0x20f900 → 0x1f25f0 → 0x1f2248 → 0x1f23d0/0x1f2408`；
   在伪造槽 `S=0x1622154b0` 的 `target64+34` 处写入
   `98 25 65 f7 7f 00`，即完整 5 字节地址 + NUL。
   **但这是伪造槽，不是真实 GOT；且记录头从 `S-34` 开始，会覆盖
   `strnlen` 前面的若干 GOT 槽；真实 GOT/触发/`system` 仍未验证。**
5. 因此当前可复用的是 **`Select` + `sub_1f25f0`/`CreateStringRecord` 的
   直接指令级写原语**，且已能经 `Update` 到达；**自动 repair 的真实
   GOT 写入仍缺“真实 GOT 可承受前驱覆盖 + 写后立即触发”这一验证**。
   这不是 root/命令执行证据。

### 5.1 真实高地址 GOT：写入与分派已通过（伪造落点）

`e2e/update_real_got.py` 把 libmpr 映射到 `0x7F2A3B4C0000`，媒体池放在
`BASE-0x61DE8000`（10 MiB，已实际映射），目标槽为真实
`BASE+0x42D4B0`。修正高地址 `gp_db[0/1]`、`gp_onmem[0/1]` 与媒体池映射后：

- `Select` 返回 0，`Update` 返回 0，命中
  `0x20f900 → 0x1f25f0 → 0x1f2248 → 0x1f23d0 → 0x1f2408`；
- 真实 `strnlen@GOT` 从 stub `80 01 00 60 00 00 00 00` 变为
  `98 25 65 f7 7f 00 00 00` = `0x00007ff7652598`，
  `slot_equals_target=True`；
- `Update` 期间 `landed` 为空 ⇒ 记录头从 `S-34` 覆盖真实 GOT 前驱槽后，
  本次 `Update` 仍正常返回；
- 随后从真实 `strnlen@PLT` 入口（`0x7f2a3b5551c0`）分派，
  PC 落在 `0x00007ff7652598`，`x0` 指向 `"id"`；落点是本次映射的
  **ret 页**，不是实际 libc `system` 执行。

因此本机指令级已闭合：
**合法 DB 记录 → Update → CreateStringRecord → 真实 strnlen@GOT 改写 →
真实 strnlen@PLT 分派到 system 地址，x0 = 命令串**。

进一步把落点换成**真实 libc-2.31**（`LC_BASE=0x7ff7612000`,
`system=+0x40598`）后，`system` 入口被执行到 `+0`/`+4`，随后在
`0x7ff76d4990` 读取 `0x18` 时未映射；期间已观察到
`svc` 中断（x8=`0x86`/`0x87`）。这是真实 libc 的入口/内部路径，
但 harness 没有内核和 loader 数据（`_rtld_global` 等未定义），
没有完成 fork/exec，也没有 `uid=0` 输出。仍未闭合的是：真实相机
libc/kernel 下的 `system()`、fork/exec 与 `uid=0` 回执。另注意 `S-34` 的记录头确实覆盖了 `strnlen` 前面的 4 个 GOT
槽；本次 `Update` 没崩，但不能据此断言真实启动下所有调用路径都安全。

## 3. 证据

| 文件 | SHA-256 | 说明 |
|---|---|---|
| `e2e/update_route.py` | `b9516dda059864e7e6e0e298835ca3ed1863573d56cd8df85b8235638daa8820` | 本轮探针；参数 `UPDATE_ROOT/OFF/IDX/WRAP/FILL/HINT/LOG` |
| `e2e/logs/update_route_root0_gate.json` | `321cd36e6cdbac8b2f98334d58dbab8ec0bef4b20b2d7d9112d94404b5eca58c` | root0 返回 0x403，无写 |
| `e2e/logs/update_route_root1_off30.json` | `75848b5f1cbb700dd65dbc9b0b9c9a6f21d6071bc75ffdb6ba3bab2d53e91baa` | root1 进入 Create，载荷被截断 |
| `e2e/logs/update_route_root1_off14.json` | `e496ab3ed9179b9f9eb8feecc8ac514d2b9a6eabea7a5452aa07d653ce6be019` | root1 在 0x1f25f0 后崩溃 |
| `e2e/logs/update_route_wrap_fill.json` | `5effb30b1ab9a1655aa2e61921f3007334135f8127772c02a88975ed75000ec4` | **root1 + 回绕/位图填充：Update 返回 0，Create 在伪造槽写出完整 `98 25 65 f7 7f`** |
| `e2e/update_real_got.py` | `28017466e367d31d51f2537ad5bb767304bca78272a79057e8fb95cc3a7a7c5f` | 高地址真实 GOT 写入/分派探针 |
| `e2e/logs/update_real_got.json` | `32bd9cf26cf5dbb1454e3f4ff5e39635ef63ce672f8054349001d053aa309e19` | 真实槽 `98 25 65 f7 7f`，Update 返回 0，PLT 落到 `0x7ff7652598`，x0=`id` |
| `e2e/update_real_system.py` | `e29f42db5b550014352e9a191142e44b71b1c1ab443a1091cbdfddd1701120d7` | 真实 libc-2.31 落点；system 入口执行到 +4，随后未映射读 0x18；观察到 svc |
| `e2e/logs/update_real_system.json` | `525bb0d539e4b864e56ed3f9bada672dff58250d824554c69c715e92a671345a` | system 入口/中断/崩溃证据 |

复现（在 `sidb/e2e`，`TMPDIR` 必须在本项目工作目录）：

```bash
TMPDIR=work UPDATE_ROOT=0 UPDATE_OFF=30 UPDATE_IDX=0x127A \
  UPDATE_LOG=update_route_root0_gate.json \
  ../../dynamic/work/.venv/bin/python update_route.py

TMPDIR=work UPDATE_ROOT=1 UPDATE_OFF=30 UPDATE_IDX=0x127A \
  UPDATE_LOG=update_route_root1_off30.json \
  ../../dynamic/work/.venv/bin/python update_route.py

TMPDIR=work UPDATE_ROOT=1 UPDATE_OFF=14 UPDATE_IDX=0x43C \
  UPDATE_LOG=update_route_root1_off14.json \
  ../../dynamic/work/.venv/bin/python update_route.py

TMPDIR=work UPDATE_WRAP=1 UPDATE_FILL=1 UPDATE_HINT=0 \
  UPDATE_OFF=24 UPDATE_ROOT=1 UPDATE_IDX=0x4E7E \
  UPDATE_LOG=update_route_wrap_fill.json \
  ../../dynamic/work/.venv/bin/python update_route.py
```

## 4. 边界与下一步

- 本轮是 **主机 Unicorn 指令级**；`GetRecordInfo`、`RepairM4Inconsistencies`、
  `Fsys_Mount`、真实 GOT 和 `system()` 均未执行；不得把 `root1_off30`
  的 Create 命中写成完整自动 repair 或命令执行。
- 下一步若要恢复自动链：需要一个 **非零 index** 的记录，其
  `recordInfo+0x1d8` 在 `Select`/`Conv` 后仍保留 32B 地址字节；同时
  `Update` 的 `recsize*index` 目标必须可映射。也可继续查 `Select`
  对 d8 的截断来源（当前观察到 35B→21B、19B→11B）。
- `sidb::Update` 的 `0x403` 门也解释了为什么 `DB-NOTES.md` 的 root0
  `select32-helper-selfcheck` 只能验证“Select + helper 直接调用”，
  不能单独证明 `Repair → Update` 已消费该记录。
