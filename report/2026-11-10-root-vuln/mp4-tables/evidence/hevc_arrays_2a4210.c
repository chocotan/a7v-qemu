undefined16 sub_2a4210(long a0,long a1,long a2,long a3,int a4,long a5)
{
  unsigned char *v1; // x19
  unsigned char v2; // w0
  unsigned char v3; // w1
  unsigned char v4; // w4
  unsigned long v5; // stack - 0x28 | x0
  struct_0 *v6; // x0 | x20
  unsigned long v7; // x0
  char v8 [16]; // x19 | x1:x0
  unsigned char *v9; // x19
  unsigned long v10; // x0 | x19
  unsigned char *v11; // x0 | x21 | x27
  int v12; // w24
  unsigned long v13; // stack - 0x20 | x0
  long v14; // stack - 0x18 | x19
  long v15; // stack - 0x8 | x0 | x4
  
  v15 = *dat_4275e8;
  if (a0 && a1) { // branch-flip
    if (a5) { // branch-flip
      v1 = (unsigned char *)(a1 + a2);
      v6 = (struct_0 *)sub_2934d4(a0,1,0x10,a3,0);
      if (v6) { // branch-flip
        v12 = 0;
        v9 = v1;
        while ((v12 != a4 && (3 <= (long)&v1[a3 - (long)v9]))) {
          v11 = (unsigned char *)sub_2934d4(a0,1,0x20);
          if (!v11) {
            v10 = 0x100;
            goto label_2a42b4;
          }
          v2 = *v9;
          v3 = v9[2];
          v4 = v9[1];
          *v11 = v2 >> 7;
          v11[1] = v2 & 0x3f;
          v7 = sub_2a3dec(a0,a1,(long)&v9[3] - a1,&v1[a3 - (long)&v9[3]],CONCAT11(v4,v3),&v5);
          v10 = v7 & 0xffffffff;
          if ((int)v7) goto label_2a42b4;
          v11[0x18] = 0;
          v11[0x19] = 0;
          v11[0x1a] = 0;
          v11[0x1b] = 0;
          v11[0x1c] = 0;
          v11[0x1d] = 0;
          v11[0x1e] = 0;
          v11[0x1f] = 0;
          *(unsigned long *)&v11[8] = v5;
          *(unsigned long *)&v11[0x10] = v13;
          v9 = (unsigned char *)(a1 + v14);
          if (v6->field_0x0) { // branch-flip
            *(unsigned char **)(v6->field_0x8 + 0x18) = v11;
            v6->field_0x8 = *(long *)(v6->field_0x8 + 0x18);
          }
          else {
            v6->field_0x0 = (long)v11;
            v6->field_0x8 = (long)v11;
          }
          v12 += 1;
        }
        v10 = 0;
        sub_293cac(a0,a5,0x10,v6);
        v11 = NULL;
        v6->field_0x0 = 0;
        v6->field_0x8 = 0;
label_2a42b4:
        sub_292dac(a0,v6->field_0x0);
        sub_29375c(a0,v6);
      }
      else {
        v11 = NULL;
        v10 = 0x100;
      }
    }
    else {
      v10 = 1;
      v11 = NULL;
    }
  }
  else {
    v10 = 1;
    v11 = NULL;
  }
  sub_292dac(a0,v11);
  if (v15 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v10;
  return *(unsigned __int128 *)v8;
}
