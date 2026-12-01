unsigned int sub_2424e8(void *a0,unsigned long a1,unsigned long a2)
{
  int v1; // w0 | w3
  unsigned long v2; // x2
  
  ((unsigned long *)a0)[5] = 0;
  ((unsigned int *)a0)[0xc] = 0;
  ((unsigned long *)a0)[7] = a1;
  ((unsigned long *)a0)[8] = a2;
  sub_240a00(((unsigned long *)a0)[1],0,0,0);
  ((unsigned int *)a0)[0x12] = 0;
  ((char *)a0)[0x4c] = 0;
  v1 = sub_243a2c((long)a0 + 0x10,((unsigned long *)a0)[1]);
  ((unsigned long *)a0)[7] = 0;
  ((unsigned long *)a0)[8] = 0;
  if (v1) // branch-flip
    v2 = 0x50;
  else {
    if (((int *)a0)[10])
      return 0xe;
    v1 = ((int *)a0)[0xb];
    if (!v1)
      return 0;
    v2 = 0x59;
  }
  sub_240218(3,"xavcIfo_MediaProfileParserImplXmlReader.cpp",v2,v1);
  return 0xe;
}
