unsigned long sub_2a43f0(long a0,long a1,long a2,unsigned long a3,long a4)
{
  long v1; // x20
  char v2; // w4
  unsigned int v3; // tmp
  unsigned short v4; // tmp
  char *v5; // x0 | x19
  unsigned long v6; // x0
  unsigned long v7; // x20
  
  if (a0 && a1) { // branch-flip
    if (!a4) {
      v5 = NULL;
      v7 = 1;
      sub_2a7a04(a0,v5); // return-dupe
      return v7;
    }
    if (0x17 <= a3) {
      v1 = a1 + a2;
      v5 = (char *)sub_2934d4(a0,1,0x30);
      if (v5) { // branch-flip
        *v5 = *(char *)(a1 + a2);
        v5[1] = *(char *)(v1 + 1);
        v3 = (*(unsigned int *)(v1 + 2) & 0xff00ff00) >> 8 | (*(unsigned int *)(v1 + 2) & 0xff00ff) << 8;
        *(unsigned int *)&v5[4] = v3 >> 0x10 | v3 << 0x10;
        v4 = CONCAT11(*(char *)(v1 + 6),*(char *)(v1 + 7));
        *(unsigned long *)&v5[8] = (unsigned long)v4 << 0x20;
        v3 = (*(unsigned int *)(v1 + 8) & 0xff00ff00) >> 8 | (*(unsigned int *)(v1 + 8) & 0xff00ff) << 8;
        *(unsigned long *)&v5[8] = (unsigned long)CONCAT24(v4,v3 >> 0x10 | v3 << 0x10);
        v5[0x10] = *(char *)(v1 + 0xc);
        *(unsigned short *)&v5[0x12] = CONCAT11(*(char *)(v1 + 0xd),*(char *)(v1 + 0xe));
        v5[0x14] = *(char *)(v1 + 0xf);
        v5[0x15] = *(char *)(v1 + 0x10);
        v5[0x16] = *(char *)(v1 + 0x11);
        v5[0x17] = *(char *)(v1 + 0x12);
        *(unsigned short *)&v5[0x18] = CONCAT11(*(char *)(v1 + 0x13),*(char *)(v1 + 0x14));
        v5[0x1a] = *(char *)(v1 + 0x15);
        v2 = *(char *)(v1 + 0x16);
        v5[0x1b] = v2;
        v6 = sub_2a4210(a0,a1,(v1 + 0x17) - a1,(v1 + a3) - (v1 + 0x17),(unsigned char)v2,&v5[0x20]);
        v7 = v6 & 0xffffffff;
        if (!(int)v6) {
          sub_293cac(a0,a4,0x30,v5);
          *(unsigned long *)&v5[0x20] = 0;
          *(unsigned long *)&v5[0x28] = 0;
        }
      }
      else {
        v7 = 0x100;
      }
      sub_2a7a04(a0,v5);
      return v7;
    }
    v7 = 0x1000;
  }
  else {
    v7 = 1;
  }
  v5 = NULL;
  sub_2a7a04(a0,v5);
  return v7;
}
