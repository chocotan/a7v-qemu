### 0x1edae0
unsigned long sidb::RestorateFilePath(void *a0,char a1,unsigned long a2,char *a3,unsigned int a4) // return-dupe
{
  unsigned int v1; // w26
  unsigned short v2; // w1
  unsigned long v3; // x0 | x19 | x5
  unsigned char *v4; // x19
  unsigned long v5; // x20
  
  if (!a3)
    return 0x407;
  if ((((unsigned long *)a0)[(a2 >> 6 & 0x3ffffff) + 0x800] >> (a2 & 0x3f) & 1) && (v3 = (unsigned int)((int)a2 * ((int *)a0)[0xc]), (((unsigned char *)a0)[v3 + 0x10000] & 0xf) == 1)) {
    if (a1) { // branch-flip
      v5 = 2;
      *a3 = a1;
      a3[1] = ':';
    }
    else {
      v5 = 0;
    }
    while( true ) {
      v4 = &((unsigned char *)a0)[v3 + 0x10000];
      if ((unsigned int)a2 == 0xffffffff) {
        a3[v5] = '\0';
        return 0;
      }
      if (!(((unsigned long *)a0)[(unsigned long)((unsigned int)a2 >> 6) + 0x800] >> (a2 & 0x3f) & 1))
        return 0x406;
      if ((*v4 & 0xf) != 1)
        return 0x406;
      v2 = *(unsigned short *)&v4[8];
      if (a4 <= (unsigned int)(v2 >> 1) + (int)v5) break;
      v1 = ((unsigned int *)a0)[0xd];
      v3 = sidb::CalcChecksum(v4,v1);
      if ((unsigned int)*(unsigned short *)&v4[v1] != ((int)v3 + (int)(v3 / 0xfff1) * -0xfff1 & 0xffffU))
        return 0x406;
      strncpy(&a3[v5],(char *)&v4[10],v2 >> 1);
      a2 = *(unsigned int *)&v4[4];
      v5 = (int)v5 + (unsigned int)(*(unsigned short *)&v4[8] >> 1);
      v3 = *(unsigned int *)&v4[4] * ((int *)a0)[0xc];
    }
    *a3 = '\0';
  }
  return 0x406;
}

### 0x1ee21c
unsigned long sidb::RestorateBinaryRecord(void *a0,unsigned long a1,long a2,unsigned int a3,int *a4) // early-return
{
  unsigned int v1; // w27
  unsigned short v2; // w5
  unsigned long v3; // x0 | x19 | x5
  unsigned char *v4; // x19
  unsigned long v5; // x20
  
  v3 = (unsigned int)((int)a1 * ((int *)a0)[0xc]);
  if ((((unsigned long *)a0)[(a1 >> 6 & 0x3ffffff) + 0x800] >> (a1 & 0x3f) & 1) && ((((unsigned char *)a0)[v3 + 0x10000] & 0xf) == 2)) {
    v5 = 0;
    while( true ) {
      v4 = &((unsigned char *)a0)[v3 + 0x10000];
      if (((unsigned int)a1 == 0xffffffff) || (v2 = *(unsigned short *)&v4[8], a3 < v2 >> 1)) {
        *a4 = v5;
        return 0;
      }
      if (((!(((unsigned long *)a0)[(unsigned long)((unsigned int)a1 >> 6) + 0x800] >> (a1 & 0x3f) & 1)) || ((*v4 & 0xf) != 2)) || (v1 = ((unsigned int *)a0)[0xd], v3 = sidb::CalcChecksum(v4,v1), (unsigned int)*(unsigned short *)&v4[v1] != ((int)v3 + (int)(v3 / 0xfff1) * -0xfff1 & 0xffffU))) break;
      memcpy((void *)(a2 + v5),&v4[10],v2 >> 1);
      a3 -= *(unsigned short *)&v4[8] >> 1;
      v5 = (int)v5 + (unsigned int)(*(unsigned short *)&v4[8] >> 1);
      a1 = *(unsigned int *)&v4[4];
      v3 = *(unsigned int *)&v4[4] * ((int *)a0)[0xc];
    }
  }
  return 0x406;
}

### 0x1ee49c
unsigned long sidb::RestorateArrayBinaryRecordForLoad(void *a0,unsigned long a1,int a2,void *a3,unsigned int *a4)
{
  unsigned char v1; // tmp
  unsigned long v2; // x1
  
  if ((a3) && (a4)) {
    if (((unsigned long *)a0)[(a1 >> 6 & 0x3ffffff) + 0x800] >> (a1 & 0x3f) & 1) {
      v2 = (unsigned int)((int)a1 * ((int *)a0)[0xc]);
      v1 = ((unsigned char *)a0)[v2 + 0x10005];
      *a4 = (unsigned int)v1;
      memcpy(a3,(void *)((long)a0 + (unsigned int)((unsigned char *)a0)[v2 + 0x10005] * a2 + v2 + 0x1000c),v1);
      return 0;
    }
    return 0x406;
  }
  return 0x407;
}

### 0x1ee514
unsigned long sidb::RestorateArrayBinaryRecord(void *a0,unsigned int a1,unsigned long a2,int a3,void *a4,unsigned int a5)
{
  unsigned char *v1; // x20
  unsigned int v2; // w21
  unsigned char v3; // tmp
  unsigned int v4; // w2
  unsigned long v5; // x0
  
  if (!a4)
    return 0x407;
  if (((unsigned long *)a0)[(a2 >> 6 & 0x3ffffff) + 0x800] >> (a2 & 0x3f) & 1) {
    v2 = ((unsigned int *)a0)[0xd];
    v4 = (int)a2 * ((int *)a0)[0xc];
    v1 = &((unsigned char *)a0)[v4 + 0x10000UL];
    v5 = sidb::CalcChecksum(v1,v2);
    if ((((unsigned int)*(unsigned short *)((long)a0 + (unsigned long)v2 + v4 + 0x10000) == ((int)v5 + (int)(v5 / 0xfff1) * -0xfff1 & 0xffffU)) && ((*v1 & 0xf) == 3)) && (((unsigned char *)a0)[v4 + 0x10004UL] == a1)) {
      v3 = ((unsigned char *)a0)[v4 + 0x10005UL];
      if (v3 == a5) {
        memcpy(a4,(void *)((long)a0 + (unsigned long)((unsigned int)v3 * a3) + v4 + 0x1000cUL),v3);
        return 0;
      }
    }
  }
  return 0x406;
}

### 0x1ead70
undefined16 sidb::CalcChecksum(long a0,unsigned int a1)
{
  char v1 [8]; // stack - 0x10 | x1
  unsigned long v2; // x0
  char v3 [16]; // x1:x0
  unsigned long v4; // x3 | x6
  long v5; // x3
  char v6; // w6
  long v7; // stack - 0x8 | x1 | x3
  
  *(unsigned long *)v1 = 0;
  v7 = *dat_4275e8;
  v4 = 0;
  if (a1) { // branch-flip
    v2 = 0;
    for (; v4 < a1 >> 3; v4 = (int)v4 + 1) {
      v2 += *(long *)(a0 + v4 * 8);
    }
    if (a1 & 7) {
      v5 = 0;
      do {
        if ((a1 & 7) <= (unsigned int)v5) // branch-flip
          v6 = 0;
        else {
          v6 = *(char *)(a0 + v5 + ((unsigned long)a1 & 0xfffffffffffffff8));
        }
        v1[v5] = v6;
        v5 += 1;
      } while (v5 != 8);
      v2 += (long)*(unsigned long *)v1;
    }
  }
  else {
    v2 = 0;
  }
  if (v7 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v3[8] = 0;
  *(unsigned long *)v3 = v2;
  return *(unsigned __int128 *)v3;
}

