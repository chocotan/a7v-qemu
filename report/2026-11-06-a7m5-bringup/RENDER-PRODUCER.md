# 原绘制已走到GPE生产者，worker/LCD尚未消费

2026-11-10。原正常键注册已修，`040400`实际原媒体2事件+ENTER/MENU六边沿、scr0076→dlg_med016；LCD仍无帧。当前源/运行结论不能再写为未走App重绘体、所有widget隐藏、尺寸0或dirty从未形成。

## 原运行证据

- `030733`按单调FP/原callee-save恢复draw计数4172；`040400`同法1710。原`1955bac`每次1954e50后才递增X24，采样flags3/2只是idle时点，不否定之前实际绘制。
- `040400`唯一页表root27e23c000。原WidgetSystem8Layer、可见树35节点，原GraphicsEngine的Screen元素8个、7可见；所有光栅元素共109。父子/循环/深度/计数有源布局和界限验证。背景与文字/图标有640×480、600×280、600×118等真实几何，86个Node clip均启用且正常clip数据可读。15个Sprite背景实例有alpha255、1个640×480segment，不是假造纯色画布。
- `041804`原libObj四hardware breakpoints，原16B loaded machine code逐字核同，实际看到dirty返回**1**、原Screen draw7次、element render11次。32事件结束，原无assert，全部断点移除/debugger实际detach后owner3568063正常QMP0/无VM信号/退出。末态dirty0不是首次入口根因。
- `042034`另四处**变换之后**的hardware points：13次nonempty原clip、13次Node draw、1次原Sprite draw目标**17ecdc**；包含原640×480有效交集，FrameBuffer draw原返回1。早期view Node的pre-transform缓存0随后会更新，不能由函数入口前缓存0说变换失败。owner3569271是否具体值以原shutdown.json为准，正常QMP0/无信号/退出及detach由主独核。该行不将未知PID推定为已核值。
- `043044`五处原点实际证实4笔 `GRM_gpermFillrect→gperm job admission→CmdFillrect::execute→GpermFillRect producer`；GP/core=0/0，实际56B参数含Bitmap物理地址`03fe557000/03fe4c1000`（按原wire保存，不作为本报告新RAM授权范围）。原context fill出现2次，color000000ff、rect640×480。原scheduler+8已初始化1，CmdFillrect对象真实构造/队列/执行，不能手工置初始化flag解堵。debugger全撤/detach、owner3574457正常QMP0/无信号/退出。

三个诊断的host返回1来自有界诊断主动抛OriginalFrameTimeout，不是原AP断言；pixel/GPE完成均未因此提升，所有原RAM/日志保留。前两轮机器分账 `original-render-native-observations.json`，各轮原trace在run目录`key-lifecycle-trace.jsonl`。

## 固定原源链

固定appFw `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`、libObj `80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768`、libgpe `8940a5bc3f969d8c522a5f546e63cb5894a3daa03d126596975862a34418b8ae`。

原重绘体1954e50调用WidgetSystem/GraphicsEngine。GraphicsEngine183e90按dirty进入1830b4，Framebuffer虚表17bc78识别Screen::Layer2D；Screen17ba30经17b930的原visitor17b5ac遍历光栅元素。可见性和dirty位分开，clip非空才进入真实Node/Sprite draw。Node179ad8是原空方法，不能把Node draw次数当实际栅格化次数；原Sprite17ecdc才有实际segment/alpha/image状态消费。

实际Sprite region17e794，无bitmap的原背景走167f44；native renderer从libObj331198读回为gemini::GraphicsContextGRM，其v+f8真实120170。目标原BitmapImpl5555d16ab0的desc格式+1c=1、640×480，符合原FillRect支持域1/2/7/8/10。原GRMRenderer11f550已有实际destination Bitmap、clip/dirty640×480，不能凭推测替换格式或空ACK。

原GRM_gpermFillrect10fee8构56B并经10fae4→109d68→109a14投原任务，CmdFillrect10f294实际调10f1b0→原PLT588d0→libgpe GpermFillRect a1dc。libgpe生产者在param+26无同步位时分配原dynamic queue token，否则异步source0；原SendDraw f8a8根据GP0/1送**80820884/885**，f688原valloc→set source同qid→copy→snd_msg，send失败真实free并原日志记错；上层SendDraw忽略bool，不能把GpermFillRect返回0当原worker消费。

GPE8个GOT worker hooks中FillRect经原PLT可覆盖；对固定libgpe全text直接B/BL扫描只发现BitBlit e74c→e2f0一处直接旁路，**没有发现FillRect直调workerd3e0**。BitBlit旁路尚未变更或推广为本次0worker根因；未来消费该分支需独立补合同。不能以GOT数量推断所有path已覆盖。

## 当前下一验点

需闭合原f688的实际allocate rc、send rc和workerReceiveDraw入口，确认消息在入队前还是入队后停止。被动原transport诊断限定四点/32事件/30秒，全部原bytes守卫、read bounds、不得send后解引用可能已free的body、实际detach后正常QMP退出。没有修改原assert、timer/gate/GUI字段、使用独立生成图像或强造bitmap/ready。

只有原GPE实际消费原参数写像素、原提交/完成和LCD完整读回/页面内容齐备才报告首帧/主页/MENU通过。当前仍false。
