"""One static payload inventory for independent initramfs creation and guest readback."""
STATIC_PAYLOAD_ROOT = 'a7m5-payloads'
AUDIO_OUT = 'runtime/research/dmm-buddy-impl'
CP_OUT = 'runtime/research/mp-cp7-impl/cp-capid-build'

STATIC_PAYLOADS = {
    'virtual-version.dat4': 'runtime/research/virtual-version/dat4',
    'virtual-version.json': 'runtime/research/virtual-version/version.json',
    'libmonitor.so': 'runtime/research/bootstrap/libm5-monitor-memory.so',
    'liba7m5-ui.so': 'runtime/research/display-build/liba7m5-ui.so',
    'liba7m5-display.so': 'runtime/research/display-build/liba7m5-display.so',
    'a7m5-key': 'runtime/research/input-build/a7m5-key',
    'libm5-key-observe.so': 'runtime/research/input-build/libm5-key-observe.so',
    'libm5-boot-observe.so': 'runtime/research/bootstrap/libm5-boot-observe.so',
    'virtual-input.ko': 'runtime/research/input-batch-impl/module/a7m5_virtual_input.ko',
    'a7m5-virtual-key': 'runtime/research/input-batch-impl/a7m5-virtual-key',
    'dmm-audio.ko': AUDIO_OUT + '/module/a7m5_dmm_audio.ko',
    'display-control.ko': 'runtime/research/display-control-impl/module/a7m5_display_control.ko',
    'libm5-bt-log-guard.so': 'runtime/research/bootstrap/libm5-bt-log-guard.so',
    'libm5-abort-trace.so': 'runtime/research/bootstrap/libm5-abort-trace.so',
    'a7m5_backup_memory.ko': 'runtime/research/backup-memory-impl/module/a7m5_backup_memory.ko',
    'a7m5_indctr_memory.ko': 'runtime/research/backup-memory-impl/module/a7m5_indctr_memory.ko',
    'libm5-dlopen-trace.so': 'runtime/research/bootstrap/libm5-dlopen-trace.so',
    'libm5-new-shim.so': 'runtime/research/bootstrap/libm5-new-shim.so',
    'libm5-msg-observe.so': 'runtime/research/bootstrap/libm5-msg-observe.so',
    'libIMDB-ui.so': 'runtime/research/bootstrap/libIMDB-ui.so',
    'ui-resources.ko': 'runtime/research/bootstrap-kmod/ui-mode-resource/module/a7m5_ui_resources.ko',
    'DmmConfig.bin': 'runtime/research/bootstrap/p1/etc/DmmConfig.bin',
    'ulogio.bin': 'runtime/research/bootstrap/p1/etc/ulogio.bin',
    'kikilog-memory.ko': 'runtime/research/kikilog-build/module/a7m5_kikilog_memory.ko',
    'upm-memory.ko': 'runtime/research/upm-build/module/a7m5_upm_memory.ko',
    'boot-factor.ko': 'runtime/research/boot-factor-build/module/a7m5_boot_factor.ko',
    'stream2-memory.ko': 'runtime/research/stream2-build/module/a7m5_stream2_memory.ko',
    'cp-capid.ko': CP_OUT + '/module/a7m5_cp_capid.ko',
    'tee-transport.ko': 'runtime/research/tee-transport-impl/module/a7m5_tee_transport.ko',
    'a7m5-stream2-selfcheck': 'runtime/research/stream2-selfcheck-build/a7m5-stream2-selfcheck',
}
