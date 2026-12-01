int sub_2c1894(long a0,unsigned long a1,void *a2) // return-dupe x2
{
  unsigned int v1; // w0 | w21
  long v2; // x0 | x19
  long v3; // x0
  unsigned int *v4; // x1
  int v5; // w21
  
  if (!a0 || !a2)
    return 1;
  v1 = ((unsigned int *)a2)[1];
  if ((((unsigned int **)a2)[2]) && (*((unsigned int **)a2)[2] < v1)) goto label_2c18d8;
  if (v1) { // branch-flip
    v2 = sub_2934d4(a0,1,0x18);
    if (v2) {
      v3 = sub_2934d4(a0,1,v1 << 3);
      *(long *)(v2 + 8) = v3;
      if (v3) {
        if (!((long *)a2)[1])
          ((long *)a2)[1] = v2;
        if (((long *)a2)[2])
          *(long *)(((long *)a2)[2] + 0x10) = v2;
        v5 = 0;
        ((long *)a2)[2] = v2;
        goto label_2c1960;
      }
      sub_29375c(a0,0);
    }
    v5 = 0x100;
  }
  else {
    v5 = 1;
label_2c1960:
    v2 = 0;
  }
  sub_29375c(a0,v2);
  if (v5)
    return v5;
label_2c18d8:
  v4 = ((unsigned int **)a2)[2];
  v1 = *v4;
  *(unsigned long *)(*(long *)&v4[2] + v1 * 8UL) = a1;
  *v4 = v1 + 1;
  return 0;
}
