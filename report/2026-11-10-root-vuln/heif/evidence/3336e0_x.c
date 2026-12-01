undefined16 sub_3336e0(void *a0,unsigned int *a1,void *a2)
{
  int v1; // stack - 0xc | w19
  int v2; // w1
  unsigned short v3; // w0
  unsigned int v4; // stack - 0x18 | w1
  bool v5; // ng | tmpng
  unsigned int v6; // w0
  unsigned long v7; // x0
  char v8 [16]; // x1:x0
  int v9; // stack - 0x10 | w21 | w22
  unsigned int v10; // stack - 0x14
  unsigned int v11; // stack - 0x10 | w21 | w22
  int v12; // stack - 0xc | w19
  long v13; // stack - 0x8 | x1 | x4
  
  v7 = *(unsigned long *)(((long *)a0)[0x2f] + (unsigned long)*a1 + 8);
  v13 = *dat_4275e8;
  v6 = v7;
  v9 = v6 >> 8 & 0xff;
  if (v7 & 0xff00) { // branch-flip
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0xea8,"getGridInfo",0);
    sub_32b624(0,"Invalid ImageGrid flags %d\n",v9);
    sub_32b610(1,3,0xea9,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v5 = _ZN3mpr3log22log_remaine_size_errorE + -0xc < 0;
    if (!v5)
      _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    v4 = 0x80002263;
label_3337a4:
    v10 = 3;
    v11 = v9;
    sub_32b6b4(!v5,&v4,0xc);
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
  }
  else {
    v9 = v6 & 0xff;
    if (v7 & 0xff) {
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0xeb2,"getGridInfo",0);
      sub_32b624(0,"Invalid ImageGrid version %d\n",v9);
      sub_32b610(1,3,0xeb3,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v5 = _ZN3mpr3log22log_remaine_size_errorE + -0xc < 0;
      if (!v5)
        _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
      v4 = 0x80082263;
      goto label_3337a4;
    }
    v9 = (v6 >> 0x10 & 0xff) + 1;
    v1 = (v6 >> 0x18) + 1;
    if ((unsigned long)((long)v9 * v1) <= 9) {
      ((char *)a2)[3] = v7 >> 0x18;
      ((char *)a2)[2] = v7 >> 0x10;
      ((unsigned short *)a2)[2] = (unsigned short)(v7 >> 0x28) & 0xff | (unsigned short)(((unsigned int)(v7 >> 0x20) & 0xffff) << 8);
      v3 = v7 >> 0x30;
      ((unsigned short *)a2)[3] = v3 << 8 | v3 >> 8;
      v7 = 0;
      goto label_3337d4;
    }
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0xebf,"getGridInfo");
    sub_32b624(0,"Grid num unsupport rows %d col %d\n",v9,v1);
    sub_32b610(1,3,0xec0,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v10 = 2;
    v2 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
    if (0 <= v2)
      _ZN3mpr3log22log_remaine_size_errorE = v2;
    v4 = 0x80102263;
    v11 = v9;
    v12 = v1;
    sub_32b6b4(0 <= v2,&v4,0x10);
  }
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v7 = 1;
label_3337d4:
  if (v13 == *dat_4275e8) {
    *(unsigned long *)&v8[8] = 0;
    *(unsigned long *)v8 = v7;
    return *(unsigned __int128 *)v8;
  }
  __stack_chk_fail(); // no-return
}
