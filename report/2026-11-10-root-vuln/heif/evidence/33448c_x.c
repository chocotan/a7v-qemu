undefined16 sub_33448c(unsigned long a0,unsigned long a1,unsigned int *a2)
{
  unsigned int *v1; // x3
  unsigned int v2; // stack - 0x10 | w0
  unsigned short v3; // stack - 0x22 | w1
  unsigned short v4; // stack - 0x24
  unsigned long v5; // stack - 0x18 | x0
  unsigned int v6; // stack - 0x20 | w0
  unsigned int v7; // w0 | w25
  char v8 [16]; // x19 | x1:x0
  unsigned int *v9; // stack - 0x38 | x3
  unsigned int v10; // stack - 0x3c | w4
  unsigned long v11; // x0 | x19
  int v12; // stack - 0xc | w1 | w21
  unsigned long v13; // x0 | x23
  unsigned int *v14; // x2 | x20 | x24 | x3
  unsigned int v15; // stack - 0x1c | w0
  unsigned int v16; // stack - 0xc
  long v17; // stack - 0x8 | x1 | x3
  
  v17 = *dat_4275e8;
  if (a2) { // branch-flip
    v7 = sub_331234(a0,&v3,dat_4275e8,0);
    v7 &= 0xffff;
    memset(a2,0,0x1cc);
    v12 = 0;
    v14 = a2;
    do {
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0xfbc,"getImageInfo");
      sub_32b624(1," %d Start\n",v12);
      v11 = sub_334358(a0,v12,&v4);
      v13 = v11 & 0xffffffff;
      if ((int)v11) { // branch-flip
        sub_32b624(1,"HEIFLib CORE:%4d %s ",0xfbf,"getImageInfo");
        sub_32b624(1,"No Data\n");
      }
      else if (v12 || !v7) { // branch-flip
        v11 = sub_3333a4(a0,v4,&v6);
        if ((int)v11) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
            v13 = 1;
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          }
          v2 = 0x89942263;
label_3346f0:
          v11 &= 0xffffffff;
          goto label_334700;
        }
        *v14 = 1;
        v14[1] = v6;
        v14[2] = v15;
      }
      else {
        v10 = 0;
        *a2 = v7;
        v9 = &a2[1];
        do {
          v11 = sub_3333a4(a0,v10 + v3,&v6);
          if ((int)v11) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
              v13 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            }
            v2 = 0x89982263;
            goto label_3346f0;
          }
          v10 += 1;
          *v9 = v6;
          v1 = &v9[3];
          v9[1] = v15;
          v9 = v1;
        } while (v10 < v7);
      }
      v12 += 1;
      v14 = &v14[0x1c];
    } while (v12 != 4);
    v7 = sub_333b0c(a0);
    v4 = (unsigned short)v7;
    if (v7 & 0xffff) { // branch-flip
      v13 = sub_3333a4(a0,v7,&v5);
      v11 = v13 & 0xffffffff;
      if ((int)v13) { // branch-flip
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v12 = _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (0 <= v12)
          _ZN3mpr3log22log_remaine_size_errorE = v12;
        v13 = 0 <= v12;
        v2 = 0x89952263;
label_334700:
        v16 = 4;
        sub_32b6b4(v13,&v2,8);
        mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
      }
      else {
        *(unsigned long *)&a2[0x70] = v5;
      }
    }
    else {
      v11 = 0;
    }
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v16 = 4;
    v12 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v12)
      _ZN3mpr3log22log_remaine_size_errorE = v12;
    v2 = 0xa8392263;
    sub_32b6b4(0 <= v12,&v2,8);
    v11 = 1;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  if (v17 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v11;
  return *(unsigned __int128 *)v8;
}
