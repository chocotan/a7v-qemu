void sub_3289c4(unsigned long a0,void *a1,void *a2)
{
  unsigned long v1; // x1 | x3
  
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0xc1,"setFixInfoForEdit");
  sub_32b624(1,"start\n");
  ((unsigned int *)a1)[1] = ((unsigned int *)a2)[1];
  ((unsigned int *)a1)[2] = ((unsigned int *)a2)[2];
  ((unsigned int *)a1)[3] = ((unsigned int *)a2)[3];
  ((unsigned int *)a1)[4] = ((unsigned int *)a2)[4];
  ((unsigned int *)a1)[5] = ((unsigned int *)a2)[5];
  ((unsigned int *)a1)[6] = ((unsigned int *)a2)[6];
  v1 = ((unsigned long *)a2)[6];
  *(unsigned long *)((long)a1 + 0x1c) = ((unsigned long *)a2)[5];
  *(unsigned long *)((long)a1 + 0x24) = v1;
  *(unsigned long *)((long)a1 + 0x2c) = ((unsigned long *)a2)[7];
  ((unsigned int *)a1)[0xd] = ((unsigned int *)a2)[0x10];
  v1 = ((unsigned long *)a2)[10];
  ((unsigned long *)a1)[7] = ((unsigned long *)a2)[9];
  ((unsigned long *)a1)[8] = v1;
  ((unsigned long *)a1)[9] = ((unsigned long *)a2)[0xb];
  v1 = ((unsigned long *)a2)[0xd];
  ((unsigned long *)a1)[10] = ((unsigned long *)a2)[0xc];
  ((unsigned long *)a1)[0xb] = v1;
  ((unsigned long *)a1)[0xc] = ((unsigned long *)a2)[0xe];
  v1 = ((unsigned long *)a2)[0x10];
  ((unsigned long *)a1)[0xd] = ((unsigned long *)a2)[0xf];
  ((unsigned long *)a1)[0xe] = v1;
  ((unsigned long *)a1)[0xf] = ((unsigned long *)a2)[0x11];
  ((long *)a1)[7] = (long)a2 + 0x90;
  ((long *)a1)[8] = (long)a2 + 0x90;
  ((long *)a1)[10] = (long)a2 + 0xd0;
  ((long *)a1)[0xb] = (long)a2 + 0xd0;
  ((long *)a1)[0xd] = (long)a2 + 0x3d0;
  ((long *)a1)[0xe] = (long)a2 + 0x3d0;
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0xd3,"setFixInfoForEdit");
  sub_32b624(1,"end\n"); // tail-call
  return;
}
