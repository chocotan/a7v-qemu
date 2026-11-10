#!/usr/bin/env python3
"""Fixed content contract. No fixture-hash parameter can replace these bytes."""
ASSETS = [
    ('runtime/original-usr/lib/libmpr.so', '/usr/lib/libmpr.so', '23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a'),
    ('runtime/prepared/root/cp/cpapp-b.bin', '/cp/cpapp-b.bin', 'c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99'),
    ('runtime/prepared/root/cp/cpImg.dat', '/cp/cpImg.dat', '17a961b44de3b815a5207331535e873c1f2b5705ffe3cde16b2fed77d4df6a6f'),
    ('runtime/prepared/root/cp/DmmCfg.bin', '/cp/DmmCfg.bin', '25495a9fe63a9a5feaf8c0a623df721acb9c664b2b58ee02e18541f44fc3c5a6'),
    ('runtime/original-usr/lib/libosal_uipc.so', '/usr/lib/libosal_uipc.so', 'a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d'),
    ('runtime/original-usr/kmod/osal_uipc.ko', '/usr/kmod/osal_uipc.ko', '0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'),
    ('runtime/original-usr/kmod/uipcpub-if.ko', '/usr/kmod/uipcpub-if.ko', '684850db6e0d7845adc520d753d29d1c2749aa69dd098ae75857abeddddcd8b9'),
    ('runtime/imports/dev/vmlinux.bin', '/system/vmlinux.bin', 'b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'),
]
MP_ASSET = ('runtime/original-usr/lib/libMpApp.so', '/usr/lib/libMpApp.so',
            '7842f8f20e837bd3ac3cb8bac10b0ce20678b74dcff60c828a6e2f98c1f39ea1')

# Additional host build/launch ABI guards; kernel runtime still hashes the original eight.
HDMI_ABI_ASSETS = [
    ('runtime/original-usr/lib/appFw.so', '/usr/lib/appFw.so', '23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'),
    ('runtime/original-usr/lib/dataflowInfraFramework.so', '/usr/lib/dataflowInfraFramework.so', 'c6bff2706de1ddf9217139c75e229902deb1279220baa1b9e96432addf30b616'),
]
