unsigned long sub_2c1a0c(long a0,int a1,int a2,unsigned int a3,struct_0 *a4) // early-return x2
{
  unsigned long v1; // x0
  unsigned int v2; // w22 | w23
  
  if (!a0 || !a1)
    return 1;
  if (a4) {
    if (a2) { // branch-flip
      if ((a4->field_0x10) || ((!a4->field_0x0 && (a3 != 1)))) {
        v2 = a1 + a3;
        for (; a3 != v2; a3 = a3 + 1) {
          v1 = sub_2c199c(a0,a3,a4);
          if ((int)v1)
            return v1;
        }
      }
      a4->field_0x0 = a4->field_0x0 + a1;
    }
    else if ((!a4->field_0x10) && (a4->field_0x0)) {
      for (v2 = 1; v2 < a3; v2 = v2 + 1) {
        v1 = sub_2c199c(a0,v2,a4);
        if ((int)v1)
          return v1;
      }
    }
    return 0;
  }
  return 1;
}
