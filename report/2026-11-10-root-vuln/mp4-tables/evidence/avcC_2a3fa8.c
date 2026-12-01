undefined16 sub_2a3fa8(long a0,long a1,long a2,unsigned long a3,long a4)
{
  long v1; // x2 | x21
  long v2; // x22
  unsigned char v3; // w4
  char v4; // w4
  unsigned long v5; // stack - 0x28 | x0
  unsigned int v6; // w0 | w1
  char *v7; // x0 | x19
  unsigned long v8; // x0
  char v9 [16]; // x1:x0 | x21
  unsigned long v10; // x0 | x21
  unsigned long v11; // stack - 0x20 | x0
  long v12; // stack - 0x18 | x0 | x3
  long v13; // stack - 0x8 | x0 | x2
  
  v13 = *dat_4275e8;
  if (a0 && a1) { // branch-flip
    if (!a4) {
      v7 = NULL;
      v10 = 1;
      goto label_2a4194;
    }
    if (6 <= a3) {
      v1 = a1 + a2;
      v2 = v1 + a3;
      v7 = (char *)sub_2934d4(a0,1,0x48);
      if (v7) { // branch-flip
        *v7 = *(char *)(a1 + a2);
        v7[1] = *(char *)(v1 + 1);
        v7[2] = *(char *)(v1 + 2);
        v7[3] = *(char *)(v1 + 3);
        v7[4] = *(char *)(v1 + 4);
        v3 = *(unsigned char *)(v1 + 5);
        v7[5] = v3;
        v8 = sub_2a3dec(a0,a1,(v1 + 6) - a1,v2 - (v1 + 6),v3 & 0x1f,&v5);
        v10 = v8 & 0xffffffff;
        if (!(int)v8) {
          *(unsigned long *)&v7[8] = v5;
          *(unsigned long *)&v7[0x10] = v11;
          if (1 <= v2 - (a1 + v12)) { // branch-flip
            v4 = *(char *)(a1 + v12);
            v1 = a1 + v12 + 1;
            v7[0x18] = v4;
            v8 = sub_2a3dec(a0,a1,v1 - a1,v2 - v1,(unsigned char)v4,&v5);
            v10 = v8 & 0xffffffff;
            if (!(int)v8) {
              *(unsigned long *)&v7[0x20] = v5;
              v1 = a1 + v12;
              *(unsigned long *)&v7[0x28] = v11;
              if ((((1 <= v2 - v1) && (v6 = (unsigned int)(unsigned char)v7[1] - 100 & 0xff, v6 <= 0x2c)) && (0x100000400401U >> (v6 & 0x3fUL) & 1)) && (4 <= v2 - v1)) {
                v7[0x34] = *(char *)(a1 + v12);
                v7[0x35] = *(char *)(v1 + 1);
                v7[0x36] = *(char *)(v1 + 2);
                v4 = *(char *)(v1 + 3);
                v7[0x37] = v4;
                v6 = sub_2a3dec(a0,a1,(v1 + 4) - a1,v2 - (v1 + 4),(unsigned char)v4,&v5);
                if (v6) {
                  v10 = v6;
                  goto label_2a4194;
                }
                *(unsigned long *)&v7[0x38] = v5;
                *(unsigned long *)&v7[0x40] = v11;
                *(unsigned int *)&v7[0x30] = 1;
              }
              sub_293cac(a0,a4,0x48,v7);
              *(unsigned long *)&v7[8] = 0;
              *(unsigned long *)&v7[0x10] = 0;
              *(unsigned long *)&v7[0x20] = 0;
              *(unsigned long *)&v7[0x28] = 0;
              *(unsigned long *)&v7[0x38] = 0;
              *(unsigned long *)&v7[0x40] = 0;
            }
          }
          else {
            v10 = 0x1000;
          }
        }
      }
      else {
        v10 = 0x100;
      }
      goto label_2a4194;
    }
    v10 = 0x1000;
  }
  else {
    v10 = 1;
  }
  v7 = NULL;
label_2a4194:
  sub_2a79a4(a0,v7);
  if (v13 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v9[8] = 0;
  *(unsigned long *)v9 = v10;
  return *(unsigned __int128 *)v9;
}
