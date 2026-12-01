undefined16 sub_28e2fc(struct_0 *a0,unsigned long a1,int a2,unsigned int a3,int *a4)
{
  int v1; // w0
  unsigned int v2; // w1
  long v3; // stack - 0x60 | x0
  int *v4; // stack - 0x50 | x0
  int v5 [2]; // stack - 0x48 | w0
  char v6 [56]; // stack - 0x40
  long v7; // stack - 0x58 | x0
  unsigned long v8; // x0
  char v9 [16]; // x1:x0
  long v10; // stack - 0x8 | x1 | x2
  
  v10 = *dat_4275e8;
  v3 = 0;
  v7 = 0;
  v4 = NULL;
  if ((!a0 || !(int)a1) || (!a2 || !a4)) goto label_28e340;
  if (!a0->field_0x58) {
label_28e378:
    v8 = 2;
    goto label_28e344;
  }
  v8 = sub_2b7650(*(unsigned long *)(a0->field_0x58 + 0xa0),a1,&v3);
  if ((int)v8) goto label_28e344;
  if (v3) {
    v8 = sub_2b7724(*(unsigned long *)(v3 + 0x30),a2,&v4);
    if ((int)v8) goto label_28e344;
    if (v4) {
      if (*v4 != 1) goto label_28e378;
      if (((a3 & 1) && (v1 = *a4, v1 != 0x6d703476 && v1 != 0x504e4720)) && (v1 != 0x656e6376)) {
label_28e340:
        v8 = 1;
      }
      else {
        if (a3 >> 1 & 1) {
          v2 = a4[1];
          if ((!v2) || (v2 & 0xffff0000)) goto label_28e340;
          v8 = sub_293310(*(unsigned long *)(v3 + 0x18),v2,&v7);
          if ((int)v8) goto label_28e344;
          if (!v7) goto label_28e378;
        }
        sub_293ccc(a0->field_0x0,v5,0,0x40);
        v5[0] = *v4;
        sub_293cac(a0->field_0x0,v6,0x38,a4);
        v8 = sub_2ca014(a0->field_0x0,v4,a3,v5);
      }
      goto label_28e344;
    }
  }
  v8 = 0x200;
label_28e344:
  if (v10 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v9[8] = 0;
  *(unsigned long *)v9 = v8;
  return *(unsigned __int128 *)v9;
}
