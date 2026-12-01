unsigned int sub_331780(unsigned long a0,unsigned int *a1)
{
  unsigned char v1; // tmp
  unsigned short v2; // w21
  unsigned int v3; // stack - 0xc | w0 | w19
  unsigned int v4; // tmp
  int v5; // w2
  unsigned int v6; // stack - 0x20 | w1
  bool v7; // ng | tmpng | w0
  unsigned int v8; // w0
  unsigned long v9; // x2
  unsigned int v10; // stack - 0x10 | w21
  unsigned int v11; // stack - 0x18 | w22
  unsigned int v12; // stack - 0x1c
  unsigned int v13; // stack - 0x18 | w22
  unsigned int v14; // stack - 0x14 | w21
  unsigned long v15; // stack - 0x10
  long v16; // stack - 0x8 | x1 | x2
  
  v16 = *dat_4275e8;
  if (a1) { // branch-flip
    if (*(char *)&a1[2]) { // branch-flip
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
      v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v7)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v6 = 0x89012263;
    }
    else if (a1[2] >> 8) { // branch-flip
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,0);
      v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v7)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v6 = 0x89022263;
    }
    else {
      v3 = (*a1 & 0xff00ff00) >> 8 | (*a1 & 0xff00ff) << 8;
      v3 = v3 >> 0x10 | v3 << 0x10;
      v4 = (a1[3] & 0xff00ff00) >> 8 | (a1[3] & 0xff00ff) << 8;
      if (0x10 <= v3) { // branch-flip
        v3 -= 0x10;
        a1 = &a1[4];
        for (v11 = 0; v11 != (v4 >> 0x10 | v4 << 0x10); v11 = v11 + 1) {
          if (v3 <= 2) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v7)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v6 = 0x89112263;
            goto label_3317e4;
          }
          v1 = ((unsigned char *)a1)[2];
          v3 -= 3;
          if (!v1) {
            v2 = *(unsigned short *)a1;
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v12 = 1;
            v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x18;
            if (v7)
              _ZN3mpr3log22log_remaine_size_errorE -= 0x18;
            v9 = 0x18;
            v6 = 0x89122263;
            v14 = v2;
            v13 = 0;
            v15 = 3;
            goto label_3319a8;
          }
          v10 = v1;
          if (v3 <= v1 && v10 != v3) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v12 = 1;
            v5 = _ZN3mpr3log22log_remaine_size_errorE + -0x18;
            if (0 <= v5)
              _ZN3mpr3log22log_remaine_size_errorE = v5;
            v6 = 0x89132263;
            v14 = 1;
            v15 = CONCAT44(v3,v10);
            v13 = v11;
            sub_32b6b4(0 <= v5,&v6,0x18);
            goto label_331a20;
          }
          a1 = (unsigned int *)((long)a1 + v1 + 3UL);
          v3 -= v10;
        }
        v8 = 0;
        if (!v3) goto label_331a28;
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v7)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v6 = 0x89142263;
      }
      else {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v7)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v6 = 0x89102263;
      }
    }
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0,0);
    v7 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v7)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v6 = 0xa8382263;
  }
label_3317e4:
  v12 = 4;
  v9 = 8;
label_3319a8:
  sub_32b6b4(v7,&v6,v9);
label_331a20:
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v8 = 1;
label_331a28:
  if (v16 == *dat_4275e8)
    return v8;
  __stack_chk_fail(); // no-return
}
