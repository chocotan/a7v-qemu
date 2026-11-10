#!/usr/bin/env python3
"""Exact original content contract; callers cannot substitute a fixture digest."""
ASSETS = [
    ('runtime/original-usr/lib/appFw.so','/usr/lib/appFw.so','23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'),
    ('runtime/original-usr/lib/libmpr.so','/usr/lib/libmpr.so','23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a'),
    ('runtime/original-usr/lib/libObj.so','/usr/lib/libObj.so','80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768'),
    ('runtime/original-usr/lib/libosal_uipc.so','/usr/lib/libosal_uipc.so','a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d'),
    ('runtime/original-usr/kmod/osal_uipc.ko','/usr/kmod/osal_uipc.ko','0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'),
    ('runtime/prepared/root/cp/cpapp-b.bin','/cp/cpapp-b.bin','c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99'),
    ('runtime/prepared/root/cp/DmmCfg.bin','/cp/DmmCfg.bin','25495a9fe63a9a5feaf8c0a623df721acb9c664b2b58ee02e18541f44fc3c5a6'),
    ('runtime/imports/dev/vmlinux.bin','/system/vmlinux.bin','b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'),
]
KEMCO_ASSET = ('runtime/prepared/originals/p1/boot/kemco.txt','d96c04000df7fe14522a25fbf96647c7be6e9b41b6a173486376ba2bde34eb58')
P1_ASSET = ('runtime/research/bootstrap/p1/etc/DmmConfig.bin','2a3159623ea246ec62caeb10f1b0786f3a7b40ee5291390e81bc7876bf6dc798')
TRANSFER_ASSETS = [
    ('runtime/original-usr/lib/libInfraInterchipDatatrans.so','acd2b2c6be60eb585b2df3e8902ab8cff9fc329704198c3d8b86b938ceac7480'),
    ('runtime/original-usr/kmod/icdt.ko','c20db3b4c35ccb146930470e0de8212f8009327a96ebe9f67dab8278585703c3'),
]
