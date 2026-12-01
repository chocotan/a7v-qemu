undefined16 sub_3333a4(void *a0,unsigned int a1,unsigned int *a2)
{
  unsigned int v1; // stack - 0x20 | w22
  int v2; // w1
  unsigned long v3; // stack - 0x18 | x0
  unsigned int v4; // stack - 0x28
  unsigned int v5; // w0
  unsigned long v6; // x0
  char v7 [16]; // x1:x0 | x20
  unsigned long v8; // x1
  unsigned short *v9; // x19 | x3
  unsigned long v10; // x0 | x20
  unsigned int v11; // stack - 0x24
  unsigned int v12; // stack - 0x20 | w22
  unsigned long v13; // stack - 0x10 | w0 | w22 | x1
  long v14; // stack - 0x8 | x0 | x2
  
  v9 = ((unsigned short **)a0)[0x30];
  v14 = *dat_4275e8;
  v3 = *(unsigned long *)v9;
  v13 = *(unsigned long *)&v9[4];
  v6 = sub_330058(&v3,v13,0);
  v10 = v6 & 0xffffffff;
  if ((int)v6) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v11 = 4;
    v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v2)
      _ZN3mpr3log22log_remaine_size_errorE = v2;
    v4 = 0x42f02263;
    sub_32b6b4(0 <= v2,&v4,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  else {
    v1 = CONCAT21(((unsigned short *)&v13)[3],((char *)&v13)[7]) & 0xffff;
    v5 = 0;
    while (v5 < v1) {
      if (((a1 & 0xffff) >> 8 | (a1 & 0xff) << 8) == (unsigned int)v9[8]) {
        v8 = *(unsigned long *)&v9[0xc];
        v5 = (*(unsigned int *)&v9[0xc] & 0xff00ff00) >> 8 | (*(unsigned int *)&v9[0xc] & 0xff00ff) << 8;
        *a2 = v5 >> 0x10 | v5 << 0x10;
        v5 = (unsigned long)v8 >> 0x20;
        a2[1] = v5 >> 8 & 0xff00 | (v5 & 0xff00) << 8 | v5 >> 0x18 | v5 << 0x18;
        goto label_333440;
      }
      v5 += 1;
      v9 = &v9[8];
    }
    a2[0] = 0;
    a2[1] = 0;
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v11 = 3;
    if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0xc) {
      v10 = 1;
      _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    }
    v4 = 0x41002263;
    v12 = v1;
    sub_32b6b4(v10,&v4,0xc);
    v10 = 1;
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
label_333440:
  if (v14 == *dat_4275e8) {
    *(unsigned long *)&v7[8] = 0;
    *(unsigned long *)v7 = v10;
    return *(unsigned __int128 *)v7;
  }
  __stack_chk_fail(); // no-return
}
