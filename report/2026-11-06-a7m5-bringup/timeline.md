# 调查时间线（2026-11-06）

时间为本地主机时间，旧失败记录不回填成成功。

| 时间 | 事件 | 证据 |
| --- | --- | --- |
| 22:08–22:15 | 读取 A7C2/A7M4 框架与 `dev.tar`；确认 A7M5 是 CXD90201 / Linux 5.15；建立独立导入器 | `runtime/prepared/manifest.json`、`runtime/research/kernel/main-evidence.json` |
| 22:19–22:21 | 根据用户补充下载 Sony Ver.2.00 的全部 60 个公开源码包；独立核对页面 URL、大小与摘要 | `validation/source-downloads.json`、`runtime/source-sha256-check.log` |
| 22:20 | v1 在 QEMU 设备前置拒绝：最简配置缺 generic loader | `runtime/runs/20261106-222058-760425/` |
| 22:23 | 补 generic loader 后 v2 无串口输出，30 秒超时，正常 QMP quit / rc0 | `runtime/runs/20261106-222328-604949/` |
| 22:25 | v3 新增 QMP CPU 诊断：PC=0x200、EL1h、X5=0xf4100000，与原入口 timer store 相符 | `runtime/runs/20261106-222523-580868/failure-cpu.json` |
| 22:29–22:30 | 加入口寄存器窗口与 UART 别名；v4 触发 QEMU DEVICE 类型断言，原 rc=-6 保留 | `runtime/runs/20261106-223003-489375/` |
| 22:33–22:35 | 采纳独立审查的 4 项生命周期问题并集中修复；13 项 host 回归通过。首个新增 mock 缺 DTB fixture 的失败保留在会话输出，补 fixture 后通过 | `tests/test_runtime.py`、`runtime/host-tests.log` |
| 22:36–22:37 | UART 改为显式创建并由 machine 持有，补对象与地址空间检查；三个原 ext2 只读 e2fsck 均 rc0 | `source/qemu-a7m5.patch`、`runtime/ext2-checks.json` |
| 22:39 | v6 原 kernel 已完成 Linux / GICv3 / ARM timer / initcall，开始执行 /init，因 console 未注册导致 init 退出 panic | `runtime/runs/20261106-223923-372874/` |
| 22:42–22:43 | fakeroot 为 CPIO 写入真实字符设备；v7 原 DW UART 仍 probe=-2，按官方源码定位到 mandatory reset，异常监视器失败保留 | `runtime/runs/20261106-224249-903815/` |
| 22:53–22:55 | 完成 id4/5 有限 LIN reset、真实 UART reset 回调与稀疏只读 DW 能力窗口；无 kernel 的 4 项入口/alias、33 项 UART 读回及正常 QMP 退出通过 | `runtime/qemu/board-smoke-bysj2ast/result.json` |
| 22:56–22:57 | v8 原 LIN / DW UART probe0；root shell UID/GID 各四个0、RAM 写入内容比对与删除、命令rc0、QMP quit0，主独核 owner3556876 已退出 | `validation/kernel-boot.json`、`runtime/runs/20261106-225653-552757/` |
| 收尾复验 | 集中 host14项与下载器自检再次通过；原 dev.tar SHA仍为最初值，更新阶段矩阵，未重跑已过原内核 | `validation/host-tests.json`、`validation/status.json` |
