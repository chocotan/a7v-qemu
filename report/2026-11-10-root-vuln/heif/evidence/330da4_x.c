undefined16 sub_330da4(unsigned long a0,unsigned int *a1)
{
  unsigned int v1; // stack - 0xc | w20
  int v2; // w1
  unsigned int v3; // stack - 0x18 | w1
  bool v4; // ng | tmpng | w0
  unsigned long v5; // x0
  char v6 [16]; // x1:x0
  unsigned int v7; // stack - 0x10 | w19
  unsigned int v8; // stack - 0x14
  unsigned int v9; // stack - 0x10 | w19
  unsigned int v10; // stack - 0xc | w20
  long v11; // stack - 0x8 | x1 | x2
  
  v11 = *dat_4275e8;
  if (a1) { // branch-flip
    v7 = (*a1 & 0xff00ff00) >> 8 | (*a1 & 0xff00ff) << 8;
    v7 = v7 >> 0x10 | v7 << 0x10;
    if (7 < v7) {
      a1 = &a1[2];
      for (v7 = v7 - 8; v7; v7 = v7 - v1) {
        if (v7 <= 7) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
          v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
          if (v4)
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          v3 = 0x78422263;
          goto label_330e04;
        }
        v1 = (*a1 & 0xff00ff00) >> 8 | (*a1 & 0xff00ff) << 8;
        v1 = v1 >> 0x10 | v1 << 0x10;
        if (!v1 || v7 < v1) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
          v8 = 2;
          v2 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
          if (0 <= v2)
            _ZN3mpr3log22log_remaine_size_errorE = v2;
          v3 = 0x78432263;
          v9 = v7;
          v10 = v1;
          sub_32b6b4(0 <= v2,&v3,0x10);
          goto label_330e18;
        }
        a1 = (unsigned int *)((long)a1 + (unsigned long)v1);
      }
      v5 = 1;
      goto label_330e20;
    }
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
    v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v4)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v3 = 0x78402263;
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0,0);
    v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v4)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v3 = 0x78f12263;
  }
label_330e04:
  v8 = 4;
  sub_32b6b4(v4,&v3,8);
label_330e18:
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v5 = 0;
label_330e20:
  if (v11 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v6[8] = 0;
  *(unsigned long *)v6 = v5;
  return *(unsigned __int128 *)v6;
}
