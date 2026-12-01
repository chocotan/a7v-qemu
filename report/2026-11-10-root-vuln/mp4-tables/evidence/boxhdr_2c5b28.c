undefined16 sub_2c5b28(long a0,long a1,unsigned long a2,unsigned long a3,unsigned int *a4,unsigned long *a5,unsigned long *a6)
{
  unsigned int v1; // tmp
  unsigned long v2; // stack - 0x20 | x0
  unsigned int v3; // stack - 0x10 | w0
  unsigned long v4; // stack - 0x18 | x0 | x1 | x20 | x3
  unsigned int v5; // w0
  unsigned long v6; // x0
  char v7 [16]; // x19 | x1:x0
  unsigned long v8; // x0 | x19
  unsigned int v9; // stack - 0xc | w27
  long v10; // stack - 0x8 | x0 | x4
  
  v10 = *dat_4275e8;
  v2 = 0;
  v4 = 0;
  if ((!a0 || !a1) || (!a4 || !a5)) {
    v8 = 1;
    goto label_2c5b8c;
  }
  if (7 < a3) {
    v6 = sub_29240c();
    v8 = v6 & 0xffffffff;
    if ((int)v6) goto label_2c5b8c;
    v6 = sub_292630(a0,a1,&v3,8,&v2);
    v8 = v6 & 0xffffffff;
    if ((int)v6) goto label_2c5b8c;
    if (v2 != 8) {
      v8 = 0x101;
      goto label_2c5b8c;
    }
    v5 = (v3 & 0xff00ff00) >> 8 | (v3 & 0xff00ff) << 8;
    v1 = (v3 & 0xff00ff00) >> 8 | (v3 & 0xff00ff) << 8;
    v4 = v1 >> 0x10 | v1 << 0x10;
    if ((v5 >> 0x10 | v5 << 0x10) == 1) {
      if (a3 < 0x10) goto label_2c5b88;
      v5 = sub_292914(a0,a1,&v4);
      if (v5) {
        v8 = v5;
        goto label_2c5b8c;
      }
      v2 += 8;
    }
    if (7 <= v4 - 1) {
      if (!v4)
        v4 = a3;
      if (v2 <= v4) {
        if (a3 < v4)
          v4 = a3;
        v5 = (v9 & 0xff00ff00) >> 8 | (v9 & 0xff00ff) << 8;
        *a4 = v5 >> 0x10 | v5 << 0x10;
        *a5 = v4;
        if (a6)
          *a6 = v2;
        goto label_2c5b8c;
      }
    }
  }
label_2c5b88:
  v8 = 0x1000;
label_2c5b8c:
  if (v10 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v7[8] = 0;
  *(unsigned long *)v7 = v8;
  return *(unsigned __int128 *)v7;
}
