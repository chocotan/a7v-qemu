void sub_3327d8(void *a0,unsigned long *a1)
{
  unsigned long v1; // x3
  
  v1 = a1[1];
  ((unsigned long *)a0)[0x38] = *a1;
  ((unsigned long *)a0)[0x39] = v1;
  ((unsigned long *)a0)[0x3a] = a1[2];
  return;
}
