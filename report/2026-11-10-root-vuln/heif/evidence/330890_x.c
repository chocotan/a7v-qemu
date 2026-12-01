undefined16 sub_330890(unsigned long a0,void *a1,unsigned long a2)
{
  unsigned short v1; // w0
  unsigned int v2; // w2
  unsigned int v3; // stack - 0x10 | w1
  bool v4; // ng | tmpng | w0
  unsigned long v5; // x0
  char v6 [16]; // x1:x0
  unsigned int *v7; // x1
  unsigned int v8; // w3
  unsigned int v9; // stack - 0xc
  long v10; // stack - 0x8 | x1 | x3
  
  v10 = *dat_4275e8;
  v8 = 0;
  if (a1) { // branch-flip
    if (0xc <= (unsigned int)a2) { // branch-flip
      if (!((char *)a1)[8]) {
        v7 = &((unsigned int *)a1)[3];
        v2 = (unsigned int)a2 - 0xc;
        do {
          if (v2 <= 0xb) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,v7,v2,v8);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78122263;
            goto label_3308ec;
          }
          v8 = (*v7 & 0xff00ff00) >> 8 | (*v7 & 0xff00ff) << 8;
          if (v2 < (v8 >> 0x10 | v8 << 0x10)) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78142263;
            goto label_3308ec;
          }
          v1 = ((unsigned short *)v7)[5] << 8 | ((unsigned short *)v7)[5] >> 8;
          if (!(int)(short)v1) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78152263;
            goto label_3308ec;
          }
          v8 = v1;
          v5 = ((unsigned int)(short)v1 & 0xffffUL) * 2;
          if (v2 - 0xc < v5) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78232263;
            goto label_3308ec;
          }
          v2 = (v2 - 0xc) + v8 * -2;
          v7 = (unsigned int *)((long)v7 + v5 + 0xc);
        } while (v2);
        v5 = 1;
        goto label_330908;
      }
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,a2,0);
      v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v4)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v3 = 0x78112263;
    }
    else {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,a2,0);
      v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v4)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v3 = 0x78e32263;
    }
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0,a2,0);
    v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v4)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v3 = 0x78102263;
  }
label_3308ec:
  v9 = 4;
  sub_32b6b4(v4,&v3,8);
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v5 = 0;
label_330908:
  if (v10 == *dat_4275e8) {
    *(unsigned long *)&v6[8] = 0;
    *(unsigned long *)v6 = v5;
    return *(unsigned __int128 *)v6;
  }
  __stack_chk_fail(); // no-return
}
