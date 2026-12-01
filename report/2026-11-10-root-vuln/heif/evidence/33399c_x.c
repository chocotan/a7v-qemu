unsigned int sub_33399c(unsigned long a0,int a1)
{
  unsigned int v1; // w0
  long *v2; // ram 0x4275e8 | x19
  unsigned long v3; // stack - 0x10
  long v4; // stack - 0x8 | x0 | x1
  
  v2 = dat_4275e8;
  v4 = *dat_4275e8;
  v3 = 0x46e002263;
  sub_32b6b4(0,&v3,8);
  v1 = (sub_3316b0(a0) & 0xffff) * (a1 + -1) + 1 & 0xffff;
  if (a1 == 1)
    v1 = 1;
  if (v4 != *v2)
    __stack_chk_fail(); // no-return
  return v1;
}
