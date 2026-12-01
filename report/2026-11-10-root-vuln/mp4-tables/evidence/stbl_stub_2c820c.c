undefined16 sub_2c820c(long a0,long a1,long a2,unsigned long a3,void *a4,void *a5,unsigned long *a6,long *a7)
{
  unsigned long v1; // stack - 0x10 | x0 | x1 | x2
  unsigned int v2; // stack - 0x14 | w0
  unsigned long v3; // x0
  char v4 [16]; // x19 | x1:x0
  unsigned long v5; // x0 | x19
  unsigned int v6; // w27
  long v7; // stack - 0x8 | x0 | x4
  
  v7 = *dat_4275e8;
  v2 = 0;
  v1 = 0;
  if (((!a0 || !a1) || (!a4 || !a5)) || (!a3)) {
    v5 = 1;
    goto label_2c82ac;
  }
  v3 = sub_2c5dd4();
  v5 = v3 & 0xffffffff;
  if ((int)v3) goto label_2c82ac;
  if (v1 <= a3) {
    v3 = sub_2c6058(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
    v5 = v3 & 0xffffffff;
    if ((int)v3) goto label_2c82ac;
    if (v1 <= a3) {
      v3 = sub_2c6398(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
      v5 = v3 & 0xffffffff;
      if ((int)v3) goto label_2c82ac;
      if (v1 <= a3) {
        v3 = sub_2c66f4(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
        v5 = v3 & 0xffffffff;
        if ((int)v3) goto label_2c82ac;
        if (v1 <= a3) {
          v3 = sub_2c69e8(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
          v5 = v3 & 0xffffffff;
          if ((int)v3) goto label_2c82ac;
          if (v1 <= a3) {
            v3 = sub_2c6c94(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
            v5 = v3 & 0xffffffff;
            if ((int)v3) goto label_2c82ac;
            if (v1 <= a3) {
              v3 = sub_2c6f50(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
              v5 = v3 & 0xffffffff;
              if ((int)v3) goto label_2c82ac;
              if (v1 <= a3) {
                if (((int *)a4)[0x4c]) { // branch-flip
                  v3 = sub_2c761c(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
                  v5 = v3 & 0xffffffff;
                  if ((int)v3) goto label_2c82ac;
                  if (v1 <= a3) {
                    v3 = sub_2c7894(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
                    v5 = v3 & 0xffffffff;
                    if ((int)v3) goto label_2c82ac;
                    if (v1 <= a3) {
                      v3 = sub_2c7b5c(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
                      v5 = v3 & 0xffffffff;
                      if ((int)v3) goto label_2c82ac;
                      if (v1 <= a3) goto label_2c8408;
                    }
                  }
                }
                else {
label_2c8408:
                  if (((int *)a4)[0x4d]) {
                    v3 = sub_2c7d7c(a0,a1,a2 + v1,a3 - v1,a5,0,&v1);
                    v5 = v3 & 0xffffffff;
                    if ((int)v3) goto label_2c82ac;
                    if (a3 < v1) goto label_2c82a8;
                  }
                  v3 = sub_29240c(a0,a1,a2 + v1,0);
                  v5 = v3 & 0xffffffff;
                  if ((int)v3) goto label_2c82ac;
                  v3 = sub_292884(a0,a1,&v2);
                  v5 = v3 & 0xffffffff;
                  if ((int)v3) goto label_2c82ac;
                  v1 += 4;
                  if (v1 <= a3) {
                    for (v6 = 0; v6 < v2; v6 = v6 + 1) {
                      v3 = sub_2c73d4(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
                      if ((int)v3) goto label_2c85fc;
                      if (a3 < v1) goto label_2c82a8;
                    }
                    if (((int *)a5)[0x6a]) {
                      v3 = sub_2c7f28(a0,a1,v1 + a2,a3 - v1,a5,0,&v1);
                      if ((int)v3) {
label_2c85fc:
                        v5 = v3 & 0xffffffff;
                        goto label_2c82ac;
                      }
                      if (a3 < v1) goto label_2c82a8;
                    }
                    if (a6)
                      *a6 = v1;
                    if (a7)
                      *a7 = *a7 + v1;
                    goto label_2c82ac;
                  }
                }
              }
            }
          }
        }
      }
    }
  }
label_2c82a8:
  v5 = 0x1000;
label_2c82ac:
  if (v7 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v4[8] = 0;
  *(unsigned long *)v4 = v5;
  return *(unsigned __int128 *)v4;
}
