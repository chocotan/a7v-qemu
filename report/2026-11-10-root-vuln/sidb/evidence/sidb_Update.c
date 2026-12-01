undefined16 sidb::Update(unsigned int a0,void *a1,bool a2,unsigned int a3)
{
  char *v1; // x22
  long v2; // x28
  unsigned int v3; // w0 | w23
  unsigned int v4; // stack - 0x778 | w0 | w1 | w4
  unsigned char v5; // w0 | w2
  unsigned char v6; // w24
  int v7; // w1 | w28
  unsigned long v8; // stack - 0x748
  int v9; // stack - 0x730 | w0
  unsigned int v10; // stack - 0x744 | stack - 0x75c | w0
  unsigned long v11; // stack - 0x758
  char v12 [32]; // stack - 0x44
  unsigned int v13; // stack - 0x72c | stack - 0x738 | stack - 0x764 | w0 | w24 | w4
  unsigned long v14; // x0 | x19
  unsigned long v15; // x0
  char v16 [16]; // x1:x0 | x26
  unsigned long v17; // x20
  long v18; // x21
  unsigned long v19; // x0 | x2 | x23
  unsigned long v20; // x0 | x24 | x26
  unsigned int v21; // stack - 0x770 | w2
  unsigned int v22; // stack - 0x72c | stack - 0x750 | w1 | w26
  unsigned int v23; // stack - 0x740 | w0 | w25
  int v24; // stack - 0x730 | stack - 0x73c | w0
  unsigned int v25; // stack - 0x738 | stack - 0x764 | stack - 0x794 | w0 | w1 | w4
  unsigned int v26; // stack - 0x72c | stack - 0x734 | w0
  unsigned int v27; // stack - 0x72c | w0 | w1 | w24
  unsigned char v28; // stack - 0x70c | w4
  char v29; // stack - 0x70b | w2
  unsigned int v30; // stack - 0x24 | w1
  unsigned char v31; // stack - 0x20 | w2
  unsigned char v32; // stack - 0x1f | w2
  unsigned char v33; // stack - 0x1e | w2
  unsigned char v34; // stack - 0x1d | w2
  unsigned char v35; // stack - 0x1c | w2
  unsigned char v36; // stack - 0x1b | w2
  unsigned char v37; // stack - 0x1a | w2
  unsigned char v38; // stack - 0x19 | w1
  unsigned char v39; // stack - 0x18 | w2
  unsigned char v40; // stack - 0x17 | w1
  unsigned int v41; // stack - 0x14
  unsigned int v42; // stack - 0xc | w5
  long v43; // stack - 0x8 | x1 | x4
  
  v43 = *dat_4275e8;
  if (a2) {
    v24 = ((int *)a1)[1];
    v8 = 0x100f02470;
    v26 = 0;
    v23 = a0;
    v25 = a3 & 0xff;
    sub_1e8a70(0,&v8,0x18,dat_4275e8,0);
  }
  osal_thread_id();
  v10 = 0xffffffff;
  memcpy(&v9,a1,0x728);
  sidb::evtRecordChangedParam::evtRecordChangedParam(&v8);
  v13 = v27;
  v20 = v27;
  if (sidb::GetMediaIdFromUniqueId(v20,&v10)) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v7 = _ZN3mpr3log22log_remaine_size_errorE + -0xc;
    if (0 <= v7)
      _ZN3mpr3log22log_remaine_size_errorE = v7;
    v11 = 0x300f62470;
    v22 = v27;
    sub_1e8a70(0 <= v7,&v11,0xc);
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  else {
    v14 = mpr::msidconv::GetSlotID(_ZN4sidb10g_msidconvE,v10);
    v17 = v14 & 0xffffffff;
    if ((int)v14 != -1) {
      v3 = v13 & 0x1ffff;
      v19 = v3;
      if (v13 & 0x1ffff) {
        v14 &= 0xffffffff;
        v18 = *(long *)&_ZN4sidb5gp_dbE[v14 * 8];
        v1 = &_ZN4sidb12g_cancellockE[v14 * 0x40];
        v7 = *(int *)(v18 + 0x30);
        mpr::thread::normalLock::lock(v1);
        *(int *)&_ZN4sidb30g_GetRootSetCancelRequestCountE[v14 * 4] = *(int *)&_ZN4sidb30g_GetRootSetCancelRequestCountE[v14 * 4] + 1;
        mpr::thread::normalLock::unlock(v1);
        mpr::thread::rwLock::wrlock(_ZN4sidb8g_rwlockE);
        if (*(int *)&_ZN4sidb10g_dbStatusE[v14 * 4] != 3) // branch-flip
          v20 = 0x409;
        else if (((char *)&_ZN4sidb12gb_protectedE)[v14]) // branch-flip
          v20 = 0x408;
        else if (*(unsigned long *)(v18 + ((unsigned long)(v3 >> 6) + 0x800) * 8) >> (v20 & 0x3f) & 1) { // branch-flip
          v2 = (unsigned long)(v7 * v3) + v18 + 0x10000;
          v6 = *(unsigned char *)(*(long *)&_ZN4sidb8gp_onmemE[v14 * 8] + v19 * 4);
          mpr::time::GetLTM(v12);
          if (v6 & 1) { // branch-flip
            sidb::IncrementContentNum(v17,sidb::ContentType2ContentTypeInternal(v9,v41) & 0xffffffff);
            v13 = 0;
          }
          else {
            v5 = *(unsigned char *)(v2 + 7);
            v21 = v5 & 0xf;
            v13 = sidb::ContentType2ContentTypeInternal(v9,v41);
            if (v21 != v13) {
              sidb::DecrementContentNum(v17,v5 & 0xf);
              sidb::IncrementContentNum(v17,sidb::ContentType2ContentTypeInternal(v9,v41) & 0xffffffff);
            }
            v4 = (unsigned int)v28 ^ *(unsigned char *)(v2 + 4) & 1;
            v13 = v4 | 2;
            if ((int)v29 == (int)((long)((unsigned long)*(unsigned char *)(v2 + 7) << 0x38) >> 0x3c))
              v13 = v4;
            if ((v9 == 4) || (v9 == 8)) {
              v5 = *(unsigned char *)(v2 + 0x6e);
              if (((v31 != (v5 & 1)) || ((((v32 != (v5 >> 1 & 1) || (v33 != (v5 >> 2 & 1))) || (v34 != (v5 >> 3 & 1))) || ((v35 != (v5 >> 4 & 1) || (v36 != (v5 >> 5 & 1))))))) || ((v37 != (v5 >> 6 & 1) || (((v38 != v5 >> 7 || (v39 != (*(unsigned char *)(v2 + 0x6f) & 1))) || (v40 != (*(unsigned char *)(v2 + 0x6f) >> 1 & 1)))))))
                v13 |= 8;
              if (v30 != *(unsigned char *)(v2 + 0x5c) >> 6) {
                v13 |= 0x10;
                goto label_2111a0;
              }
            }
            if (!v13)
              v13 = 0x20;
          }
label_2111a0:
          v15 = sidb::ConvRecordInfo2RecordStructure(v17,&v9,v12,v2);
          v20 = v15 & 0xffffffff;
          if (!(int)v15) {
            *(unsigned int *)(*(long *)&_ZN4sidb8gp_onmemE[v14 * 8] + v19 * 4) = v42;
            *(unsigned char *)(*(long *)&_ZN4sidb8gp_onmemE[v14 * 8] + v19 * 4) = *(unsigned char *)(*(long *)&_ZN4sidb8gp_onmemE[v14 * 8] + v19 * 4) & 0xfe;
            *(unsigned long *)(v18 + 0x8018) = sidb::ConvDefStructLocalTime2SiDBUInt64(v12);
            v19 = sidb::CalcChecksum(v18 + 0x8000,0x3ffc);
            *(int *)(v18 + 0xbffc) = (int)v19 + (int)(v19 / 0xfffffffb) * 5;
            v4 = *(unsigned int *)(v18 + 0x34);
            v19 = sidb::CalcChecksum(v2);
            *(short *)(v18 + 0x10000 + (unsigned long)(v3 * *(int *)(v18 + 0x30)) + v4) = (short)v19 + (short)(v19 / 0xfff1) * 0xf;
            v19 = sidb::CalcChecksum(v18 + 0x7c40,0x3bc);
            *(int *)(v18 + 0x7ffc) = (int)v19 + (int)(v19 / 0xfffffffb) * 5;
            sidb::SetFlushArea(v17,v3);
            sidb::SetFlushAreaHeader(v17);
            if ((a3 & 0xff) && (v13 || v6 & 1)) {
              v23 = 3;
              if (v6 & 1)
                v23 = 1;
              v8 = CONCAT44(v10,(unsigned int)v8);
              v24 = v9;
              v26 = v27;
              v25 = v13;
              sidb::IssueCallbackRecordChanged(&v8);
            }
          }
        }
        else {
          v20 = 0x403;
        }
        mpr::thread::rwLock::unlock(_ZN4sidb8g_rwlockE);
        mpr::thread::normalLock::lock(v1);
        *(int *)&_ZN4sidb30g_GetRootSetCancelRequestCountE[v14 * 4] = *(int *)&_ZN4sidb30g_GetRootSetCancelRequestCountE[v14 * 4] + -1;
        mpr::thread::normalLock::unlock(v1);
        goto label_211038;
      }
    }
  }
  v20 = 0x403;
label_211038:
  if (a2) {
    v11 = 0x300ff2470;
    v22 = v20;
    sub_1e8a70(0,&v11,0xc);
  }
  if (v43 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v16[8] = 0;
  *(unsigned long *)v16 = v20;
  return *(unsigned __int128 *)v16;
}
