unsigned long sub_328ad4(unsigned long a0,void *a1,void *a2,long *a3,long *a4,unsigned int *a5)
{
  int v1; // w20
  long v2; // x5
  unsigned int v3; // w23
  unsigned long v4; // stack - 0x18
  unsigned int v5 [2]; // stack - 0x20
  unsigned long v6; // x0
  long *v7; // x0 | x23
  unsigned long *v8; // x0
  long *v9; // x1 | x23 | x25 | x28 | x3
  long v10; // x2 | x5
  int v11; // w20
  long v12; // x0 | x26 | x27
  unsigned short v13; // stack - 0x10
  long v14; // stack - 0x8 | x1 | x2
  
  v14 = *dat_4275e8;
  sub_32b60c(0,0,0xd,0x178,0,0);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x17b,"setImageAreaAndParamForEdit");
  sub_32b624(1,"sizeof cod %d\n",0x3f0);
  v9 = a3;
  v11 = 0;
  do {
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x184,"setImageAreaAndParamForEdit");
    v7 = &v9[3];
    sub_32b624(1,"image[%d].phsyAddr     is 0x%lX\n",v11,*v9);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x185,"setImageAreaAndParamForEdit");
    sub_32b624(1,"image[%d].logicAddr    is 0x%lX\n",v11,v9[1]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x186,"setImageAreaAndParamForEdit");
    v1 = v11 + 1;
    sub_32b624(1,"image[%d].size         is 0x%lX\n",v11,*(unsigned int *)&v9[2]);
    v9 = v7;
    v11 = v1;
  } while (v1 != 3);
  v12 = *a4;
  v3 = *(int *)(v12 + 4) * *(int *)(v12 + 8);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x18c,"setImageAreaAndParamForEdit");
  sub_32b624(1,"gridNumColumn:%d gridNumRow:%d\n",*(unsigned int *)(v12 + 4),*(unsigned int *)(v12 + 8));
  if (10 <= v3) { // branch-flip
    sub_32b60c(0,1,0xd,0x18e,0,0);
    sub_32b624(0,"HEIFLib LIB :ERROR %4d %s ",399,"setImageAreaAndParamForEdit");
    sub_32b624(0,"maxgridnum %d\n",v3);
    v6 = 1;
  }
  else {
    *a5 = *(unsigned int *)(v12 + 0x20);
    sub_3289c4(a0,a2,v12,a3);
    v12 = 0;
    do {
      v9 = (long *)((long)a1 + v12 * 0x18);
      if (v3 <= (unsigned int)v12) { // branch-flip
        *v9 = 0;
        v9[1] = 0;
        v9[2] = 0;
      }
      else {
        v10 = a3[1];
        *v9 = *a3;
        v9[1] = v10;
        v9[2] = a3[2];
      }
      v12 += 1;
    } while (v12 != 9);
    v5[0] = 9;
    v5[1] = 10;
    v4 = 0x4d485400004e4353;
    v12 = 0;
    v13 = 0;
    while( true ) {
      v9 = &a3[3];
      a2 = &((char *)a2)[0x150];
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x1a6,"setImageAreaAndParamForEdit");
      sub_32b624(1,"Start %s\n",(long)&v4 + v12 * 5);
      if ((*v9) && (v10 = a4[v12 * 2 + 2], v10)) {
        v2 = a3[4];
        v7 = (long *)((long)a1 + (unsigned long)v5[v12] * 0x18);
        *v7 = *v9;
        v7[1] = v2;
        v7[2] = a3[5];
        sub_3289c4(a0,a2,v10,v9);
      }
      else {
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x1ac,"setImageAreaAndParamForEdit");
        sub_32b624(1,"physic NULL\n");
        v8 = (unsigned long *)((long)a1 + (unsigned long)v5[v12] * 0x18);
        *v8 = 0;
        v8[1] = 0;
        v8[2] = 0;
        memset(a2,0,0x150);
      }
      if (v12) break;
      v12 = 1;
      a3 = v9;
    }
    ((unsigned long *)a1)[0x23] = 0;
    ((unsigned long *)a1)[0x21] = 0;
    ((unsigned long *)a1)[0x22] = 0;
    sub_32b60c(0,v12,0xd,0x1b4,0,0);
    v6 = 0;
  }
  if (v14 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v6;
}
