# 无断言、无首帧：原 20a3 future 等待

2026-11-09。运行 `ap-batch-v79-20261109-205059` 已越过此前的启动控制与有线网络配置错误，原 AP 没有 SIGABRT/exception，但90秒首帧验收超时，`A7M5_DISPLAY_COMPLETED=0`。不能把无异常或display provider已attached记为主页/MENU通过。

## 现场

`frame-timeout-threads.txt` 的原 `SeqQueueCommon` TID542 在 futex 等待地址 `5555e1bc40`，SP=`7fb9a3df50`。该地址的原数据是 C++ future 状态，不是已证实的 pthread mutex；仅凭 `wchan=futex_wait_queue_me` 判断锁死锁是错误的。网络TID548另在原OSAL semaphore等待，属于另一条线程，不把它当Common等待根因。

主会话对保全4GiB RAM做离线只读解析，先用固定原 `appFw+35d9330` 的64B代码指纹定位实际物理页，再由三个层级的原PTE反向寻找页表，并以前向页表walk读回同一原指纹。只得到一个通过的user root：`224447000`。原A7M5物理RAM基址=`200000000`。随后按 `/proc/434/maps` 精确读原用户SP附近的RAM，既未运行guest调试器，也没有修改页表、mutex/future或通知缓存。

相关函数返回地址沿实际单调递增的frame-pointer链可见：

```text
3683604  C++ _M_futex_wait_until 返回处，等待 shared future 完成
3ac5f8c  原 read_notify_ee_cap_val 的 await helper 返回处
3a5e010  原 wrapper
35d9988  原 sequence_boot::run 调用后位置
37f75c4  原 sequence executor
3c78db4  原 worker
```

中间另有仍留在栈上的 `3ac593c`（new调用返回）和 `3ac5f7c`（注册返回）等历史候选，不能将扫描到的所有代码指针串成完整调用栈。原指令进一步核对：`3ac5f68`构通知key20a3，`3ac5f78`注册，`3ac5f88→3aad958→36835a8`等待，`3ac5fa4`注销，再读cache返回。

## 原消费者已闭合的内容

原callback块 `3aaec84..3aaed38` 从实际消息 `+8` 读byte。wire0→cache1、wire1→cache2、其它→cache0；写入原 `9de40e0`，并按消息+2的通知ID查promise、复制实际消息数据、调用原future完成及cleanup。原cache当前仍0，等待未完成。

这只证明AP消费合同与当前阻塞。不能从“没有真实电池/没有真实图像”猜wire0/1，不能写cache或把promise置完成，不允许手工发一条无源通知当原CP执行。下一步须独立绑定A7M5原CP生产者、值的来源和发送时序；A7C2的旧地址/历史不能直接移植。

## 工具、证据与复现

离线研究工具 `runtime/research/no-frame-userstack.py` 使用Python标准库mmap/struct，只读原RAM。内置合成3级页表walk与unmapped拒绝selfcheck；本次真实恢复的root、原ELF SHA、64B指纹SHA、栈二进制与候选归属在原run `offline-user-stacks.json`、`user-stack-542.bin` 等文件。原RAM/用户栈可能含私有数据，不进公开产品包。

```sh
cd final/a7m5-qemu
python3 -B runtime/research/no-frame-userstack.py \
  runtime/runs/ap-batch-v79-20261109-205059
```

第一次解析混入bootin的重叠地址映射、网络栈固定读8192B越过其映射边界，原输出保留在 `runtime/research/date-probe-history/offline-no-frame-stack.log`。已修为仅im进程section、按真实VMA边界读取；第二次同一RAM解读在 `offline-no-frame-stack-v2.log`，没有重跑VM。后继仅增加单调frame链字段的工具修订须以实际新输出为准，不回写原tool log。

Evidence→Finding→Path：原线程snapshot与原RAM/PTE→确认Common的source-bound future等待→原AP await/callback代码确认20a3语义→调查原CP生产、建立真实有限模型和事件lease→原AP实际消费、LCD内容再验。当前只到前三步，主页/MENU/拍摄均未通过。
