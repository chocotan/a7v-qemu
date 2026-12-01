unsigned long sub_2a3dec(long a0,long a1,long a2,long a3,int a4,long a5)
{
  char *v1; // x19
  char *v2; // x19
  long *v3; // x0 | x20
  long v4; // stack - 0x8 | x0 | x1
  unsigned long v5; // x19
  long *v6; // x0 | x21
  int v7; // w26
  char *v8; // x19 | x28
  
  if (a0 && a1) { // branch-flip
    if (!a5) {
      v3 = NULL;
      v6 = NULL;
      v5 = 1;
      goto label_2a3e80;
    }
    v2 = (char *)(a1 + a2);
    v3 = (long *)sub_2934d4(a0,1,0x20);
    if (!v3) {
      v6 = NULL;
label_2a3f98:
      v5 = 0x100;
      goto label_2a3e80;
    }
    v7 = 0;
    v8 = v2;
    while ((v7 != a4 && (2 <= (long)&v2[a3 - (long)v8]))) {
      v6 = (long *)sub_2934d4(a0,1,0x18);
      if (!v6) goto label_2a3f98;
      v1 = &v8[2];
      v8 = (char *)(unsigned long)CONCAT11(*v8,v8[1]);
      v6[1] = (long)v8;
      if (((long)&v2[a3 - (long)v1] < 0) || (&v2[a3 - (long)v1] < v8)) {
        v5 = 0x1000;
        goto label_2a3e80;
      }
      v4 = sub_2934d4(a0,1,v8);
      if (!v4) goto label_2a3f98;
      sub_293cac(a0,v4,v8,v1,v8);
      v6[2] = 0;
      v8 = &v1[(long)v8];
      *v6 = v4;
      if (*v3) { // branch-flip
        *(long **)(v3[1] + 0x10) = v6;
        v3[1] = *(long *)(v3[1] + 0x10);
      }
      else {
        *v3 = (long)v6;
        v3[1] = (long)v6;
      }
      v7 += 1;
    }
    v3[2] = (long)v8 - a1;
    v3[3] = (long)&v2[a3 - (long)v8];
    v5 = 0;
    sub_293cac(a0,a5,0x20,v3);
    *v3 = 0;
    v3[1] = 0;
  }
  else {
    v5 = 1;
    v3 = NULL;
  }
  v6 = NULL;
label_2a3e80:
  sub_2a795c(a0,v3);
  sub_29375c(a0,v6);
  sub_29375c(a0,0);
  return v5;
}
