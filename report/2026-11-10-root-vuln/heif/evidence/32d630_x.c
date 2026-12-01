undefined16 sub_32d630(long *a0,struct_0 *a1,unsigned int *a2)
{
  long *v1; // ram 0x4275e8 | x21
  unsigned int v2; // stack - 0x1c | w0
  unsigned int v3; // w0 | w27
  unsigned int v4; // w0
  unsigned long v5; // x0
  unsigned short v6; // w0
  unsigned short v7; // w0
  unsigned long *v8; // x20
  unsigned int v9; // w22
  unsigned long v10; // stack - 0x18 | x0
  unsigned int v11; // stack - 0x10 | w0
  long v12; // stack - 0x8 | x0 | x1
  
  v9 = 0xc;
  v12 = *dat_4275e8;
  sub_32b624(1,"HEIFLib CORE:%4d %s ",0x49f,"createIref");
  sub_32b624(1,"start ------------------------\n");
  v8 = (char *)a1->field_0xc;
  v10 = 0;
  v11 = 0;
  for (v3 = 1; v3 <= *(unsigned int *)(*a0 + 0x1e0); v3 = v3 + 1) {
    sub_32d208(a0,v8,*(unsigned int *)(*a0 + 0x1e0),&v2);
    v9 += v2;
    v8 = (unsigned long *)((long)v8 + (unsigned long)v2);
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0x4ac,"createIref");
    sub_32b624(1," iref size %d\n",v2);
  }
  v5 = sub_32bfa8(a0);
  if (sub_32ca58(a0,v5 & 0xffffffff) == 7) {
    sub_32bfa8(a0);
    v3 = sub_32bfa8(a0);
    sub_32c174(a0);
    v4 = sub_32c174(a0);
    v9 += 0xe;
    *v8 = 0x637364630e000000;
    *(unsigned short *)&v8[1] = (unsigned short)((v3 & 0xffff) << 8) | v6 & 0xff;
    ((unsigned short *)v8)[5] = 0x100;
    ((unsigned short *)v8)[6] = (unsigned short)((v4 & 0xffff) << 8) | v7 & 0xff;
  }
  v3 = (v9 & 0xff00ff00) >> 8 | (v9 & 0xff00ff) << 8;
  *a2 = v9;
  v1 = dat_4275e8;
  v10 = CONCAT44(0x66657269,v3 >> 0x10 | v3 << 0x10);
  a1->field_0x0 = v10;
  a1->field_0x8 = v11;
  if (v12 != *v1)
    __stack_chk_fail(); // no-return
  return ZEXT816(0);
}
