undefined16 sub_336f94(void *a0,int a1,void *a2)
{
  int v1; // w1
  unsigned int v2; // stack - 0x1e8
  char v3 [464]; // stack - 0x1d8
  unsigned long v4; // x0
  char v5 [16]; // x1:x0 | x20
  unsigned long v6; // x0 | x20
  unsigned int v7; // stack - 0x1e4
  unsigned long v8; // stack - 0x1e0
  long v9; // stack - 0x8 | x0 | x1
  
  v9 = *dat_4275e8;
  if (a1) { // branch-flip
    memset(a2,0,0x1cc);
    sub_33399c(((unsigned long *)a0)[2],a1);
    memset(v3,0,0x1cc);
    v4 = sub_33448c(((unsigned long *)a0)[2]);
    v6 = v4 & 0xffffffff;
    if ((int)v4) { // branch-flip
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v7 = 4;
      v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (0 <= v1)
        _ZN3mpr3log22log_remaine_size_errorE = v1;
      v2 = 0x31fe2262;
      sub_33502c(0 <= v1,&v2,8);
      mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    }
    else {
      memcpy(a2,v3,0x1cc);
    }
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0);
    v7 = 2;
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v2 = 0x31ff2262;
    v8 = 0;
    sub_33502c(0 <= v1,&v2,0x10);
    v6 = 1;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  if (v9 == *dat_4275e8) {
    *(unsigned long *)&v5[8] = 0;
    *(unsigned long *)v5 = v6;
    return *(unsigned __int128 *)v5;
  }
  __stack_chk_fail(); // no-return
}
