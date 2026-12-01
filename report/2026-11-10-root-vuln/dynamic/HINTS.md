# 主会话给动态验证 worker 的补充（省时提示）

## 已核实：溢出目标是栈，不是堆

`0x336f94`（`getAreaMultiList`），`a1 != 0` 分支：

```asm
337044  mov  x21, x2            ; x21 = a2 调用方缓冲
337048  mov  w1, #0
33704c  mov  x2, #0x1cc
337050  mov  x0, x21
337054  bl   memset             ; 清调用方缓冲
337058  add  x23, sp, #0x58     ; x23 = 本函数栈缓冲
33705c  ldr  x0, [x22, #16]
337060  mov  w1, w20
337064  bl   0x33399c
337068  mov  w20, w0
33706c  mov  x2, #0x1cc
337070  mov  w1, #0
337074  mov  x0, x23
337078  bl   memset             ; 清栈缓冲
33707c  ldr  x0, [x22, #16]
337080  mov  w1, w20
337084  mov  x2, x23             ; ← 传给 0x33448c 的是栈缓冲
337088  bl   0x33448c
...
3370f0  mov  x1, x23
3370f4  mov  x0, x21
3370f8  mov  x2, #0x1cc
3370fc  bl   memcpy             ; 成功后才回写调用方
```

栈帧：`sub sp,sp,#0x230`；`stp x29,x30,[sp]`；canary 存 `[sp,#552]` = `sp+0x228`。
缓冲 `sp+0x58` → canary 偏移 `0x1d0`。**返回值/保存寄存器在 canary 之上**，所以必须先踩 canary。

## `0x33448c` 的外部调用清单（全部 9 个，便于 stub）

| 目标 | 用途 | 建议 stub |
|---|---|---|
| `0x32b624` | 日志 | no-op（返回 0，保留 x0） |
| `0x32b6b4` | 日志 | no-op |
| `0x331234` | 取 iref/dimg refcount | hook 返回给定 count（报告中说明） |
| `0x3333a4` | 取 extent | hook 填给定 offset/length 并返回 0 |
| `0x334358` | 取 image info | hook 返回给定值 |
| `0x333b0c` | 取 unit 信息 | hook 返回给定值 |
| `memset@plt 0x8ee30` | — | 真实实现或 stub |
| `0x8f860/0x92ee0` | mutex lock/unlock | no-op |
| `__stack_chk_fail@plt 0x8ddb0` | — | 记录并停机 |

## 二级路径的初步推算（请用原指令核对）

`0x33a02c`：`a2 = sp+0xb8`，canary 在 `sp+0x338`，偏移 `0x280`。
`0x32a158` image[3] 分支：`v8 = (unsigned long*)&a2[0x76]` → 字节偏移 `0x1d8`，步长 `0xc`（写 8B + 4B），
循环上界 `*(unsigned int*)&a0[0x6b]`。`0x280 - 0x1d8 = 0xa8`，`0xa8 / 0xc = 14`。
**推测 count=15（i=14）命中 canary，而不是前一轮报告的 39。** 请核对并给出正确数字。

## 报告分层要求

- `orig-geometry`：原指令静态推算
- `harness`：unicorn 跑原指令、但外部依赖被 stub/hook
- `vm/device`：完整环境（若未做到要写“未到达”+最远一步+日志）
