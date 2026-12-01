unsigned long sub_2c1fb8(long a0,void *a1,unsigned int *a2,void *a3) // return-dupe x2
{
  long v1; // tmp
  int v2; // w5
  unsigned int v3; // w0 | w1
  unsigned int *v4; // x0 | x2
  int v5; // w1
  long v6; // x4
  
  if ((!a0 || !a1) || (!a3))
    return 1;
  v2 = ((int *)a1)[2];
  if (v2 != 2) { // branch-flip
    if (!a2) {
      v3 = 0x7374636f;
      goto label_2c200c;
    }
    v5 = 4;
  }
  else {
    if (!a2) {
label_2c205c:
      v3 = 0x636f3634;
      goto label_2c200c;
    }
    v5 = 8;
  }
  a2 = *(unsigned int **)&a2[0x36];
  for (v4 = a2; v4; v4 = *(unsigned int **)&v4[4]) {
    v6 = 0;
    while ((unsigned int)v6 < *v4) {
      v1 = v6 * 8;
      v6 += 1;
      if (*(unsigned long *)(*(long *)&v4[2] + v1) & 0xffffffff00000000) goto label_2c2058;
    }
    if (v5 == 8) {
label_2c2058:
      if (!v2)
        return 2;
      goto label_2c205c;
    }
  }
  if ((!v2) && (v5 == 8))
    return 2;
  v3 = 0x636f3634;
  if (v5 == 4)
    v3 = 0x7374636f;
label_2c200c:
  ((unsigned int *)a3)[2] = v3;
  ((unsigned int **)a3)[2] = a2;
  return 0;
}
