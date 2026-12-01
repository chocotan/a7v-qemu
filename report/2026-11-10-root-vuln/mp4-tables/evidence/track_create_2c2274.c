unsigned long sub_2c2274(long a0,void *a1)
{
  long v1; // x0 | x1
  long v2; // x0
  unsigned long v3; // x19
  
  if (a0 && a1) { // branch-flip
    v1 = sub_2934d4(a0,1,0x1f0);
    if (!v1) {
      v3 = 0x100;
      sub_29375c(a0,v1); // return-dupe
      return v3;
    }
    *(unsigned long *)(v1 + 0x10) = 0x7fffffffffffffff;
    *(unsigned int *)(v1 + 0x130) = ((unsigned int *)a1)[0x10];
    *(unsigned int *)(v1 + 0x138) = ((unsigned int *)a1)[0x11];
    *(unsigned int *)(v1 + 0x13c) = ((unsigned int *)a1)[0x12];
    *(unsigned int *)(v1 + 0x134) = ((unsigned int *)a1)[0x13];
    *(unsigned long *)(v1 + 0x178) = ((unsigned long *)a1)[0xc];
    *(unsigned int *)(v1 + 0x180) = ((unsigned int *)a1)[0x1a];
    v2 = ((long *)a1)[0xe];
    *(unsigned int *)(v1 + 0x40) = 1000;
    *(unsigned int *)(v1 + 100) = 1000;
    *(unsigned int *)(v1 + 0x90) = 1000;
    *(unsigned int *)(v1 + 0xb8) = 1000;
    *(unsigned int *)(v1 + 0xd4) = 1000;
    *(unsigned int *)(v1 + 0xec) = 1000;
    *(unsigned int *)(v1 + 0x11c) = 1000;
    *(unsigned int *)(v1 + 0x148) = 1000;
    *(unsigned int *)(v1 + 0x160) = 1000;
    *(unsigned int *)(v1 + 0x188) = 1000;
    *(unsigned int *)(v1 + 0x1ac) = 1000;
    if (!v2) {
      ((unsigned int *)a1)[6] = 1000;
      ((long *)a1)[0xe] = v1;
    }
    v2 = ((long *)a1)[0xf];
    if (v2) { // branch-flip
      if (~*(unsigned long *)(v2 + 8) < *(unsigned long *)(v2 + 0x18)) {
        v3 = 0x201;
        sub_29375c(a0,v1);
        return v3;
      }
      *(unsigned long *)(v1 + 8) = *(unsigned long *)(v2 + 8) + *(unsigned long *)(v2 + 0x18);
      *(long *)(v2 + 0x1e8) = v1;
    }
    else {
      *(unsigned long *)(v1 + 8) = ((unsigned long *)a1)[6];
    }
    ((long *)a1)[0xf] = v1;
    v3 = 0;
  }
  else {
    v3 = 1;
  }
  v1 = 0;
  sub_29375c(a0,v1);
  return v3;
}
