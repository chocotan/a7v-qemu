undefined16 sub_2ea088(struct_0 *a0,long a1,int a2,struct_1 *a3,unsigned long a4)
{
  char *v1; // x22
  unsigned long v2; // stack - 0x90
  unsigned long v3; // stack - 0xb8
  unsigned int v4; // stack - 0xc8
  unsigned int v5; // stack - 0xc4
  unsigned long v6; // stack - 0x20
  unsigned int v7 [2]; // stack - 0xc0
  char v8; // stack - 0xc9
  long *v9; // x0 | x24
  unsigned long v10; // x0
  long v11; // x0
  char v12 [16]; // x1:x0
  long v13; // x1
  unsigned long v14; // x2
  unsigned long v15; // stack - 0xb0
  unsigned long v16; // stack - 0xa8
  unsigned long v17; // stack - 0xa0
  unsigned long v18; // stack - 0x98
  unsigned long v19; // stack - 0x88
  unsigned long v20; // stack - 0x80
  unsigned long v21; // stack - 0x78
  unsigned long v22; // stack - 0x70
  unsigned long v23; // stack - 0x68
  unsigned long v24; // stack - 0x60
  unsigned long v25; // stack - 0x58
  unsigned long v26; // stack - 0x50
  unsigned long v27; // stack - 0x48
  unsigned long v28; // stack - 0x40
  unsigned long v29; // stack - 0x38
  unsigned long v30; // stack - 0x30
  unsigned long v31; // stack - 0x28
  unsigned long v32; // stack - 0x18
  unsigned int v33; // stack - 0x10
  long v34; // stack - 0x8 | x1 | x2
  
  v34 = *dat_4275e8;
  v9 = a0->field_0x0;
  a0->field_0xa8 = a1;
  if (v9) {
    (**(void **)(*v9 + 8))(v9,*(void **)(*v9 + 8),0);
    a0->field_0x0 = NULL;
  }
  if (a3) { // branch-flip
    v9 = (long *)operator new(0x38);
    sub_2f10fc(v9,a3->field_0x0,a3->field_0x8);
    a0->field_0x0 = v9;
  }
  else {
    a0->field_0x0 = NULL;
  }
  v2 = 0;
  v19 = 0;
  v20 = 0;
  v21 = 0;
  v22 = 0;
  v23 = 0;
  v24 = 0;
  v25 = 0;
  v26 = 0;
  v27 = 0;
  v28 = 0;
  v29 = 0;
  v30 = 0;
  v31 = 0;
  sub_2e1c0c(a0,a0->field_0x0,&v2);
  if (a2) { // branch-flip
    if (a2 != 1) // branch-flip
      v10 = 0;
    else {
      v3 = 0x400000;
      v15 = 0x43;
      v16 = 0;
      sub_2791ec(&v2,&a0->field_0xb0);
      sub_2798b8(a0->field_0xb0,a0->field_0xa8,&v3,&a0->field_0x110,&v7[1]);
      v10 = sub_2e2efc(a0,a0->field_0x110,a0->field_0x118);
      if (!(int)v10) {
        v8 = 0;
        v4 &= 0xffffff00;
        v5 &= 0xffffff00;
        v10 = sub_2e3140(a0,a0->field_0x110,&v5,&v8,&v4);
        if (!(int)v10) {
          v11 = a0->field_0x110;
          v10 = sub_2e0418(sub_27ac88(v11,&a0->field_0x118[0x68]));
          if (!(int)v10) {
            v11 = operator new(0x30);
            *(unsigned int *)(v11 + 8) = 0;
            *(unsigned long *)(v11 + 0x10) = 0;
            a0->field_0x280 = v11;
            *(long *)(v11 + 0x18) = v11 + 8;
            *(long *)(v11 + 0x20) = v11 + 8;
            *(unsigned long *)(v11 + 0x28) = 0;
            v10 = sub_2e9318(a0,a0->field_0x110,&a0->field_0x1d0,a0->field_0x288,&a0[1].field_0xc[0x1c]);
            if (!(int)v10) {
              v7[0] &= 0xffffff00;
              v10 = sub_2e5148(a0,a0->field_0x110,a0->field_0x1d0,v7,&a0->field_0x1d4[0x10],&a0->field_0x1d4[0x14]);
              if (!(int)v10)
                v10 = sub_2e116c(a0,a0->field_0x110,a0->field_0x28c,v7,&a0[1].field_0xc[0x10]);
            }
          }
        }
      }
    }
  }
  else {
    v3 = 0;
    v15 = 0;
    v16 = 0;
    v17 = 0;
    v18 = 0;
    if (a3) // branch-flip
      v14 = a3->field_0x8;
    else {
      v14 = 0;
    }
    v10 = sub_2e1cac(a0,a0->field_0x8,v14,&v3);
    if (!(int)v10) {
      sub_2791ec(&v2,&a0->field_0xb0);
      sub_287638(a0->field_0xb0,&v3,&a0->field_0xb8);
      v10 = sub_2e1cec(a0,a0->field_0xb8,a0->field_0x8);
      if (((!(int)v10) && (v10 = sub_2e4a0c(a0,a0->field_0xb8,a0->field_0x38), !(int)v10)) && (v10 = sub_2e1de8(a0,a0->field_0xb8,a0->field_0x8), !(int)v10)) {
        v1 = &a0->field_0xc[0xc];
        v4 = 0;
        v5 = 0;
        v10 = sub_2e4b60(a0,a0->field_0xb8,a0->field_0x8,v1,&v5,&a0->field_0xc0,&v4);
        if (!(int)v10) {
          if (a0->field_0x78) {
            v13 = a0->field_0x80;
            v11 = a0->field_0xb8;
            v10 = sub_2e0418(sub_288af0(v11,v13));
            if ((int)v10) goto label_2ea124;
          }
          v7[0] = 0;
          v6 = 0;
          v32 = 0;
          v33 = 0;
          v10 = sub_2e2bb4(a0,a0->field_0xb8,v1,v7,&v6,&a0->field_0xc4[8],&a0->field_0xc4[0x1c]);
          if (!(int)v10) {
            v7[1] = 0;
            v10 = sub_2e4cd8(a0,a0->field_0xb8,v1,v5,&v7[1],&a0->field_0xc4[0x34],&a0->field_0xc4[0x38]);
            if ((!(int)v10) && (v10 = sub_2e2614(a0,a0->field_0xb8,a0->field_0x8,a4), !(int)v10))
              v10 = sub_2e2a58(a0,a0->field_0xb8,v1,a0->field_0xc0,v4,a0->field_0xc4);
          }
        }
      }
    }
  }
label_2ea124:
  if (v34 == *dat_4275e8) {
    *(unsigned long *)&v12[8] = 0;
    *(unsigned long *)v12 = v10;
    return *(unsigned __int128 *)v12;
  }
  __stack_chk_fail(); // no-return
}
