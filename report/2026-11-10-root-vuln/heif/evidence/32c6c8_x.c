undefined16 sub_32c6c8(void *a0,struct_0 *a1)
{
  unsigned int v1; // tmp
  int v2; // w1
  unsigned int v3; // stack - 0x18
  unsigned long v4; // x0
  char v5 [16]; // x1:x0
  unsigned int v6; // stack - 0x14
  unsigned int v7; // stack - 0x10 | w1
  unsigned int v8; // stack - 0xc | w1
  long v9; // stack - 0x8 | x1
  
  v9 = *dat_4275e8;
  if (a1->field_0x8) { // branch-flip
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2b7,"checkIref");
    sub_32b624(0,"Invalid iref fullbox version %d\n",(unsigned char)a1->field_0x8);
    sub_32b610(1,3,0x2b8,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v6 = 4;
    v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v2)
      _ZN3mpr3log22log_remaine_size_errorE = v2;
    v3 = 0xa8202263;
    sub_32b6b4(0 <= v2,&v3,8);
  }
  else {
    v1 = (a1->field_0x0 & 0xff00ff00) >> 8 | (a1->field_0x0 & 0xff00ff) << 8;
    if ((v1 >> 0x10 | v1 << 0x10) <= ((unsigned int *)a0)[0x66]) {
      v4 = 0;
      goto label_32c798;
    }
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v6 = 2;
    v2 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
    if (0 <= v2)
      _ZN3mpr3log22log_remaine_size_errorE = v2;
    v3 = 0xa8032263;
    v7 = ((unsigned int *)a0)[0x66];
    v1 = (a1->field_0x0 & 0xff00ff00) >> 8 | (a1->field_0x0 & 0xff00ff) << 8;
    v8 = v1 >> 0x10 | v1 << 0x10;
    sub_32b6b4(0 <= v2,&v3,0x10);
  }
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v4 = 1;
label_32c798:
  if (v9 == *dat_4275e8) {
    *(unsigned long *)&v5[8] = 0;
    *(unsigned long *)v5 = v4;
    return *(unsigned __int128 *)v5;
  }
  __stack_chk_fail(); // no-return
}
