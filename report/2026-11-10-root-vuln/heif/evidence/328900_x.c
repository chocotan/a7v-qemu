char sub_328900(unsigned long a0,void *a1) // return-dupe
{
  unsigned char v1; // w0
  long v2; // x20
  
  v2 = ((long *)a1)[1];
  if (10 <= (unsigned int)(*(int *)(v2 + 0xc) * *(int *)(v2 + 0x10))) {
    puts("HEIFASSERT");
    __printf_chk(1,"max grid");
    sub_32b610(3,0,0x3e,0,0);
  }
  if (((unsigned int *)a1)[4] <= 0x1af) {
    puts("HEIFASSERT");
    __printf_chk(1,"inv mem");
    sub_32b610(3,0,0x3f,0,0);
  }
  v1 = *(unsigned char *)(v2 + 0x19f) >> 6;
  if (v1 != 1) {
    if (v1 != 2)
      return 99;
    return 2;
  }
  return 1;
}
