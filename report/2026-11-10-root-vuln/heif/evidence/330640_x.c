undefined16 sub_330640(void *a0)
{
  unsigned int v1; // w0
  int v2; // w1
  unsigned int v3; // stack - 0x28 | w0 | w1
  unsigned long v4; // stack - 0x20 | w0 | x0
  unsigned long v5; // x0 | x21
  unsigned long v6; // stack - 0x13 | x0
  unsigned long v7; // x0
  char v8 [16]; // x1:x0
  unsigned int v9; // w19
  unsigned int *v10; // x20
  unsigned long *v11; // x20
  unsigned int v12; // stack - 0x24
  undefined5 v13; // stack - 0x18
  undefined3 v14; // stack - 0x13
  int v15; // stack - 0x10 | w1
  char v16; // stack - 0xc
  long v17; // stack - 0x8 | x1 | x2
  
  v10 = ((unsigned int **)a0)[0x2b];
  v17 = *dat_4275e8;
  if (v10) {
    v9 = (*v10 & 0xff00ff00) >> 8 | (*v10 & 0xff00ff) << 8;
    v9 = v9 >> 0x10 | v9 << 0x10;
    if (0xe <= v9) { // branch-flip
      v11 = (unsigned long *)((long)v10 + 0xe);
      for (v9 = v9 - 0xe; 0x14 < v9; v9 = v9 - v1) {
        v4 = *v11;
        v13 = (undefined5)v11[1];
        v6 = *(unsigned long *)((long)v11 + 0xd);
        v16 = (char)((unsigned long)v6 >> 0x38);
        v15 = (unsigned long)v6 >> 0x18;
        v14 = (undefined3)v6;
        v7 = sub_32c3fc(&v4);
        v5 = v7 & 0xffffffff;
        if ((int)v7) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
          if (0 <= v2)
            _ZN3mpr3log22log_remaine_size_errorE = v2;
          v5 = 0 <= v2;
          v3 = 0xac222263;
          goto label_3306c4;
        }
        v1 = ((unsigned int)v4 & 0xff00ff00) >> 8 | ((unsigned int)v4 & 0xff00ff) << 8;
        v1 = v1 >> 0x10 | v1 << 0x10;
        if (v1 <= 0x14) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
            v5 = 1;
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          }
          v3 = 0xac202263;
          goto label_3306c4;
        }
        if (v15 == 0x64697267) {
          v5 = 1;
          goto label_3306d4;
        }
        if (v9 < v1) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
            v5 = 1;
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          }
          v3 = 0xac2f2263;
          goto label_3306c4;
        }
        v11 = (unsigned long *)((long)v11 + (unsigned long)v1);
      }
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (0 <= v2)
        _ZN3mpr3log22log_remaine_size_errorE = v2;
      v5 = 0 <= v2;
      v3 = 0xa8222263;
    }
    else {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,dat_4275e8,0);
      v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (0 <= v2)
        _ZN3mpr3log22log_remaine_size_errorE = v2;
      v5 = 0 <= v2;
      v3 = 0xac212263;
    }
label_3306c4:
    v12 = 4;
    sub_32b6b4(v5,&v3,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  v5 = 0;
label_3306d4:
  if (v17 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v5;
  return *(unsigned __int128 *)v8;
}
