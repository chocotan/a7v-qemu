unsigned int sub_241344(void *a0,unsigned int a1,void *a2)
{
  long v1; // x23
  unsigned int v2; // w0 | w24
  unsigned long v3; // x0
  long v4; // x0 | x20
  unsigned int v5; // w22
  long v6; // x22
  
  while( true ) {
    v3 = sub_240e78(a0,a2);
    v2 = (unsigned int)v3 & 0xff;
    if (v3 & 0xff) {
      v1 = (long)a0 + 0x30;
      v4 = sub_241180(v1);
      for (v6 = 0; (unsigned int)v6 < ((unsigned int *)a2)[0xa1]; v6 = v6 + 1) {
        *(unsigned long *)(v4 + 0x288 + v6 * 8) = sub_241180(v1);
      }
      for (v6 = 0; (unsigned int)v6 < ((unsigned int *)a2)[0x168]; v6 = v6 + 1) {
        *(unsigned long *)(v4 + 0x5a8 + v6 * 8) = sub_241180(v1);
      }
      for (v5 = 0; v5 < ((unsigned int *)a2)[0x16e]; v5 = v5 + 1) {
        *(unsigned long *)(v4 + v5 * 8UL + 0x5c0) = sub_241180(v1);
      }
      sub_240bc4(v4,a2);
      sub_2411b4((long)a0 + 0x18,a1);
      *(long *)(((long *)a0)[2] + a1 * 8UL) = v4;
      return v2;
    }
    if (!((int *)a0)[0xb]) break;
    sub_241038(a0,sub_24114c((long)a0 + 0x18) & 0xffffffff);
  }
  return v2;
}
