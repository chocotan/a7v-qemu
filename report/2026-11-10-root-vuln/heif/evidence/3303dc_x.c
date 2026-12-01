unsigned int sub_3303dc(struct_0 *a0)
{
  int v1; // w1 | w22
  char v2; // w19
  unsigned int v3; // w21
  unsigned int v4; // stack - 0x30 | w1
  bool v5; // ng | tmpng | w0
  unsigned int v6; // w0 | w19
  unsigned int v7; // stack - 0x2c
  unsigned long v8; // stack - 0x28 | x2
  unsigned long v9; // stack - 0x20 | x3
  long v10; // stack - 0x8 | x0 | x2
  
  v10 = *dat_4275e8;
  if (a0) { // branch-flip
    v2 = *(char *)&a0->field_0x8;
    v8 = a0->field_0x0;
    v9 = a0->field_0x8;
    if (v2) {
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x955,"checkHdlr");
      sub_32b624(0,"ERR_IC_031 Invalid hdlr fullbox version %d\n",(unsigned char)v2);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v5 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v5)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v4 = 0xa8162263;
      goto label_33043c;
    }
    v1 = a0->field_0x10;
    v3 = *(unsigned int *)&a0->field_0x8 >> 8;
    v9 = (unsigned long)v9 & 0xffffffff00000000 | (unsigned long)(v3 << 8) & 0xffffffff;
    if (v3) {
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x95a,"checkHdlr");
      sub_32b624(0,"ERR_IC_032 Invalid hdlr fullbox flags %d\n",v3);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v5 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v5)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v4 = 0xa8172263;
      goto label_33043c;
    }
    v6 = 0;
    if (v1 == 0x74636970) goto label_330458;
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x963,"checkHdlr");
    sub_32b624(0,"ERR_IC_033 Invalid hdlr handler type %d\n",v1);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v7 = 4;
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v4 = 0xa8f82263;
    sub_32b6b4(0 <= v1,&v4,8);
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,dat_4275e8,0);
    v5 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v5)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v4 = 0xa8182263;
label_33043c:
    v7 = 4;
    sub_32b6b4(v5,&v4,8);
  }
  v6 = 1;
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_330458:
  if (v10 == *dat_4275e8)
    return v6;
  __stack_chk_fail(); // no-return
}
