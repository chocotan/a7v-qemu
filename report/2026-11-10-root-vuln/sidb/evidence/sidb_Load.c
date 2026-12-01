unsigned int sidb::Load(int a0,char a1,unsigned long a2,unsigned long *a3,unsigned char a4,unsigned char a5)
{
  unsigned char v1; // w0
  short v2; // w25
  char *v3; // tmp
  char v4 [3112]; // stack - 0x2c48
  unsigned long v5; // stack - 0x2d00 | x1
  unsigned long v6; // stack - 0x2020
  char v7 [4]; // stack - 0x2d18
  char v8 [32]; // stack - 0x2ce8
  char v9 [4096]; // stack - 0x2008 | w1 | w27
  char v10 [4096]; // stack - 0x1008
  char v11 [32]; // stack - 0x2cc8
  char v12 [32]; // stack - 0x2ca8
  char v13 [32]; // stack - 0x2c88
  char v14 [32]; // stack - 0x2c68
  unsigned int v15; // stack - 0x2d1c
  unsigned int v16; // stack - 0x2cf4 | w0 | w1 | w22 | w25 | w3
  unsigned int v17; // stack - 0x2d30 | w0 | w1 | w5
  int v18; // w0
  unsigned long v19; // x0 | x1 | x2 | x22 | x26
  unsigned long v20; // stack - 0x2d50 | x0 | x4
  unsigned long v21; // x0
  unsigned long v22; // stack - 0x2d70 | x0 | x3
  unsigned long v23; // x0 | x2
  unsigned int v24; // stack - 0x2cf8 | w0 | w19 | w2
  int *v25; // stack - 0x2d70 | stack - 0x2d78 | x2 | x3
  char *v26; // x2
  int v27; // w2 | w25 | w26 | w3
  long v28; // stack - 0x2d78 | x3
  void *v29; // x19
  unsigned long v30; // x21 | x22
  int v31; // w24
  bool v32; // w25
  int v33; // w25
  long v34; // x22 | x26
  int *v35; // x26
  int v36; // stack - 0x2d78 | w0 | w1
  int v37; // stack - 0x2cf8 | stack - 0x2d14 | w0 | w20
  unsigned long v38; // stack - 0x2d10
  int v39; // stack - 0x2cf8 | stack - 0x2d14 | w0 | w19 | w20
  unsigned int v40; // stack - 0x2cf4 | w0 | w1 | w24
  unsigned int v41; // stack - 0x2cf0 | stack - 0x2d78 | w0 | w3
  unsigned int v42; // stack - 0x2cec
  unsigned long v43; // stack - 0x2018
  unsigned int v44; // stack - 0x2010
  char v45; // stack - 0x200c
  long v46; // stack - 0x8 | x1
  
  v46 = *dat_4275e8;
  v5 = 0x100502470;
  v40 = a4;
  v42 = 0;
  v39 = a0;
  v41 = a5;
  sub_1e8a70(0,&v5,0x18);
  v6 = 0;
  v43 = 0;
  v44 = 0;
  v45 = 0;
  mpr::msidconv::Set(_ZN4sidb10g_msidconvE,a0,(unsigned char)a1,*a3,&v6);
  v19 = mpr::msidconv::GetSlotID(_ZN4sidb10g_msidconvE,a0);
  v30 = v19 & 0xffffffff;
  sidb::evtRecordChangedParam::evtRecordChangedParam();
  osal_thread_id();
  memset(v4,0,0xc28);
  if (_ZN4sidb15g_pseudoMediaIdE != a0) { // branch-flip
    if ((int)v19 == -1) {
label_20f05c:
      v24 = 0x403;
      goto label_20e988;
    }
    v29 = *(void **)&_ZN4sidb5gp_dbE[v30 * 8];
    v9[0] = a1;
    sub_20e648(v8,v9,1);
    v10[0] = 0x3a;
    sub_20e648(v11,v10,1);
    sub_c5160(v8,v11);
    std::__cxx11::basic_string::basic_string(v13,std::__cxx11::basic_string::append(v12,a2));
    std::__cxx11::basic_string::basic_string(v14,std::__cxx11::basic_string::append(v13,a3));
    std::__cxx11::basic_string::operator=(&_ZN4sidb12g_dbFilePathB5cxx11E[v30 * 0x20],v14);
    std::__cxx11::basic_string::_M_dispose(v14);
    std::__cxx11::basic_string::_M_dispose(v13);
    std::__cxx11::basic_string::_M_dispose(v12);
    std::__cxx11::basic_string::_M_dispose(v11);
    std::__cxx11::basic_string::_M_dispose(v8);
    mpr::thread::rwLock::wrlock(_ZN4sidb8g_rwlockE);
    ((unsigned char *)&_ZN4sidb12gb_protectedE)[v30] = a5;
    if (*(int *)&_ZN4sidb10g_dbStatusE[v30 * 4] != 2) {
      v34 = 0x10000;
      if (!a4)
        v34 = 0xa00000;
      if (*(int *)&_ZN4sidb10g_dbStatusE[v30 * 4]) goto label_20eaa4;
label_20eabc:
      v21 = *(unsigned long *)&_ZN4sidb12g_dbFilePathB5cxx11E[v30 * 0x20];
      if (Fsys_FindFirst(v21,0xffffff80,v4)) // branch-flip
        v24 = 7;
      else {
        v24 = 3;
        if (a5)
          v24 = 1;
      }
      v16 = Fsys_Open(*(unsigned long *)&_ZN4sidb12g_dbFilePathB5cxx11E[v30 * 0x20],&_ZN4sidb12g_fsysHandleE[v30 * 8],v24);
      if (v16) { // branch-flip
        v5 = 0x552470;
label_20e8ec:
        v5 |= 0x200000000;
        v40 = v16;
label_20e8f8:
        v32 = 1;
        v39 = a0;
        sub_1e8a70(0,&v5,0x10);
      }
      else {
        v28 = 0;
        *(unsigned int *)&_ZN4sidb10g_dbStatusE[v30 * 4] = 1;
        do {
          v21 = Fsys_Read(*(unsigned long *)&_ZN4sidb12g_fsysHandleE[v30 * 8],v29,v34);
          v16 = v21;
          if ((int)v16 <= 0) {
            if (v16) {
              v5 = 0x200562470;
              v40 = v16;
              goto label_20e8f8;
            }
            if (v28 <= 0xffff) {
              v40 = 0;
              v5 = 0x100572470;
              v41 = v28;
              goto label_20ebec;
            }
            break;
          }
          v28 += (int)v16;
        } while (v28 < v34);
        v32 = (bool)(a4 & v28 != 0x10000);
        if (!v32) {
          if ((a4) || (((int *)v29)[0xb] == v28)) {
            v2 = ((short *)v29)[0x14];
            *(unsigned int *)&_ZN4sidb10g_dbStatusE[v30 * 4] = (v34 != 0x10000) + 2;
            if (v2 != 1) {
              v32 = 1;
              v24 = 0x405;
              goto label_20e960;
            }
            if (!memcmp(v29,_ZN4sidb7g_magicE,0x10)) {
              v19 = sidb::CalcChecksum(v29,0x3ffc);
              v20 = sidb::CalcChecksum((long)v29 + 0x7c40,0x3bc);
              v22 = sidb::CalcChecksum((long)v29 + 0x8000,0x3ffc);
              v23 = sidb::CalcChecksum((long)v29 + 0xc000,0x3ffc);
              if ((((((int *)v29)[0xfff] == (int)v19 + (int)(v19 / 0xfffffffb) * 5) && (v35 = &((int *)v29)[0x1000], ((int *)v29)[0x1fff] == (int)v20 + (int)(v20 / 0xfffffffb) * 5)) && (v27 = (int)v22 + (int)(v22 / 0xfffffffb) * 5, ((int *)v29)[0x2fff] == v27)) && (v27 = (int)v23 + (int)(v23 / 0xfffffffb) * 5, ((int *)v29)[0x3fff] == v27)) {
                v25 = &((int *)v29)[0x1f00];
                do {
                  v19 = sidb::CalcChecksum(v35,0x400);
                  if (*v25 != (int)v19 + (int)(v19 / 0xfffffffb) * 5) goto label_20ebf4;
                  v35 = &v35[0x100];
                  v25 = &v25[1];
                } while (&((int *)v29)[0x1f00] != v35);
                v26 = (char *)0x3aa00;
                if (a0 == _ZN4sidb15g_pseudoMediaIdE)
                  v26 = (char *)0x320;
                memset(*(void **)&_ZN4sidb8gp_onmemE[v30 * 8],0,(unsigned long)v26);
                v16 = ((unsigned int *)v29)[0x11];
                *(unsigned int *)&_ZN4sidb15g_usedRecordNumE[v30 * 4] = 0;
                v19 = 0;
                while (v17 = v19, v16 != v17) {
                  if (((unsigned long *)v29)[(unsigned long)(v17 >> 6) + 0x800] >> (v19 & 0x3f) & 1)
                    *(int *)&_ZN4sidb15g_usedRecordNumE[v30 * 4] = *(int *)&_ZN4sidb15g_usedRecordNumE[v30 * 4] + 1;
                  v19 = v17 + 1;
                }
                v34 = v30 * 0x1fe8;
                sidb::sidbhash::clear(&_ZN4sidb12g_stringHashE[v34]);
                sidb::sidbhash::clear(&_ZN4sidb12g_binaryHashE[v34]);
                sidb::sidbhash::clear(&_ZN4sidb17g_binaryArrayHashE[v34]);
                if (!a4) goto label_20e9d4;
                v31 = 0;
                v33 = 0;
                v27 = 0;
                v36 = 0;
                goto label_20ee3c;
              }
            }
          }
          else {
            v5 = 0x100592470;
            v21 = 0;
            v40 = v16;
            v41 = v28;
label_20ebec:
            v42 = 0;
            v39 = a0;
            sub_1e8a70(v21,&v5,0x18);
          }
label_20ebf4:
          v32 = 1;
          v24 = 0x406;
          goto label_20e960;
        }
        v5 = 0x100582470;
        v42 = 0;
        v39 = a0;
        v40 = v16;
        v41 = v28;
        sub_1e8a70(0,&v5,0x18);
      }
      v24 = 0x401;
      goto label_20e960;
    }
    if (a4) {
      v34 = 0x10000;
label_20eaa4:
      Fsys_Close(*(unsigned long *)&_ZN4sidb12g_fsysHandleE[v30 * 8]);
      *(unsigned int *)&_ZN4sidb10g_dbStatusE[v30 * 4] = 0;
      goto label_20eabc;
    }
    v27 = ((int *)v29)[0xb];
    v16 = Fsys_Seek(*(unsigned long *)&_ZN4sidb12g_fsysHandleE[v30 * 8],0x10000,0,0);
    if (v16) {
      v5 = 0x532470;
      goto label_20e8ec;
    }
    v16 = v27 - 0x10000;
    v17 = Fsys_Read(*(unsigned long *)&_ZN4sidb12g_fsysHandleE[v30 * 8],(long)v29 + 0x10000,v16);
    if ((long)(int)v17 != (unsigned long)v16) {
      v32 = 1;
      v24 = 0x404;
      v5 = 0x200542470;
      v40 = v17;
      v39 = a0;
      sub_1e8a70(0,&v5,0x10);
      goto label_20e960;
    }
    *(unsigned int *)&_ZN4sidb10g_dbStatusE[v30 * 4] = 3;
label_20e9d4:
    v31 = 0;
    v33 = 0;
    v27 = 0;
    v36 = 0;
    v19 = 0;
    while (v16 = v19, v16 < ((unsigned int *)v29)[0x11]) {
      if (((unsigned long *)v29)[(unsigned long)(v16 >> 6) + 0x800] >> (v19 & 0x3f) & 1) {
        v20 = v16 * ((int *)v29)[0xc];
        switch(((unsigned char *)v29)[v20 + 0x10000] & 0xf) {
          case 0:
            if (*(unsigned short *)((long)v29 + v20 + 0x10004) & 0xfffe) {
              v27 += 1;
              v1 = ((unsigned char *)v29)[v20 + 0x10007] & 0xf;
              if (4 <= v1) { // branch-flip
                if (v1 == 4)
                  v36 += 1;
              }
              else if (2 <= v1) // branch-flip
                v31 += 1;
              else if (v1 == 1)
                v33 += 1;
            }
            break;
          case 1:
            if ((((unsigned char *)v29)[v20 + 0x10008] & 1) && (!sidb::RestorateFilePath(v29,0,v19,v9,0x1000))) {
              v20 = sidb::sidbhash::string_hash(v9,strnlen(v9,0x106) & 0xffffffff);
              v3 = _ZN4sidb12g_stringHashE;
label_20ef80:
              sidb::sidbhash::regist(&v3[v30 * 0x1fe8],v20 & 0xffffffff,v19);
            }
            break;
          case 2:
            if ((((unsigned char *)v29)[v20 + 0x10008] & 1) && (!sidb::RestorateBinaryRecord(v29,v19,v10,0x1000,&v15))) {
              v20 = sidb::sidbhash::binary_hash(v10,v15);
              v3 = _ZN4sidb12g_binaryHashE;
              goto label_20ef80;
            }
            break;
          case 3:
            v17 = 0;
            do {
              v18 = *(unsigned short *)((long)v29 + v20 + 0x10006);
              if ((v18 >> (v17 & 0x1f) & 1U) && (!sidb::RestorateArrayBinaryRecordForLoad(v29,v19,v17,v10,&v15)))
                sidb::sidbhash::regist(&_ZN4sidb17g_binaryArrayHashE[v30 * 0x1fe8],sidb::sidbhash::binary_hash(v10,v15) & 0xffffffff,v19);
              v17 += 1;
            } while (v17 != 0x10);
          
        }
      }
      v19 = v16 + 1;
    }
label_20ee3c:
    if ((((((int *)v29)[0x1f20] != v27) || (((int *)v29)[0x1f21] != v33)) || (((int *)v29)[0x1f22] != v31)) || (((int *)v29)[0x1f23] != v36)) {
      ((int *)v29)[0x1f20] = v27;
      ((int *)v29)[0x1f21] = v33;
      ((int *)v29)[0x1f22] = v31;
      ((int *)v29)[0x1f23] = v36;
      v19 = sidb::CalcChecksum((long)v29 + 0x7c40,0x3bc);
      ((int *)v29)[0x1fff] = (int)v19 + (int)(v19 / 0xfffffffb) * 5;
    }
    v24 = 0;
    sub_1f3a68(&_ZN4sidb15g_flushArea_setE[v30 * 0x30]);
    v38 = 0xffffffff00000004;
    v37 = a0;
    sidb::IssueCallbackRecordChanged(v7);
  }
  else {
    if ((int)v19 == -1) goto label_20f05c;
    v32 = 0;
    v24 = 0x403;
label_20e960:
    if (*(int *)&_ZN4sidb10g_dbStatusE[v30 * 4]) {
      Fsys_Close(*(unsigned long *)&_ZN4sidb12g_fsysHandleE[v30 * 8]);
      *(unsigned int *)&_ZN4sidb10g_dbStatusE[v30 * 4] = 0;
    }
    if (!v32) goto label_20e988;
  }
  mpr::thread::rwLock::unlock(_ZN4sidb8g_rwlockE);
label_20e988:
  v5 = 0x3005f2470;
  v39 = v24;
  sub_1e8a70(0,&v5,0xc);
  if (v46 == *dat_4275e8)
    return v24;
  __stack_chk_fail(); // no-return
}
