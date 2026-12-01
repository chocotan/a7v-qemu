unsigned long sub_333614(unsigned long a0,unsigned long a1,unsigned long *a2)
{
  int v1; // w2
  unsigned long v2; // stack - 0x18 | x0
  unsigned int v3; // stack - 0x10
  unsigned long v4; // x0
  unsigned int v5; // stack - 0xc
  long v6; // stack - 0x8 | x0 | x3
  
  v6 = *dat_4275e8;
  v4 = sub_3333a4(a0,a1,&v2,0);
  if ((int)v4) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v5 = 4;
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v3 = 0x89432263;
    sub_32b6b4(0 <= v1,&v3,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  else {
    *a2 = v2;
  }
  if (v6 == *dat_4275e8)
    return v4 & 0xffffffff;
  __stack_chk_fail(); // no-return
}
