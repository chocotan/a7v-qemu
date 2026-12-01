undefined16 sub_2c6500(long a0,long a1,unsigned int a2,unsigned int a3,long a4,long *a5,long *a6)
{
  unsigned long v1; // stack - 0x18 | x0
  unsigned int v2; // stack - 0x10 | w0 | w2 | w28
  unsigned long v3; // x0
  char v4 [16]; // x1:x0
  unsigned char v5; // w2
  long v6; // x20
  unsigned long v7; // x25
  unsigned int v8; // w19 | w27
  unsigned int v9; // w28
  long v10; // stack - 0x8 | x1
  
  v10 = *dat_4275e8;
  v1 = 0;
  if ((a0 && a1) && (a4)) {
    if (a3) { // branch-flip
      v7 = a3;
      v9 = 0;
      v6 = 0;
      for (v8 = 0; v8 != a2; v8 = v8 + 1) {
        v3 = sub_292630(a0,a1,&v2,v7,&v1);
        if ((int)v3) goto label_2c65a8;
        if (v7 != v1) goto label_2c65a4;
        v6 += v7;
        if (a3 != 1) { // branch-flip
          if (a3 != 2) { // branch-flip
            if (a3 == 4) {
              v9 = (v2 & 0xff00ff00) >> 8 | (v2 & 0xff00ff) << 8;
              v9 = v9 >> 0x10 | v9 << 0x10;
            }
          }
          else {
            v9 = CONCAT11((char)v2,((char *)&v2)[1]);
          }
        }
        else {
          v9 = v2 & 0xff;
        }
        v3 = sub_2c17b8(a0,1,v9,a4 + 0xb0);
        if ((int)v3) goto label_2c65a8;
      }
    }
    else {
      for (v8 = 0; v8 != a2; v8 = v8 + 1) {
        if (v8 & 1) // branch-flip
          v5 = (unsigned char)v2 & 0xf;
        else {
          v3 = sub_292630(a0,a1,&v2,1,&v1);
          if ((int)v3) goto label_2c65a8;
          if (v1 != 1) goto label_2c65a4;
          v5 = (unsigned char)v2 >> 4;
        }
        v3 = sub_2c17b8(a0,1,v5,a4 + 0xb0);
        if ((int)v3) goto label_2c65a8;
      }
      v6 = 0;
    }
    if (a5)
      *a5 = v6;
    if (a6)
      *a6 = *a6 + v6;
    v3 = 0;
  }
  else {
    v3 = 1;
  }
label_2c65a8:
  if (v10 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v4[8] = 0;
  *(unsigned long *)v4 = v3;
  return *(unsigned __int128 *)v4;
label_2c65a4:
  v3 = 0x101;
  goto label_2c65a8;
}
