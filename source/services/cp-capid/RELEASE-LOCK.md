# 403d release-lock 请求受理

当前候选源码为 CP v11。缺省 `release_profile=disabled`；显式 `virtual-ui-release-lock-accept-v1` 只接本机 UI 的 `90040193 / type5 / cmd403d / mask8000 / on1`。它实际更新新受控请求 manager 的共享 requested word，并在真实库存、身份和读回守卫通过后，按原协议投递12B回复。资源仲裁、maintenance、15个原 release slot 的状态和资源完成保持未实现／pending。

这是主页/MENU启动的有限功能模型。原 TC 参数操作已在v56实际完成；v56在本403d请求处由原AP报错，LCD完成计数仍为0。v57现已实际消费本受理事务并进入下一401c请求；LCD仍为0，没有主页截图。

## 原协议与受理边界

v56保存RAM里的真实请求为：

```text
metadata: source80020002 -> destination90040193
16B: 05003d40020000800080000001000000
+0 u8 type5; +2 u16 cmd403d
+4 u32 opaque cookie80000002
+8 u32 mask8000; +12 u8 on1
```

原M5 handler `b6ed40e` 先对共享 requested 做 OR，再读原 `L+1d`。该字段已知为零时，在查询 `L+1c`、修改 suppression 和运行仲裁之前，即可调用原 writer `b6f0d12` 发送 `f000`。所以这里的成功只表示这个协议阶段的请求受理；不能据此声称全部资源已释放。源合同及32个原窗口／43条关键指令核验见 `runtime/research/cp-403d/`，不使用相邻机型地址或15槽的猜测初态。

新 manager 明确创建 requested0、suppressed0、effective0、ack-deferred0和空cookie tag，并核实际写读。该初态来自本显式虚拟配置；没有恢复原CP constructor或物理ASIC历史。hold和other状态保持未知，原15槽不赋零，不生成d008/d00a，不清AP缓存，不通知原condition variable。已有owner的words不能被重新创建覆盖。

原形状回复：

```text
metadata: source90040193 -> queue80020002
12B: 01003d400200008000f00000
+0 type1; +2 cmd403d; +4 original cookie; +8 statusf000
```

原writer未显式写reserved byte1；本模型将自己分配的回复该字节清零。cookie回送是原协议关联字段，状态结果来自实际受理事务。

原AP `3aadd08` 用 `osal_rcv_msg_tmo(80020002,...,-1)` 接收，按真实source和command寻找注册promise；原typed waiter复制12B后调用 `osal_free_msg`。provider只投递真实消息，未替换promise、等待器或原输入。主已从v56实际对象和原页表／指令／vtable核本次enum2，故不恢复未走enum1分支的40a5／本地wait。

## 实际库存守卫

受理前和发布前都核：

- 当前真实TGID、完整actor的exec/mm/leader/start字段、CP/MP owner、instance generation和同一stream2 lease；请求metadata再读取，与16B原body逐字节比较。
- CP表已ENABLED／published，producer和borrower计数均0；真实表头为 `{1024,1023,1023,1023,0}`，全16,384B records分块做两次实际读取，所有字节均为0。
- 实际MP稀疏注册表、原source identity、同一control owner、双读control无pending action；实际no-frame reader两读，核resource自指针、revision、8B payload和known bitmap，available_frames及held_buffers均0。
- 稀疏模型7/10/11/12为已注册；0/1/6按原构造的零payload定义为ABSENT；其它为UNREGISTERED。UNKNOWN、错误presence、附加producer、源变化、在途工作、借用者或非空record均拒绝。

这些是本显式受控库存的事实，不能替代原15个release slot的idle证明。主已对v56保存RAM作上述库存前置复核，见 `main-v56-inventory.json`；那份离线核验不表示新运行期guard已经执行。旧模块未保留 `cp_mp_state` 完整DWARF，布局探针仅使用已保全的v56冻结头，AArch64 LP64编译后逐字段核对其它8种原模块已有完整布局；不套用当前v11布局。早期工具对缺完整DWARF、初始化magic和ABSENT误判的断言失败未改动guest，最终脚本按实际源合同修正。

## 事务与所有权

`release_lock.c` 与native共用。真正的requested OR与独立完整u32读回、effective计算完成后，记录 `arbiter_pending=maintenance_pending=1`；`resource_completed=0`，hold/other仍未知。v14接入并已由v60实际消费原`on0`：同owner requested做BIC8000、完整读回及effective更新，回复原cookie f000；该清除在已知0上也是identity，原代码没有额外持锁前置。这不表示原资源已释放，on0后的L+1e清理／仲裁／maintenance仍pending。保存队列的七对象只产生条件候选wire，未由原VM实际发送；mask4000/200000、CP source90030001及on>1不扩白名单。原36窗／111pins/源导出情景见 `runtime/research/release-lock-variants/`，主独立三份原资产／原窗/on0指令/census核验为 `main-verification.json`。工具修字段／地址的多轮失败stdout/stderr保留，不改原run。`accepted`、`reply_enqueued` 和 `request_retired` 分别计数。

回复使用原allocator／metadata／source setter／send。原request仅在入队后按原qid释放；AP队列取得reply所有权后，provider不再释放或重发。发布前失败恢复自己的word前像，保留caller输入；不可信分配、alias或不明释放记uncertain。发布后失败保留已发布状态和非零rc，不回滚已可见消息。

固定queue80020002的原blocking receiver会被原OSAL stat第二字计入，故沿用已核同M5原OSAL的形状：`async<=1`、无broadcast／sync，queued与async不同时非零。原stat失败返回真实rc；不清旧队列、不改等待时间。形状不能识别callback身份，也没有queue owner pin；边界仍是本机隔离profile、固定原目标和完整actor／资源守卫。CAP、HDMI、CEC等其它队列guard保持各自合同。

所有错误保留返回码、原字节、真实分配／send／free、发布和rollback状态。native诊断额外分开记录库存／metadata／interrupt／native stat／shape结果，未采样不当作成功。模块常驻到整个VM正常QMP退出，不提供不安全卸载。

## 构建与验收

只启用本受理profile还不够：内容门要求显式MP sparse和display profile；MP已有audio／HDMI／真实资产及同代lease前置保持。原源码/ko/newc/内核/DTB/普通EXPORT_SYMBOL检查不放松。

统一入口仍是 `python3 -B tools/a7m5_batch.py build`，集中完成全部已知修改的构建、host/ASanUBSan、内容门与回归后，再运行一次 `python3 -B tools/a7m5_ui_accept.py`。必须由原AP消费、状态读回、原LCD像素和MENU返回证据验收；资源完成、物理CP历史、拍照录像、WBI和fullboot仍未验证。

v57 `ap-batch-v57-20261108-025037` 已实际完成：requested/effective8000、accepted/enqueued/retired各1、inventory2、真实noFrame读4、CAP record读取65536B；原queue0/1/0/0，native stat／shape／metadata／inventory／interrupt／send／request-free全0。主按实际v11模块、原loader布局、DWARF和保存RAM页表核同这些字段；hold／other仍unknown，arbiter／maintenance仍pending，resource_completed0。原AP越过f000检查进入401c，不将未独立采样的AP reply-copy/free每条边标记通过。

同批统一16命令、28newc、411pytest／30subtests通过；CP O2与ASanUBSan各14,804,431断言，MP各40,563与59次host真实socket接收free，kernel普通UND及2KiB frame门通过。主接线第一次用错profile宏的147编译错误保留，修现有MPS_SPARSE_PROFILE后通过。有限独审0开放mustfix，pending范围与主SHA复核在 `runtime/research/release-accept-review/`，不作为全工程审查结论。

新的401c 24B参数是后继独立缺口；原完整body从kernel保存包和AP producer栈交叉核同。原v57四GiB SHA3570c796…d1dc7d1、owner2118228原QMP0／无signals／退出由主核收，精确模块／源码／receipt保全 `prechange-v57/`。总账为 `validation/batch-v57-original-ap.json`。
