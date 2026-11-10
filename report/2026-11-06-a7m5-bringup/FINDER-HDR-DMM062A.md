# Finder HDR 控制与未实现DMM062a的负业务回复

2026-11-09，源/host/native分别记账。背景：原20a3 callback消费已过，虚拟TEE真实context/shared-memory已由原Crypt消费；`ap-batch-v79-20261109-231551` 首帧仍失败，原owner535729正常QMP0/无signals。

## 精确原断言

原链 `3a72318←3a7c8d8←3a52ba0←39da7f0` 属同步VDF send/receive、`vdf_set_finder_hdr_display()` 和 `sequence_set_finder_hdr_display::run()`。`3a7c848` 从原input读取mode：0→word0、1→word1、2→word0101，其它值走原assert。发送destination `92840747`，body tag200d/cmd0172/len10/type8001，最后两字节保存onoff/gamut；原回复12B，reply+8为status。

不是日志靠前的 `912503d0` 探针触发此原断言；其业务未调查到足够证据，不因读频或相邻关系加ACK。

在既有display authority新增slot22 `DC_FINDER_HDR_0172`，旧索引不变、总23槽。仅接收word0/1/0101，并保留既有geometry/source/owner守卫。先保存完整两字节并从authority读回，再走已有真实OSAL回复/ownership/失败回滚；不宣称物理finder或图像输出。

## DMM062a

同轮后继seq91原请求40B：`200000002a06000000000000ffffffff000000000000010000000000000000000000000000000000`，op32/unit062a。该单元尚无真实资源模型，不能把已有audio063a的缓冲冒充它。

原消费者 `appFw+3ad1120` 在 `3ad1284` 读取reply+2的signed16：负值走 `3ad128c..3ad12e4`，把输出handle设无效、地址与长度清零，返回业务错误 `-1024`，并释放reply。无需伪造一个有效内存地址来让发送返回成功。

复用既有DMM18不可用查询的完整40B负回复路径，只对op32/unit062a及原同shape字段放行。回复op8020/statusfc00（signed-1024），返回真实业务不可用；不claim lease、不递增serial、不map任何audio槽、不把全局audio服务停止或quarantine。负reply的真实传输成功与资源不可用分别记录。其它未知unit仍拒绝。

## 验证

原窗口、完整字节与摘要：`runtime/research/ee-cap-notify/next-controls/original-pins.json` / `dmm32-original-pin.json`。Source为固定原appFw SHA `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`。

host新增HDR三个合法编码、四个非法编码，旧0162/014c增加显式正例；通用真实队列、状态读回和回滚用原既有检查。同步更新CP显示调用夹具及实际命令计数23。DMM host两类负回复通过真实socket接收核定，并在之后实际成功分配原audio063a，验证没有污染slot0或stopped。

第一次集中host失败是旧 `new_success()` 只认识10/20/776三个固定分支，将新HDR误作776B，另一个旧辅助分支把所有未知slot当async gate。原失败日志保留在display builder logs与 `batch-finder-dmm-v1.log`；已改为读请求编码长度、明确区分gate/HDR，并继续原完整断言。第二次集中构建通过display普通/sanitizer和kernel编译，但CP集成辅助断言仍固定receiver_frees=20，新命令真实增加一笔reply使该断言拒绝。已改为独立CP replies+display replies的实际和，并保留原失败。第三次18条集中命令全部通过，pytest **430 passed / 30 subtests passed**；普通、ASanUBSan、跨模块与原内核编译均通过。新的原AP轮次正在运行，动态消费和LCD结果未取得前保持false。
