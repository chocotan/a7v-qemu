undefined16 sub_333570(void *a0,unsigned int *a1)
{
  long *v1; // ram 0x4275e8 | x19
  unsigned long v2; // stack - 0x18
  unsigned int v3; // stack - 0x10
  long v4; // stack - 0x8 | x0
  
  v1 = dat_4275e8;
  v4 = *dat_4275e8;
  v3 = 0;
  v2 = 0x35f012263;
  sub_32b6b4(0,&v2,0xc);
  *a1 = (int)((unsigned long *)a0)[0x36];
  a1[1] = ((unsigned int *)a0)[0x6e];
  if (v4 != *v1)
    __stack_chk_fail(); // no-return
  return ZEXT816(0);
}
