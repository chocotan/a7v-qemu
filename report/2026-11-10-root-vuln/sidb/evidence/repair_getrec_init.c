########## 0xd8694
undefined16 mpr::RepairM4Inconsistencies(unsigned int a0,char *a1,unsigned int *a2,unsigned int *a3)
{
  unsigned int v1; // w0
  double v2; // d8 | ram 0x36ee40
  char v3 [32]; // stack - 0x768
  unsigned int v4; // stack - 0x748 | stack - 0x78c | w25
  char v5 [26]; // stack - 0x730
  char v6 [4]; // stack - 0x790
  char v7 [262]; // stack - 0x451
  char v8 [16]; // stack - 0x780 | w0
  int v9; // w0
  unsigned long v10; // x0
  char v11 [16]; // x19 | x1:x0
  long *v12; // ram 0x4275e8 | x1
  unsigned long v13; // x0 | x19
  unsigned int v14; // w23
  unsigned int v15; // stack - 0x748 | stack - 0x78c | w25
  unsigned int v16; // stack - 0x748 | stack - 0x78c | w25
  int v17; // stack - 0x788 | w0
  unsigned int v18; // stack - 0x770 | w0
  unsigned int v19; // stack - 0x76c | w0
  unsigned long v20; // stack - 0x744
  unsigned long v21; // stack - 0x73c
  unsigned short v22; // stack - 0x716
  unsigned int v23; // stack - 0x6e4 | w0
  char v24; // stack - 0x660 | w0
  char v25; // stack - 0x559 | w0
  char v26; // stack - 0x452 | w0
  char v27; // stack - 0x34b | w0
  char v28; // stack - 0x244 | w0
  unsigned int v29; // stack - 0x770 | stack - 0x98 | w0
  unsigned int v30; // stack - 0x76c | stack - 0x94 | w0
  unsigned int v31; // stack - 0x90
  unsigned int v32; // stack - 0x8c
  unsigned int v33; // stack - 0x88
  int v34; // stack - 0x14 | w0
  unsigned short v35; // stack - 0xf | w0
  long v36; // stack - 0x8 | x1 | x2
  
  v36 = *dat_4275e8;
  if (4 <= a0) { // branch-flip
    v15 = 0xffffffff;
    v12 = dat_4275e8;
  }
  else {
    v15 = *(unsigned int *)&_ZN3mpr10g_msidconvE[a0 * 0x80UL + 0x7c];
    v12 = (long *)_ZN3mpr10g_msidconvE;
  }
  sidb::set::set(v3,v12,0);
  v20 = 0xffff0000ffff;
  v21 = 0xffff0000ffff;
  v4 = v15;
  v10 = sidb::GetRootSet(1,&v4,5,0,1,0,v3);
  v2 = dat_36ee40;
  v13 = v10 & 0xffffffff;
  if ((int)v10) { // branch-flip
label_d8918:
    v13 = 2;
  }
  else {
    for (v14 = 0; v14 < (unsigned int)sidb::set::size(v3); v14 = v14 + 1) {
      sidb::recordInfo::clear(v5);
      if ((a1) && (*a1)) {
        v13 = 1;
        break;
      }
      v10 = sidb::set::at(v3,v14);
      if (sidb::Select(0xffffffff,v10 & 0xffffffff,v5,0)) goto label_d8918;
      if (((char *)&v35)[1]) {
        if ((mpr::GetRecordInfo((unsigned long)a0,v5)) || ((*a3 = v23, v26 && (mpr::stillplay::getRecordInfo(a0,v7,v5,1))))) {
label_d88c8:
          v9 = sidb::Delete(0xffffffff,sidb::set::at(v3,v14) & 0xffffffff,0,0);
        }
        else {
          v35 = 1;
          if (v34 == 1) {
            v9 = sub_187830(v15,v22,v8);
            if (v9) goto label_d88c8;
            if (v8[0]) {
              if (v24)
                v29 = v18;
              if (v27)
                v30 = v19;
              if (v26)
                v31 = 0;
              if (v25)
                v32 = 0;
              if (v28)
                v33 = 0;
            }
          }
          v9 = sidb::Update(0xffffffff,v5,0,1);
        }
        if (v9) goto label_d8918;
        v1 = *a2;
        *a2 = v1 + 1;
        if (!((v1 + 1) % 100)) {
          mpr::evtRepairProgressParam::evtRepairProgressParam(v6);
          v17 = (int)((double)*a2 * v2);
          v16 = v15;
          mpr::SetIssueEvent(0x1027,v6,0xc);
        }
      }
    }
  }
  sidb::set::~set(v3);
  if (v36 == *dat_4275e8) {
    *(unsigned long *)&v11[8] = 0;
    *(unsigned long *)v11 = v13;
    return *(unsigned __int128 *)v11;
  }
  __stack_chk_fail(); // no-return
}

########## 0x110b3c
int mpr::GetRecordInfo(unsigned int a0,void *a1)
{
  unsigned int v1; // w1
  unsigned long v2; // stack - 0x120
  char v3 [12]; // stack - 0x168
  unsigned long v4; // stack - 0xb8 | x1
  char v5 [20]; // stack - 0x60
  unsigned int *v6; // stack - 0x198 | x1
  unsigned int v7; // stack - 0x1c0
  char v8 [4]; // stack - 0x1bc
  unsigned long v9; // stack - 0x180
  char v10 [32]; // stack - 0xd8
  unsigned long v11; // stack - 0x1a8 | x0
  unsigned long v12; // stack - 0x1b8
  int v13; // stack - 0x1b0 | w0 | w20 | w24
  int v14; // w0 | w20
  unsigned int v15; // w0 | w1
  unsigned int v16; // stack - 0x78 | w0 | w2
  unsigned int *v17; // stack - 0x198 | x1
  int v18; // stack - 0x1b0 | w0 | w20 | w24
  unsigned long v19; // stack - 0x1a0 | x1
  unsigned int *v20; // stack - 0x190 | x4
  unsigned long v21; // stack - 0x188
  unsigned long v22; // stack - 0x178
  unsigned long v23; // stack - 0x170
  unsigned long v24; // stack - 0x15c | x1
  unsigned long v25; // stack - 0x154 | x1
  unsigned long v26; // stack - 0x14c | x1
  unsigned int v27; // stack - 0x144 | w0
  unsigned short v28; // stack - 0x13c | w1
  unsigned long v29; // stack - 0x134 | x0
  unsigned long v30; // stack - 0x12c | x0
  unsigned int v31; // stack - 0x118 | w0
  unsigned long v32; // stack - 0x114 | x1
  unsigned long v33; // stack - 0x10c | x1
  unsigned long v34; // stack - 0x104 | x1
  unsigned int v35; // stack - 0xfc | w0
  unsigned short v36; // stack - 0xf4 | w1
  unsigned long v37; // stack - 0xec | x0
  unsigned long v38; // stack - 0xe4 | x0
  char v39; // stack - 0xb0 | w0
  unsigned long v40; // stack - 0xa4 | x2
  unsigned long v41; // stack - 0x9c | x3
  unsigned long v42; // stack - 0x94 | x2
  unsigned long v43; // stack - 0x8c | x3
  unsigned long v44; // stack - 0x84 | x0
  unsigned int v45; // stack - 0x7c | w1
  unsigned int v46; // stack - 0x78 | w2
  unsigned int v47; // stack - 0x74 | w1
  unsigned int v48; // stack - 0x70 | w1
  unsigned int v49; // stack - 0x6c | w1
  char v50; // stack - 0x68 | w0
  unsigned long v51; // stack - 0x4c | x2
  unsigned long v52; // stack - 0x44 | x3
  unsigned long v53; // stack - 0x3c | x2
  unsigned long v54; // stack - 0x34 | x3
  unsigned long v55; // stack - 0x2c | x0
  unsigned int v56; // stack - 0x24 | w1
  int v57; // stack - 0x20 | w1
  unsigned int v58; // stack - 0x1c | w1
  unsigned int v59; // stack - 0x18 | w1
  unsigned int v60; // stack - 0x14 | w1
  long v61; // stack - 0x8 | x0 | x2
  
  v61 = *dat_4275e8;
  v2 = 0x301302110;
  v31 = a0;
  sub_f02f8(0,&v2,0xc);
  sub_f187c(v3);
  sub_f187c(&v2);
  sub_f0bc0(&v4);
  sub_f0bc0(v5);
  v6 = NULL;
  v20 = NULL;
  v21 = 0;
  v9 = 0;
  v22 = 0;
  v23 = 0;
  v13 = mpr::GetRecordInfoFromMp4((long)a1 + 0xd1,v3);
  if (!v13) {
    v14 = mpr::GetRecordInfoFromNrtMeta((long)a1 + 0xd1,&v4,&v6,&v7);
    v13 = v14;
    if (!v14) {
      if (((char *)a1)[0x3e5]) {
        v13 = mpr::GetRecordInfoFromMp4((long)a1 + 0x3e6,&v2);
        if ((v13) || (v13 = mpr::GetRecordInfoFromNrtMeta((long)a1 + 0x3e6,v5,&v9,v8), v13)) goto label_110f70;
      }
      if (((char *)a1)[0x4ec]) {
        sub_f0588(v10,(long)a1 + 0x4ed);
        v13 = mpr::GetAudioParamFromWav(v10,&v11);
        std::__cxx11::basic_string::_M_dispose(v10);
        if (v13) goto label_110f70;
      }
      *(unsigned long *)((long)a1 + 0xc) = v4;
      ((unsigned long *)a1)[5] = v24;
      ((char *)a1)[0x14] = v39;
      ((unsigned long *)a1)[6] = v25;
      ((char *)a1)[0x26] = 1;
      ((unsigned long *)a1)[7] = v26;
      ((unsigned short *)a1)[0xb] = 0;
      ((unsigned int *)a1)[0x10] = v27;
      ((unsigned short *)a1)[0x22] = v28;
      v15 = mpr::pconv::ConvertFrameRateToNumer();
      v16 = v46;
      if (v46 == 0x3e9)
        v16 = 1000;
      v1 = 0;
      if (v16)
        v1 = v45 / v16;
      if (v1 == (v15 & 0xffff))
        v1 = 0;
      ((unsigned short *)a1)[0x23] = (short)v1;
      ((unsigned long *)a1)[9] = v44;
      if (0x2c <= v47) // branch-flip
        v16 = 0xffff;
      else {
        v16 = dat_36f5c0[v47];
      }
      ((unsigned int *)a1)[0x14] = v16;
      if (8 <= v48) // branch-flip
        v16 = 0xffff;
      else {
        v16 = (unsigned char)""[v48];
      }
      ((unsigned int *)a1)[0x15] = v16;
      if (5 <= v49) // branch-flip
        v16 = 0xffff;
      else {
        v16 = (unsigned char)((char *)0x36f5f4)[v49];
      }
      ((unsigned int *)a1)[0x16] = v16;
      ((unsigned long *)a1)[0x13] = v29;
      ((unsigned long *)a1)[0x14] = v30;
      ((char *)a1)[0x94] = 1;
      ((unsigned long *)a1)[0xc3] = v40;
      ((unsigned long *)a1)[0xc4] = v41;
      ((unsigned long *)a1)[0xc5] = v42;
      ((unsigned long *)a1)[0xc6] = v43;
      if (((char *)a1)[0x3e5]) {
        ((char *)a1)[0x5c] = 1;
        ((unsigned long *)a1)[0xc] = v32;
        ((unsigned int *)a1)[0x1e] = v35;
        ((unsigned long *)a1)[0xd] = v33;
        ((unsigned long *)a1)[0xe] = v34;
        ((unsigned short *)a1)[0x3e] = v36;
        v16 = mpr::pconv::ConvertFrameRateToNumer();
        if (v57 == 0x3e9)
          v46 = 1000;
        v15 = 0;
        if (v46)
          v15 = v56 / v46;
        if (v15 == (v16 & 0xffff))
          v15 = 0;
        ((unsigned short *)a1)[0x3f] = (short)v15;
        ((unsigned long *)a1)[0x10] = v55;
        if (0x2c <= v58) // branch-flip
          v16 = 0xffff;
        else {
          v16 = dat_36f5c0[v58];
        }
        ((unsigned int *)a1)[0x22] = v16;
        if (8 <= v59) // branch-flip
          v16 = 0xffff;
        else {
          v16 = (unsigned char)""[v59];
        }
        ((unsigned int *)a1)[0x23] = v16;
        if (5 <= v60) // branch-flip
          v16 = 0xffff;
        else {
          v16 = (unsigned char)((char *)0x36f5f4)[v60];
        }
        ((unsigned int *)a1)[0x24] = v16;
        ((char *)a1)[0xa8] = 1;
        *(unsigned long *)((long)a1 + 0xac) = v37;
        *(unsigned long *)((long)a1 + 0xb4) = v38;
        ((unsigned long *)a1)[0xcf] = v51;
        ((unsigned long *)a1)[0xd0] = v52;
        ((unsigned long *)a1)[0xd1] = v53;
        ((unsigned long *)a1)[0xd2] = v54;
      }
      for (v17 = v6; v17 != v20; v17 = &v17[1]) {
        switch(*v17) {
          case 0:
            ((char *)a1)[0x711] = 1;
            break;
          case 1:
            ((char *)a1)[0x712] = 1;
            break;
          case 2:
            ((char *)a1)[0x713] = 1;
            break;
          case 3:
            ((char *)a1)[0x714] = 1;
            break;
          case 4:
            ((char *)a1)[0x715] = 1;
            break;
          case 5:
            ((char *)a1)[0x716] = 1;
            break;
          case 6:
            ((char *)a1)[0x717] = 1;
            break;
          case 7:
            ((char *)a1)[0x718] = 1;
            break;
          case 8:
            ((char *)a1)[0x719] = 1;
            break;
          case 9:
            ((char *)a1)[0x710] = 1;
          
        }
      }
      ((char *)a1)[0x720] = v50;
      mpr::ConvClipStatusTypeNrtDef2Sidb(v7,(long)a1 + 0x70c);
      v13 = v14;
      if (((char *)a1)[0x4ec]) {
        ((char *)a1)[0xbc] = 1;
        ((unsigned long *)a1)[0x18] = v11;
        ((unsigned long *)a1)[0x19] = v19;
      }
    }
  }
label_110f70:
  v12 = 0x301312110;
  v18 = v13;
  sub_f02f8(0,&v12,0xc);
  sub_101be0(&v9);
  sub_101be0(&v6);
  if (v61 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v13;
}

########## 0x1f3a9c
unsigned long sidb::Init(long *a0) // ternary
{
  unsigned long v1 [2]; // stack - 0xb0
  unsigned long v2; // stack - 0x88
  unsigned long v3; // stack - 0x70
  void *v4; // stack - 0xc8 | x0
  unsigned long v5; // stack - 0xc0
  int v6; // w0 | w1
  char *v7; // x0
  void *v8; // stack - 0xc8 | x0
  unsigned long v9; // x0
  unsigned int v10; // w1
  long v11; // x1
  unsigned long *v12; // x19
  char *v13; // x20
  unsigned int v14; // w21 | w22
  unsigned long *v15; // x21
  long v16; // x0 | x22
  unsigned long *v17; // x26
  unsigned long *v18; // x26
  unsigned int v19; // stack - 0xb8
  void *v20; // stack - 0xa0
  unsigned long v21; // stack - 0x80
  unsigned int v22; // stack - 0x78
  char v23; // stack - 0x74
  unsigned long v24; // stack - 0x68
  unsigned long v25; // stack - 0x60
  unsigned long v26; // stack - 0x58
  unsigned long v27; // stack - 0x50
  unsigned long v28; // stack - 0x48
  unsigned long v29; // stack - 0x40
  unsigned long v30; // stack - 0x38
  unsigned long v31; // stack - 0x30
  unsigned long v32; // stack - 0x28
  unsigned long v33; // stack - 0x20
  unsigned long v34; // stack - 0x18
  unsigned int v35; // stack - 0x10
  long v36; // stack - 0x8 | x1 | x2
  
  v36 = *dat_4275e8;
  v1[0] = 0x400102470;
  sub_1e8a70(0,v1,8);
  v2 = 0;
  v21 = 0;
  v22 = 0;
  v23 = 0;
  v3 = 0;
  v24 = 0;
  v25 = 0;
  v26 = 0;
  v27 = 0;
  v28 = 0;
  v29 = 0;
  v30 = 0;
  v31 = 0;
  v32 = 0;
  v33 = 0;
  v34 = 0;
  v35 = 0;
  if (*a0)
    std::vector::push_back(_ZN4sidb27gp_evtRecordChangedFunc_vecE,a0);
  v14 = *(unsigned int *)&a0[1];
  if (!v14) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v6 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v6)
      _ZN3mpr3log22log_remaine_size_errorE = v6;
    v1[0] = 0x400112470;
    sub_1e8a70(0 <= v6,v1,8);
    v14 = 5;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  }
  v16 = 0;
  do {
    v11 = v16 * 4;
    v16 += 1;
    mpr::msidconv::Set(_ZN4sidb10g_msidconvE,*(unsigned int *)((long)a0 + v11 + 0xc),0,&v3,&v2);
  } while ((unsigned int)v16 < v14);
  for (; v14 != 5; v14 = v14 + 1) {
    mpr::msidconv::Set(_ZN4sidb10g_msidconvE,0xffff,0,&v3,&v2);
  }
  mpr::msidconv::Set(_ZN4sidb10g_msidconvE,*(unsigned int *)&a0[4],0x5a,&v3,&v2);
  v16 = 0;
  v15 = (unsigned long *)_ZN4sidb5gp_dbE;
  _ZN4sidb15g_pseudoMediaIdE = *(int *)&a0[4];
  v12 = (unsigned long *)_ZN4sidb8gp_onmemE;
  v17 = (unsigned long *)_ZN4sidb12g_dbFilePathB5cxx11E;
  do {
    v11 = v16 * 4;
    v17[1] = 0;
    *(unsigned long *)&_ZN4sidb5gp_dbE[v16 * 8] = 0;
    *(unsigned long *)&_ZN4sidb8gp_onmemE[v16 * 8] = 0;
    *(unsigned int *)&_ZN4sidb10g_dbStatusE[v11] = 0;
    *(unsigned int *)&_ZN4sidb15g_usedRecordNumE[v11] = 0;
    ((char *)&_ZN4sidb12gb_protectedE)[v16] = 0;
    *(unsigned int *)&_ZN4sidb30g_GetRootSetCancelRequestCountE[v11] = 0;
    v18 = &v17[4];
    *(char *)*v17 = 0;
    v11 = v16 * 0x30;
    v16 += 1;
    sub_1f3a68(&_ZN4sidb15g_flushArea_setE[v11]);
    v17 = v18;
  } while (v16 != 5);
  if (Backup_nread(0xa50000,&_ZN4sidb9g_macAddrE,6) == 6) {
    v13 = _ZN4sidb10g_msidconvE;
    v14 = 0;
label_1f3cdc:
    v16 = 0;
    v10 = 0;
    do {
      v11 = v16 + 0x7c;
      v16 += 0x80;
      if (*(int *)&_ZN4sidb10g_msidconvE[v11] != 0xffff && *(int *)&_ZN4sidb10g_msidconvE[v11] != -1)
        v10 += 1;
    } while (v16 != 0x200);
    if (v10 <= v14) {
      _ZN4sidb15sb_threadActiveE = 1;
      mpr::ThreadInfo::GetThreadInfo(0x7c,v1);
      v20 = Thread;
      osal_create_waitable_thread(v1,&_ZN4sidb14s_threadHandleE);
      v5 = 0x3001f2470;
      v19 = 0;
      sub_1e8a70(0,&v5,0xc);
      v9 = 0;
      goto label_1f3e3c;
    }
    if ((void *)*v15) {
      free((void *)*v15);
      *v15 = 0;
    }
    if (4 <= v14) // branch-flip
      v6 = -1;
    else {
      v6 = *(int *)&v13[0x7c];
    }
    if (_ZN4sidb15g_pseudoMediaIdE != v6) { // branch-flip
      if (posix_memalign(&v4,0x1000,0xa00000)) {
        *(unsigned long *)&_ZN4sidb5gp_dbE[v14 * 8UL] = 0;
label_1f3d7c:
        v9 = 0x401;
        goto label_1f3e3c;
      }
      v8 = v4;
    }
    else {
      v8 = malloc(0x17d00);
    }
    *v15 = (unsigned long)v8;
    if (!v8) goto label_1f3d7c;
    if ((void *)*v12) {
      free((void *)*v12);
      *v12 = 0;
    }
    if (4 <= v14) // branch-flip
      v6 = -1;
    else {
      v6 = *(int *)&v13[0x7c];
    }
    v7 = (_ZN4sidb15g_pseudoMediaIdE != v6) ? (char *)0x3aa00 : (char *)0x320; // branch-flip
    v8 = malloc((unsigned long)v7);
    *v12 = (unsigned long)v8;
    if (!v8) goto label_1f3d7c;
    v14 += 1;
    v12 = &v12[1];
    v13 = &v13[0x80];
    v15 = &v15[1];
    goto label_1f3cdc;
  }
  v9 = 0x407;
label_1f3e3c:
  if (v36 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v9;
}

