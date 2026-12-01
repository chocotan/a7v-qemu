undefined3 sub_331234(void *a0,unsigned short *a1)
{
  unsigned int v1; // w21
  unsigned int v2; // w2
  int v3; // w1
  unsigned long v4; // stack - 0x28 | w21 | x1
  unsigned long v5; // stack - 0x18 | w0 | w2 | x0
  unsigned int v6; // stack - 0x30
  undefined3 v7; // w0
  unsigned long *v8; // x1 | x25
  long v9; // x25
  unsigned int v10; // w28
  unsigned int v11; // stack - 0x40 | w0 | w3
  unsigned int v12; // stack - 0x2c
  unsigned int v13; // stack - 0x20 | w0
  unsigned int v14; // stack - 0x10 | w0 | w1
  long v15; // stack - 0x8 | x1
  
  v15 = *dat_4275e8;
  sub_32b624(1,"HEIFLib CORE:%4d %s ",0xc6b,"getGridComponentNum");
  sub_32b624(1,"start ---------------\n");
  v4 = *((unsigned long **)a0)[0x2c];
  v13 = *(unsigned int *)&((unsigned long **)a0)[0x2c][1];
  if (sub_32c6c8(a0,&v4)) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v3 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v3)
      _ZN3mpr3log22log_remaine_size_errorE = v3;
    v11 = 0 <= v3;
    v5 = 0x489f32263;
    v8 = &v5;
label_331308:
    sub_32b6b4(v11,v8,8);
label_331424:
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  else {
    v9 = ((long *)a0)[0x2c];
    v10 = ((unsigned int)v4 & 0xff00ff00) >> 8 | ((unsigned int)v4 & 0xff00ff) << 8;
    v1 = v10 >> 0x10 | v10 << 0x10;
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0xc7a,"getGridComponentNum");
    v8 = (unsigned long *)(v9 + 0xc);
    v10 = 0xc;
    sub_32b624(1,"DBG irefSize %d  totalSize %d\n",v1,0xc);
    while (v10 <= v1) {
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0xc7c,"getGridComponentNum");
      sub_32b624(1,"DBG totalSize %d\n",v10);
      v5 = *v8;
      v14 = *(unsigned int *)&v8[1];
      v11 = sub_32c5e4(a0,&v5);
      if (v11) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v12 = 4;
        v3 = _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (0 <= v3)
          _ZN3mpr3log22log_remaine_size_errorE = v3;
        v6 = 0x890f2263;
        sub_32b6b4(0 <= v3,&v6,8);
        goto label_331424;
      }
      v2 = ((unsigned int)v5 & 0xff00ff00) >> 8 | ((unsigned int)v5 & 0xff00ff) << 8;
      v2 = v2 >> 0x10 | v2 << 0x10;
      if (((unsigned int *)a0)[0x66] <= v2) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v12 = 4;
        if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
          v11 = 1;
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        }
        v8 = (unsigned long *)&v6;
        v6 = 0x89032263;
        goto label_331308;
      }
      v10 += v2;
      if (((int *)&v5)[1] == 0x676d6964) {
        sub_32b624(1,"HEIFLib CORE:%4d %s ",0xc8d,"getGridComponentNum");
        sub_32b624(1,"DBG DIMG\n");
        *a1 = (short)CONCAT21(((unsigned short *)v8)[6],((char *)v8)[0xd]);
        v7 = CONCAT21(((unsigned short *)&v14)[1],((char *)&v14)[3]) & 0xffff;
        goto label_3314f0;
      }
      if (v1 <= v10) break;
      v8 = (unsigned long *)((long)v8 + v2 + 0xcUL);
    }
  }
  v7 = 0;
label_3314f0:
  if (v15 == *dat_4275e8)
    return v7;
  __stack_chk_fail(); // no-return
}
