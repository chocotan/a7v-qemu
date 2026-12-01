unsigned long sub_2c11cc(long a0,int a1,int a2,long *a3,long *a4)
{
  long v1; // x0 | x19
  long v2; // x0
  unsigned long v3; // x21
  
  if (a0 && a1) { // branch-flip
    v1 = sub_2934d4(a0,1,0x18);
    if (v1) {
      v2 = sub_2934d4(a0,1,a1 * a2);
      *(long *)(v1 + 8) = v2;
      if (v2) {
        if (!*a3)
          *a3 = v1;
        if (*a4)
          *(long *)(*a4 + 0x10) = v1;
        *a4 = v1;
        v3 = 0;
        v1 = 0; // return-dupe
        sub_29375c(a0,v1);
        return v3;
      }
      sub_29375c(a0,0);
    }
    v3 = 0x100;
  }
  else {
    v3 = 1;
    v1 = 0;
  }
  sub_29375c(a0,v1);
  return v3;
}
