undefined16 sub_292630(long a0,void *a1,long a2,unsigned long a3,unsigned long *a4)
{
  long v1; // x21
  unsigned long v2; // stack - 0x40 | x0
  unsigned long v3; // stack - 0x38
  char v4 [16]; // x19 | x1:x0
  unsigned long v5; // x0 | x5
  unsigned long v6; // stack - 0x20 | x0 | x1 | x19
  unsigned long v7; // x19
  unsigned long v8; // x28
  long v9; // stack - 0x30 | x0
  unsigned long v10; // stack - 0x28 | x3
  unsigned long v11; // stack - 0x20 | stack - 0x40 | x0 | x1
  unsigned long v12; // stack - 0x18 | x2
  unsigned long v13; // stack - 0x10 | stack - 0x18 | x0 | x2 | x5
  long v14; // stack - 0x8 | x0 | x2
  
  v14 = *dat_4275e8;
  v2 = 0;
  if ((a0 && a1) && (a2 && a4)) {
    if (((long *)a1)[2]) {
      sub_293cac(a0,&v3,0x30,a1);
      v8 = 0;
      while (v6 = v11, v8 < a3) {
        if (v13 < v12) {
label_292708:
          v6 = 0x10000000;
          goto label_29270c;
        }
        v5 = v13 - v12;
        if (v11 <= v5) {
          v11 = 0;
          v13 = v12;
          v9 += v6;
          v5 = sub_293954(a0,v3,v12,v10,&v2);
          v6 = v5 & 0xffffffff;
          if ((int)v5) goto label_29270c;
          if (!v2) {
            v6 = 0x101;
            goto label_29270c;
          }
          v5 = 0;
          v11 = v2;
        }
        v7 = a3 - v8;
        if (v11 <= v5 + v7) {
          if (v11 < v5) goto label_292708;
          v7 = v11 - v5;
        }
        v1 = a2 + v7;
        sub_293cac(a0,a2,v7,v13,v7);
        v13 += v7;
        v8 += v7;
        a2 = v1;
      }
      *a4 = v8;
      v6 = 0;
      sub_293cac(a0,a1,0x30,&v3);
      goto label_2926e0;
    }
    v6 = 0x100;
  }
  else {
    v6 = 1;
  }
label_29270c:
  sub_2923cc(a0,a1);
label_2926e0:
  if (v14 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v4[8] = 0;
  *(unsigned long *)v4 = v6;
  return *(unsigned __int128 *)v4;
}
