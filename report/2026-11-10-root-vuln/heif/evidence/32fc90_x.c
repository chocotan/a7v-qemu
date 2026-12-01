undefined16 sub_32fc90(struct_0 *a0,unsigned int *a1,int *a2)
{
  unsigned int v1; // w0
  long *v2; // ram 0x4275e8 | x24
  unsigned long v3; // stack - 0x18
  long v4; // x0 | x4
  unsigned long v5; // x0
  unsigned long *v6; // x2 | x4
  unsigned int v7; // w20 | w26
  unsigned long v8; // stack - 0x10
  long v9; // stack - 0x8 | x0 | x1
  
  v9 = *dat_4275e8;
  v3 = 0x2ff002263;
  v8 = 0;
  sub_32b6b4(0,&v3,0x10);
  sub_32b624(1,"HEIFLib CORE:%4d %s ",0x8a9,"createAreaMultiList");
  sub_32b624(1,"    start ------------------------\n");
  *a2 = 0;
  *a1 = sub_32bf7c(a0) + 1;
  sub_32b624(1,"HEIFLib CORE:%4d %s ",0x8ae,"createAreaMultiList");
  sub_32b624(1,"iloc count = %d\n",*a1);
  for (v7 = 0; v7 < *a1; v7 = v7 + 1) {
    v6 = *(unsigned long **)&a1[2];
    if (v7) { // branch-flip
      v6 = &v6[v7 * 3UL];
      sub_32ec60(a0,v7,v6,&v6[1],&v6[2],&a1[v7 + 4UL]);
    }
    else {
      v4 = a0->field_0x0;
      *v6 = *(unsigned long *)(v4 + 0x1c8);
      v1 = *(unsigned int *)(v4 + 0x1d8);
      v6[1] = *(unsigned long *)(v4 + 0x1d0);
      *(unsigned int *)&v6[2] = v1;
      a1[4] = 6;
    }
    *a2 = *a2 + *(int *)(*(long *)&a1[2] + v7 * 0x18UL + 0x10);
  }
  sub_32b624(1,"HEIFLib CORE:%4d %s ",0x8c4,"createAreaMultiList");
  sub_32b624(1,"WriteList ___________\n");
  for (v7 = 0; v2 = dat_4275e8, v7 < *a1; v7 = v7 + 1) {
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0x8c6,"createAreaMultiList");
    v5 = sub_32fc10(a1[v7 + 4UL]);
    v4 = *(long *)&a1[2] + v7 * 0x18UL;
    sub_32b624(1,"%2d id:%s\t pAddr %08X  lAddr %08x size %08X\n",v7,v5,*(unsigned long *)(*(long *)&a1[2] + v7 * 0x18UL),*(unsigned long *)(v4 + 8),*(unsigned int *)(v4 + 0x10));
  }
  *a2 = *a2 + a0->field_0xc;
  if (v9 != *v2)
    __stack_chk_fail(); // no-return
  return ZEXT816(0);
}
