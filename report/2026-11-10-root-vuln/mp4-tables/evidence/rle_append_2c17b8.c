unsigned long sub_2c17b8(long a0,int a1,int a2,int *a3) // early-return x2
{
  unsigned long v1; // x0
  unsigned int v2; // w23
  int v3; // w23
  
  if (!a0 || !a1)
    return 1;
  if (!a3)
    return 1;
  if (a3[1]) { // branch-flip
    if (*a3) {
      if (*a3 == a2) goto label_2c17f8;
      for (v2 = 0; v2 < (unsigned int)a3[1]; v2 = v2 + 1) {
        v1 = sub_2c1290(a0,*a3,a3);
        if ((int)v1)
          return v1;
      }
      *a3 = 0;
    }
    v3 = 0;
    do {
      v1 = sub_2c1290(a0,a2,a3);
      if ((int)v1)
        return v1;
      v3 += 1;
    } while (a1 != v3);
  }
  else {
    *a3 = a2;
  }
label_2c17f8:
  a3[1] = a3[1] + a1;
  return 0;
}
