undefined16 sub_2de25c(long a0,unsigned long a1,unsigned long a2,void *a3,long *a4,long *a5)
{
  unsigned int v1; // stack - 0x1c | w0
  char v2 [4]; // stack - 0x10
  long v3; // stack - 0x18 | x0 | x1
  unsigned int v4; // w0 | w26
  unsigned int v5; // w0
  unsigned long v6; // x0
  char v7 [16]; // x19 | x1:x0
  long v8; // x1
  unsigned long *v9; // stack - 0x28 | x0 | x2 | x4
  long v10; // stack - 0x28 | x3
  unsigned long *v11; // stack - 0x28 | x0 | x2 | x4
  unsigned long *v12; // x4
  long v13; // x5
  unsigned long v14; // x0 | x19
  unsigned int *v15; // x28
  unsigned int v16; // stack - 0xc | w0
  long v17; // stack - 0x8 | x0 | x4
  
  v17 = *dat_4275e8;
  v1 = 0;
  v3 = 0;
  if (a0 && a3) { // branch-flip
    v6 = sub_2b2b48();
    v14 = v6 & 0xffffffff;
    if (!(int)v6) {
      v6 = sub_2c14ac(((unsigned long *)a3)[2],&v1);
      v14 = v6 & 0xffffffff;
      if (!(int)v6) {
        sub_293ccc(a0,v2,0,8);
        v4 = (v1 & 0xff00ff00) >> 8 | (v1 & 0xff00ff) << 8;
        v16 = v4 >> 0x10 | v4 << 0x10;
        v6 = sub_2b2b58(a0,a1,v2,8,0,&v3);
        v14 = v6 & 0xffffffff;
        if (!(int)v6) {
          v15 = ((unsigned int **)a3)[2];
          v4 = 4;
          if (((int *)a3)[2] == 0x636f3634)
            v4 = 8;
          for (; (v15 && (*v15)); v15 = *(unsigned int **)&v15[4]) {
            v10 = (unsigned long)v4 * *v15;
            v9 = (unsigned long *)sub_2934d4(a0,1,v10);
            if (!v9) {
              v14 = 0x100;
              goto label_2de428;
            }
            v13 = *(long *)&v15[2];
            v8 = 0;
            v11 = v9;
            while ((unsigned int)v8 < *v15) {
              v6 = *(unsigned long *)(v13 + v8 * 8);
              if (((int *)a3)[2] != 0x7374636f) { // branch-flip
                v6 = (v6 & 0xff00ff00ff00ff00) >> 8 | (v6 & 0xff00ff00ff00ff) << 8;
                v6 = (v6 & 0xffff0000ffff0000) >> 0x10 | (v6 & 0xffff0000ffff) << 0x10;
                v12 = &v11[1];
                *v11 = v6 >> 0x20 | v6 << 0x20;
              }
              else {
                v5 = ((unsigned int)v6 & 0xff00ff00) >> 8 | ((unsigned int)v6 & 0xff00ff) << 8;
                v12 = (unsigned long *)((long)v11 + 4);
                *(unsigned int *)v11 = v5 >> 0x10 | v5 << 0x10;
              }
              v8 += 1;
              v11 = v12;
            }
            v5 = sub_2b2b58(a0,a1,v9,v10,0,&v3);
            if (v5) {
              v14 = v5;
              goto label_2de428;
            }
            sub_29375c(a0,v9);
          }
          if (a4)
            *a4 = v3;
          if (a5)
            *a5 = *a5 + v3;
        }
      }
    }
  }
  else {
    v14 = 1;
  }
  v9 = NULL;
label_2de428:
  sub_29375c(a0,v9);
  if (v17 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v7[8] = 0;
  *(unsigned long *)v7 = v14;
  return *(unsigned __int128 *)v7;
}
