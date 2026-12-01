undefined16 sub_329144(unsigned long *a0,long *a1,unsigned long a2)
{
  int v1; // w1 | w25
  long v2; // x24
  int v3; // w0
  char v4; // w0
  unsigned int v5; // w21
  int v6 [14]; // stack - 0x568 | w1
  int v7 [168]; // stack - 0x418
  unsigned int v8 [2]; // stack - 0x5a8
  unsigned long v9; // stack - 0x5a0
  unsigned long v10 [2]; // stack - 0x178
  int v11 [62]; // stack - 0x168
  char v12 [16]; // x19 | x1:x0
  long *v13; // x0 | x1 | x19 | x21 | x26
  long v14; // x21
  long v15; // x23
  unsigned long v16; // x24
  int v17; // w0 | w25
  long *v18; // x21 | x26
  int *v19; // x25 | x27 | x28
  unsigned int *v20; // x27
  unsigned long v21; // x0 | x28 | x5
  unsigned short v22; // stack - 0x598
  unsigned long v23; // stack - 0x530 | x2
  unsigned long v24; // stack - 0x528 | x2
  int v25; // stack - 0x520 | w0
  int v26; // stack - 0x508 | w1
  int v27; // stack - 0x4f0 | w0
  long v28; // stack - 0x70 | x1
  long v29; // stack - 0x68 | x0
  unsigned int v30; // stack - 0x60 | w0
  long v31; // stack - 0x58 | x0
  long v32; // stack - 0x50 | x1
  long v33; // stack - 0x48 | x0
  long v34; // stack - 0x40 | x0
  long v35; // stack - 0x38 | x1
  unsigned long v36; // stack - 0x30
  unsigned int v37; // stack - 0x28 | w0
  unsigned int v38; // stack - 0x24 | stack - 0x5f4 | w0
  long v39; // stack - 0x20 | x0
  long v40; // stack - 0x18 | x1
  long v41; // stack - 0x10 | x0
  long v42; // stack - 0x8 | x1
  
  v42 = *dat_4275e8;
  sub_32b60c(0,0,2,0x1f7,0,0);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x1f8,0x380eb6);
  sub_32b624(1,"start  ------------------------\n");
  sub_32b60c(0,0,0xc,0xe3,0,0);
  v13 = a1;
  v17 = 0;
  do {
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0xed,"setImageAreaAndParam");
    v18 = &v13[3];
    sub_32b624(1,"image[%d].phsyAddr  is 0x%lX\n",v17,*v13);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0xee,"setImageAreaAndParam");
    sub_32b624(1,"image[%d].logicAddr is 0x%lX\n",v17,v13[1]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0xef,"setImageAreaAndParam");
    v1 = v17 + 1;
    sub_32b624(1,"image[%d].size      is 0x%lX\n",v17,*(unsigned int *)&v13[2]);
    v13 = v18;
    v17 = v1;
  } while (v1 != 4);
  v15 = a1[1];
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0xf4,"setImageAreaAndParam");
  sub_32b624(1,"MAIN:pStillInfo = 0x%lx\n",v15);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0xf5,"setImageAreaAndParam");
  sub_32b624(1,"MAIN:pStillInfo_physicAddr = 0x%lx\n",*a1);
  v4 = *(char *)(v15 + 0x188);
  v5 = *(int *)(v15 + 0xc) * *(int *)(v15 + 0x10);
  if (10 <= v5) {
    puts("HEIFASSERT");
    __printf_chk(1,"max grid");
    sub_32b610(3,0,0xfe,0,0);
  }
  sub_327f20(v6,v15,a1);
  v21 = 0;
  v19 = v6;
  do {
    v16 = v21 & 0xffffffff;
    if (v5 <= (unsigned int)v21) { // branch-flip
      v19[0xfc] = 0;
      v19[0xfd] = 0;
      v19[0xfe] = 0;
      v19[0xff] = 0;
      v19[0x100] = 0;
    }
    else {
      *(unsigned long *)&v19[0xfc] = v23;
      *(unsigned long *)&v19[0xfe] = v24;
      v17 = v27 + *(int *)(v15 + 0x38 + v21 * 0x28) + v25 + v26;
      v19[0x100] = v17;
      if (v5 - 1 == (unsigned int)v21)
        v19[0x100] = v6[0] + v17;
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x123,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].phsyAddr  is 0x%lX\n",v16,*(unsigned long *)&v19[0xfc]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x124,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].logicAddr is 0x%lX\n",v16,*(unsigned long *)&v19[0xfe]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x125,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].size      is 0x%lX\n",v16,v19[0x100]);
    }
    v21 += 1;
    v19 = &v19[6];
  } while (v21 != 9);
  v8[0] = 9;
  v8[1] = 10;
  v19 = v7;
  v20 = v8;
  v14 = 0;
  v9 = 0x4d485400004e4353;
  v22 = 0;
  v13 = a1;
  while( true ) {
    v18 = &v13[3];
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x136,"setImageAreaAndParam");
    v2 = (long)&v9 + v14 * 5;
    sub_32b624(1,"Start %s\n",v2);
    if (*v18) { // branch-flip
      v15 = v13[4];
      sub_327f20(v19,v15,v18);
      v21 = *v20;
      v17 = v19[0x12];
      v1 = v19[0x18];
      v3 = v19[0x1e];
      v10[v21 * 3] = *(unsigned long *)&v19[0xe];
      v10[v21 * 3 + 1] = *(unsigned long *)&v19[0x10];
      v11[v21 * 6] = v3 + *v19 + v17 + v1 + *(int *)(v15 + 0x38);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x150,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].phsyAddr  is 0x%lX\n",v14,v10[v21 * 3]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x151,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].logicAddr is 0x%lX\n",v14,v10[v21 * 3 + 1]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x152,"setImageAreaAndParam");
      sub_32b624(1,"pCoreInfo->Image[%d].size      is 0x%lX\n",v14,v11[v21 * 6]);
    }
    else {
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x154,"setImageAreaAndParam");
      sub_32b624(1,"physic NULL\n");
      v21 = *v20;
      (&v11[v21 * 6])[0] = 0;
      (&v11[v21 * 6])[1] = 0;
      v10[v21 * 3] = 0;
      v10[v21 * 3 + 1] = 0;
      memset(v19,0,0x150);
    }
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x159,"setImageAreaAndParam");
    v19 = &v19[0x54];
    sub_32b624(1,"%s:pStillInfo            = 0x%lx\n",v2,v15);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x15a,"setImageAreaAndParam");
    v20 = &v20[1];
    sub_32b624(1,"%s:pStillInfo_physicAddr = 0x%lx\n",v2,*v18);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x15b,"setImageAreaAndParam");
    sub_32b624(1,"%s:offset_of_data_addr   = 0x%lx\n",v2,*(unsigned long *)(v15 + 0x30));
    if (v14) break;
    v14 = 1;
    v13 = v18;
  }
  v28 = a1[9];
  v29 = a1[10];
  v30 = *(int *)&a1[0xb] + 0xfffU & 0xfffff000;
  sub_32b624(v14,"HEIFLib LIB :%4d %s ",0x163,"setImageAreaAndParam");
  sub_32b624(v14,"pOfsList ===========================\n");
  sub_32b60c(0,v14,0xc,0x164,0,0);
  v39 = a1[0x12];
  v40 = a1[0x13];
  v41 = a1[0x14];
  v31 = a1[0xc];
  v32 = a1[0xd];
  v33 = a1[0xe];
  v34 = a1[0xf];
  v35 = a1[0x10];
  ((unsigned int *)&v36)[1] = (unsigned int)((unsigned long)a1[0x11] >> 0x20);
  v36 = CONCAT44(((unsigned int *)&v36)[1],(int)a1[0x11] + 0xfff) & 0xfffffffffffff000;
  v37 = *(unsigned int *)&a1[0x15];
  v38 = v4 == 'W';
  sub_32b624(v14,"HEIFLib LIB :%4d %s ",0x20d,0x380eb6);
  sub_32b624(v14,"param color = %d\n",v38);
  if (*(unsigned int *)&a1[0x14] <= 0xfff) {
    puts("HEIFASSERT");
    __printf_chk(v14,"headarealess");
    sub_32b610(3,0,0x210,0,0);
  }
  v21 = sub_335218(*a0,v6,&v9,a2);
  if (!(int)v21)
    sub_32b60c(v21,1,2,0x219,0,0);
  if (v42 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v12[8] = 0;
  *(unsigned long *)v12 = v21 & 0xffffffff;
  return *(unsigned __int128 *)v12;
}
