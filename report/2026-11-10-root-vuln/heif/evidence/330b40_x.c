undefined16 sub_330b40(unsigned long a0,void *a1,unsigned long a2)
{
  unsigned int v1; // w0
  unsigned int v2; // w2
  unsigned int v3; // stack - 0x10 | w1
  bool v4; // ng | tmpng | w0
  unsigned long v5; // x0
  char v6 [16]; // x1:x0
  unsigned int v7; // w3
  unsigned int *v8; // x4
  unsigned int v9; // stack - 0xc
  long v10; // stack - 0x8 | x1 | x3
  
  v10 = *dat_4275e8;
  if (a1) { // branch-flip
    if (0xe <= (unsigned int)a2) { // branch-flip
      if (((char *)a1)[8]) { // branch-flip
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,a2,0);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v3 = 0x78212263;
      }
      else {
        v8 = (unsigned int *)((long)a1 + 0xe);
        v2 = (unsigned int)a2 - 0xe;
        for (v7 = 0; v7 < (CONCAT21(((unsigned short *)a1)[6],((char *)a1)[0xd]) & 0xffff); v7 = v7 + 1) {
          if (v2 <= 0x14) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78222263;
            goto label_330b9c;
          }
          v1 = (*v8 & 0xff00ff00) >> 8 | (*v8 & 0xff00ff) << 8;
          v1 = v1 >> 0x10 | v1 << 0x10;
          if (v2 < v1) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v4)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v3 = 0x78242263;
            goto label_330b9c;
          }
          v8 = (unsigned int *)((long)v8 + (unsigned long)v1);
          v2 -= v1;
        }
        if (!v2) {
          v5 = 1;
          goto label_330bb8;
        }
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v3 = 0x782f2263;
      }
    }
    else {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,a2,0);
      v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v4)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v3 = 0x78202263;
    }
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0,a2,0);
    v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v4)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v3 = 0x78f02263;
  }
label_330b9c:
  v9 = 4;
  sub_32b6b4(v4,&v3,8);
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v5 = 0;
label_330bb8:
  if (v10 == *dat_4275e8) {
    *(unsigned long *)&v6[8] = 0;
    *(unsigned long *)v6 = v5;
    return *(unsigned __int128 *)v6;
  }
  __stack_chk_fail(); // no-return
}
