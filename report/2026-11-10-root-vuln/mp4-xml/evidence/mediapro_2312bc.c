void sub_2312bc(void *a0,unsigned int a1,unsigned long a2,unsigned int a3)
{
  unsigned long v1; // x0
  
  v1 = ((unsigned long *)a0)[2];
  if ((sub_240e78(v1,a2) & 0xff) && (v1 = ((unsigned long *)a0)[2], !(sub_241344(v1,a1,a2) & 0xff)))
    sub_240218(2,"xavcIfo_CommonMediaProfileParserImplState.cpp",0x47,0);
  (**(void **)(*((long **)a0)[1] + 0x10))(((long **)a0)[1],a2,a3); // jump-as-call
  return;
}
