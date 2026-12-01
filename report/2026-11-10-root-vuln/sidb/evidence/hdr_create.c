########## 0x1e9cd0
int sidb::headerStructure::FindNextIndex(void *a0,unsigned int a1) // early-return
{
  unsigned int v1; // w2
  unsigned int v2; // w4
  unsigned int v3; // w1 | w2 | w5
  unsigned int v4; // w0 | w7
  int v5; // w3
  unsigned long v6; // x8
  
  v2 = ((unsigned int *)a0)[0x11];
  v5 = 0;
  v4 = v2 >> 6;
  while( true ) {
    if (v5 == (unsigned int)((v2 & 0x3f) != 0) + (v2 >> 6))
      return -1;
    v1 = (a1 >> 6) + v5;
    v3 = 0;
    if (v4)
      v3 = v1 / v4;
    v6 = ((unsigned long *)a0)[(v1 - v3 * v4) + 0x800UL];
    if (v6 != 0xffffffffffffffff) {
      v3 = a1 & 0x3f;
      if (v5)
        v3 = 0;
      do {
        if (!(v6 >> (v3 & 0x3fUL) & 1)) {
          v3 += v1 * 0x40;
          v4 = 0;
          if (v2)
            v4 = v3 / v2;
          return v3 - v4 * v2;
        }
        v3 += 1;
      } while (v3 != 0x40);
    }
    v5 += 1;
  }
}

########## 0x1e9cb0
void sidb::headerStructure::SetBitmap(unsigned long *a0,unsigned long a1)
{
  unsigned long v1; // x2
  
  v1 = a1 >> 6 & 0x3ffffff;
  a0[v1 + 0x800] = a0[v1 + 0x800] | 1L << (a1 & 0x3f);
  return;
}

########## 0x1f2b68
unsigned long sidb::CreateBinaryRecord(unsigned int a0,long a1,unsigned int a2,int *a3) // return-dupe x3
{
  long v1; // x1
  unsigned int v2; // w19 | w2 | w21 | w22
  unsigned int v3; // w26
  unsigned int v4; // w19 | w2 | w21 | w22
  unsigned short v5; // stack - 0x1c | w0
  unsigned int v6; // stack - 0x20 | w0 | w27
  unsigned long v7; // x0
  unsigned long v8; // x0
  unsigned long v9; // stack - 0x8 | x0 | x2
  unsigned long v10; // x0 | x19
  long v11; // x23
  long v12; // x25
  int *v13; // x26
  unsigned long v14; // x28
  long v15; // stack - 0x38 | x0 | x1
  int v16; // stack - 0x2c | w0
  int v17; // stack - 0x20 | w0 | w2 | w27
  
  if (!a3)
    return 0x407;
  if (a2 <= 0x1000) {
    v14 = a0;
    v10 = 0;
    v13 = NULL;
    v11 = *(long *)&_ZN4sidb5gp_dbE[v14 * 8];
    v12 = 0;
    v15 = 0;
    v16 = 0;
    v17 = 0;
    v5 = 1;
    v4 = a2;
    while( true ) {
      if (!v4) {
        if (v12) {
          *(unsigned int *)(v12 + 4) = 0xffffffff;
          v4 = *(unsigned int *)(v11 + 0x34);
          v10 = sidb::CalcChecksum(v12,v4);
          *(short *)(v11 + (unsigned long)(unsigned int)(v17 * *(int *)(v11 + 0x30)) + v4 + 0x10000) = (short)v10 + (short)(v10 / 0xfff1) * 0xf;
        }
        v10 = sidb::sidbhash::binary_hash(a1,a2);
        sidb::sidbhash::regist(&_ZN4sidb12g_binaryHashE[a0 * 0x1fe8UL],v10 & 0xffffffff,*a3);
        return 0;
      }
      v15 += v10;
      v2 = *(unsigned int *)(v11 + 0x3c);
      if (v4 < *(unsigned int *)(v11 + 0x3c))
        v2 = v4;
      v10 = v2;
      v4 -= v2;
      v7 = sidb::headerStructure::FindNextIndex(v11,*(unsigned int *)(v11 + 0x7c44));
      v6 = (int)v7;
      if (v6 == -1) break;
      sidb::headerStructure::SetBitmap(v11,v7 & 0xffffffff);
      v9 = (v7 & 0xffffffff) >> 0xd;
      *(int *)&_ZN4sidb15g_usedRecordNumE[v14 * 4] = *(int *)&_ZN4sidb15g_usedRecordNumE[v14 * 4] + 1;
      v8 = sidb::CalcChecksum(v11 + (v9 + 0x10) * 0x400,0x400);
      *(int *)(v11 + (v9 + 0x1f00) * 4) = (int)v8 + (int)(v8 / 0xfffffffb) * 5;
      sidb::SetFlushAreaHeader(a0);
      if (!v16)
        *a3 = v6;
      if (v13)
        *v13 = v6;
      if (v12 && v17) {
        *(int *)(v12 + 4) = v6;
        v3 = *(unsigned int *)(v11 + 0x34);
        v9 = sidb::CalcChecksum(v12,v3);
        *(short *)(v12 + (unsigned long)v3) = (short)v9 + (short)(v9 / 0xfff1) * 0xf;
      }

