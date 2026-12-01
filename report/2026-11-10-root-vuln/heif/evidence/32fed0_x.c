unsigned int sub_32fed0(unsigned long a0,unsigned int *a1,unsigned int *a2,unsigned int a3)
{
  int v1; // w1
  unsigned int v2; // stack - 0x10 | w1
  bool v3; // ng | tmpng
  unsigned int v4; // w0
  unsigned int v5; // stack - 0xc
  long v6; // stack - 0x8 | x1 | x2
  
  v6 = *dat_4275e8;
  if (a1 && a2) { // branch-flip
    if (4 <= a3) { // branch-flip
      v4 = (*a1 & 0xff00ff00) >> 8 | (*a1 & 0xff00ff) << 8;
      *a2 = v4 >> 0x10 | v4 << 0x10;
      if (3 < a3 - 4) {
        v4 = a1[1];
        goto label_32ff58;
      }
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
      v3 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
      if (!v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa81c2263;
    }
    else {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
      v3 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
      if (!v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa8192263;
    }
    v5 = 4;
    sub_32b6b4(!v3,&v2,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    *a2 = 0;
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
    v5 = 4;
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v2 = 0xa8f02263;
    sub_32b6b4(0 <= v1,&v2,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  v4 = 0;
label_32ff58:
  if (v6 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v4;
}
