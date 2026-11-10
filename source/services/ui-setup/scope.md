# 范围与授权

- auth：当前委托仅授权 `/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu` 的源码实现、只读原件分析、host 测试和交叉构建；明确禁止 VM。
- in_scope：新增 `source/services/ui-setup/`、`tests/test_ui_setup_native.py`；集成仅改 `source/bootstrap/mwf-memory.c` 和 `source/bootstrap/build.py`；复用原 `ui-setup.c/.h`。
- network_profile：offline，仅读本机既有原件，不下载或安装依赖。
- 原件、已配输入 320B/QID `807a0060`、其余 input/dmm/cp-capid/display/provider/probe 源码保持原状；不接相机、物理卡或磁盘，不启动 guest。
- 交付界限：source、host 与 cross-build；原 module 加载、原 im/AP 消费和实际 LCD 验收均未执行，保持 false。
