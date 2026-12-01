unsigned int sub_328818(unsigned long a0,struct_0 *a1)
{
  long v1; // x19
  
  v1 = a1->field_0x0;
  if (10 <= (unsigned int)(*(int *)(v1 + 4) * *(int *)(v1 + 8))) {
    puts("HEIFASSERT");
    __printf_chk(1,"max grid");
    sub_32b610(3,0,0x2a,0,0);
  }
  if (!(*(int *)(v1 + 4) * *(int *)(v1 + 8))) {
    puts("HEIFASSERT");
    __printf_chk(1,"0 grid");
    sub_32b610(3,0,0x2b,0,0);
  }
  if (a1->field_0x8 <= 0x3ef) {
    puts("HEIFASSERT");
    __printf_chk(1,"inv mem");
    sub_32b610(3,0,0x2c,0,0);
  }
  return *(unsigned int *)(v1 + 0x1c);
}
