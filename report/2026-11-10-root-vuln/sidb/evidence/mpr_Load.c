void mpr::_Load(struct_0 *a0)
{
  char *v1; // x28
  unsigned int v2; // w22
  unsigned char v3; // stack - 0xee8
  unsigned long v4; // stack - 0xe68 | x0
  char *v5; // stack - 0xe50 | x0
  unsigned short v6; // stack - 0xdd8 | w3
  char v7 [16]; // stack - 0xe40
  unsigned int v8; // stack - 0xe98 | w0
  char v9 [24]; // stack - 0xe10
  char v10 [38]; // stack - 0xc30
  char v11 [32]; // stack - 0xe30
  char v12 [4]; // stack - 0xd50
  unsigned long v13; // stack - 0xe80 | x2
  unsigned int v14; // stack - 0xe94
  unsigned long v15; // stack - 0xe90
  unsigned char v16; // stack - 0xe9a | w0
  unsigned char v17; // stack - 0xe99 | w0 | w1
  bool v18; // stack - 0xef0 | tmpzr | w1 | zr
  bool v19; // stack - 0xed4 | tmpzr | w0 | zr
  bool v20; // stack - 0xee0 | tmpzr | w0 | zr
  int v21; // stack - 0xee0 | w0 | w1
  long v22; // ram 0x4a15e0 | x0 | x28
  unsigned long v23; // x0 | x1
  unsigned long v24; // stack - 0xe68 | stack - 0xe80 | x0 | x2
  long v25; // stack - 0xef0 | x1 | x2
  unsigned long v26; // x1
  unsigned int v27; // stack - 0xed0 | w3
  unsigned int v28; // w1 | w4
  unsigned long v29; // x19
  unsigned int v30; // stack - 0xd44 | stack - 0xe5c | stack - 0xe74 | stack - 0xe88 | w24
  char v31; // w25
  unsigned int v32; // stack - 0xd44 | stack - 0xe5c | stack - 0xe74 | stack - 0xe88 | w24
  unsigned int v33; // stack - 0xe84 | stack - 0xe98 | w0
  unsigned int v34; // stack - 0xe78 | stack - 0xe98 | w0
  unsigned int v35; // stack - 0xd44 | stack - 0xe5c | stack - 0xe74 | stack - 0xe88 | w24
  unsigned char v36; // stack - 0xe70 | w0
  unsigned char v37; // stack - 0xe6f | stack - 0xe9a | w0
  char v38; // stack - 0xe6e
  unsigned int v39; // stack - 0xe60 | stack - 0xe98 | w0
  unsigned int v40; // stack - 0xd44 | stack - 0xe5c | stack - 0xe74 | stack - 0xe88 | w24
  unsigned char v41; // stack - 0xe58 | w0
  unsigned char v42; // stack - 0xe57 | w0
  char v43; // stack - 0xe56
  unsigned long v44; // stack - 0xe48
  unsigned int v45; // stack - 0xdf8 | w1
  unsigned int v46; // stack - 0xdf4 | w1
  unsigned short v47; // stack - 0xdd6
  unsigned long v48; // stack - 0xdd4 | x1
  unsigned long v49; // stack - 0xdcc | x1
  unsigned int v50; // stack - 0xd74 | w1
  unsigned short v51; // stack - 0xd70 | w1
  unsigned int v52; // stack - 0xd4c | w0
  unsigned int v53; // stack - 0xd48 | stack - 0xe98 | w0
  unsigned int v54; // stack - 0xd44 | stack - 0xe5c | stack - 0xe74 | stack - 0xe88 | w24
  unsigned char v55; // stack - 0xd40 | w0
  unsigned char v56; // stack - 0xd3f | stack - 0xe99 | w0
  char v57; // stack - 0xd3e
  unsigned char v58; // stack - 0xc0a | w0 | w1
  long v59; // stack - 0x8 | x1
  
  v59 = *dat_4275e8;
  v4 = 0x404002300;
  sub_d6654(0,&v4,8);
  v2 = a0->field_0x0;
  v29 = v2;
  if (4 <= v2) { // branch-flip
    v30 = 0xffffffff;
    v31 = 0;
  }
  else {
    v31 = _ZN3mpr10g_msidconvE[v29 * 0x80];
    v30 = *(unsigned int *)&_ZN3mpr10g_msidconvE[v29 * 0x80 + 0x7c];
  }
  v5 = v7;
  v8 = 0;
  v14 = 0;
  v44 = 0;
  v7[0] = 0;
  v21 = Fsys_GetDriveInfo((unsigned char)v31,&v6);
  v22 = _ZN3mpr13gp_paramBoardE;
  if (v21) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v21 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v21)
      _ZN3mpr3log22log_remaine_size_errorE = v21;
    v4 = 0x404012180;
    sub_d6654(0 <= v21,&v4,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    *(char *)(_ZN3mpr13gp_paramBoardE + v29 * 0x2c + 0x4c) = 0;
    mpr::EventError::Update(&v8,0xb);
    v18 = 0;
    v19 = 0;
  }
  else {
    v25 = _ZN3mpr13gp_paramBoardE + v29 * 0x2c;
    *(char *)(v25 + 0x4c) = 1;
    v21 = mpr::ConvertDeviceTypeFsysToDefStruct(v47);
    *(int *)(v25 + 0x50) = v21;
    *(unsigned int *)(v25 + 0x54) = ((unsigned int)v6 - 1 <= 1) + 1;
    v28 = (unsigned int)v51 - 1 & 0xffff;
    if (0x10 <= v28) // branch-flip
      v28 = 0;
    else {
      v28 = dat_36ee50[v28];
    }
    v25 = v22 + v29 * 0x2c;
    v22 += v29 * 0x2c + 0x50;
    *(unsigned int *)(v25 + 0x58) = v28;
    *(unsigned long *)(v22 + 0xc) = v48;
    *(unsigned long *)(v22 + 0x14) = v49;
    *(unsigned int *)(v25 + 0x6c) = v50;
    v18 = (v6 & 0x87) != 0;
    v19 = v21 == 3;
  }
  if (Fsys_GetFreeSpace((unsigned char)v31,v9)) { // branch-flip
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v21 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v21)
      _ZN3mpr3log22log_remaine_size_errorE = v21;
    v4 = 0x404022180;
    sub_d6654(0 <= v21,&v4,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    *(char *)(_ZN3mpr13gp_paramBoardE + v29 * 0x2c + 0x4c) = 0;
    mpr::EventError::Update(&v8,0xb);
  }
  else {
    v22 = _ZN3mpr13gp_paramBoardE + v29 * 0x2c;
    *(unsigned int *)(v22 + 0x70) = v46;
    *(unsigned int *)(v22 + 0x74) = v45;
  }
  std::__cxx11::basic_string::operator=(&v5,(unsigned char)v31);
  v1 = &a0->field_0x4[0xc];
  std::__cxx11::basic_string::operator+=(&v5,":");
  std::__cxx11::basic_string::operator+=(&v5,v1);
  std::__cxx11::basic_string::operator+=(&v5,"/PRIVATE/DATABASE/DATABASE.BIN");
  v23 = Fsys_FindFirst(v5,0xffffff80,v10);
  if ((int)v23) { // branch-flip
    if ((int)v23 == 2) goto label_dfacc;
label_dfbfc:
    v23 = 0xb;
  }
  else {
    if (!(v58 >> 4 & 1)) {
      if ((!(v58 & 1)) || (v21 = Fsys_Chmod(v5,0), !v21)) goto label_dfc08;
      goto label_dfbfc;
    }
    v4 = 0x404032180;
    sub_d6654(v23,&v4,8);
label_dfacc:
    v23 = 4;
  }
  mpr::EventError::Update(&v8,v23);
label_dfc08:
  sub_d67ac(v11,v1);
  sub_d67ac(v12,"/PRIVATE/DATABASE/DATABASE.BIN");
  v21 = sidb::Load(v30,(unsigned char)v31,v11,v12,0,v18);
  std::__cxx11::basic_string::_M_dispose(v12);
  std::__cxx11::basic_string::_M_dispose(v11);
  if (v21) // branch-flip
    mpr::EventError::Update(&v8,2);
  else {
    ((char *)&_ZN3mpr13sb_sidbLoadedE)[v29] = 1;
  }
  sub_d67ac(v12,v1);
  mpr::EventError::Update(&v8,sub_1878c0(v30,(unsigned char)v31,v12) & 0xffffffff);
  std::__cxx11::basic_string::_M_dispose(v12);
  std::__cxx11::basic_string::operator=(&v5,(unsigned char)v31);
  std::__cxx11::basic_string::operator+=(&v5,":");
  std::__cxx11::basic_string::operator+=(&v5,v1);
  if (v19)
    std::__cxx11::basic_string::operator+=(&v5,"/PRIVATE");
  std::__cxx11::basic_string::operator+=(&v5,"/M4ROOT/MEDIAPRO.XML");
  v24 = Fsys_FindFirst(v5,0xffffff80,v10);
  v26 = v24 & 0xffffffff;
  if ((int)v24) { // branch-flip
    if ((int)v24 != 2)
      v26 = 0xb;
    mpr::EventError::Update(&v8,v26);
    v20 = 0;
  }
  else {
    v20 = (v58 & 0x11) == 1;
    sub_224008(v2,v5);
    v24 = sub_224198(v2,v18,v20);
    if ((int)v24) { // branch-flip
      mpr::EventError::Update(&v8,v24 & 0xffffffff);
      sub_2252ec(v2);
    }
    else {
      ((char *)&_ZN3mpr17sb_mediaProLoadedE)[v29] = 1;
    }
  }
  std::__cxx11::basic_string::operator=(&v5,(unsigned char)v31);
  std::__cxx11::basic_string::operator+=(&v5,":");
  std::__cxx11::basic_string::operator+=(&v5,v1);
  std::__cxx11::basic_string::operator+=(&v5,"/DCIM");
  v21 = Fsys_FindFirst(v5,0x10,v10);
  if (v21) { // branch-flip
    if (v21 != 2)
      mpr::EventError::Update(&v8,2);
    v27 = 0;
    v3 = 0;
  }
  else {
    v27 = 1;
    v3 = v58 & 1;
  }
  sub_d67ac(v12,v1);
  mpr::EventError::Update(&v8,sub_16dde4(v2,(unsigned char)v31,v12,v27,v3) & 0xffffffff);
  std::__cxx11::basic_string::_M_dispose(v12);
  v16 = 0;
  v17 = 0;
  if ((((char *)&_ZN3mpr13sb_sidbLoadedE)[v29]) && (((char *)&_ZN3mpr17sb_mediaProLoadedE)[v29])) {
    v15 &= 0xffffffff00000000;
    v13 = 0;
    v4 = 0;
    v24 = mpr::ProvisionalRepairDcf(v2,0,&v15,&v16,&v14,&v13);
    if ((int)v24)
      ((char *)&_ZN3mpr13sb_sidbLoadedE)[v29] = 0;
    mpr::EventError::Update(&v8,v24 & 0xffffffff);
    v24 = mpr::ProvisionalRepairM4(v2,0,0,&v15,&v17,&v4);
    if ((int)v24)
      ((char *)&_ZN3mpr13sb_sidbLoadedE)[v29] = 0;
    mpr::EventError::Update(&v8,v24 & 0xffffffff);
    if ((v16) || (v17)) {
      v24 = v13;
      if ((v13 & 0x7ffffffffff) <= (v4 & 0x7ffffffffff))
        v24 = v4;
      sidb::SetHeaderParam(v30,3,v24);
    }
    if (!((char *)&_ZN3mpr13sb_sidbLoadedE)[v29])
      sidb::Unload(v30);
    if (!((char *)&_ZN3mpr17sb_mediaProLoadedE)[v29]) {
      sub_2242a0(v2);
      sub_2252ec(v2);
    }
  }
  mpr::evtLoadStillFinishedParam::evtLoadStillFinishedParam(&v13);
  v38 = 0;
  v34 = v8;
  v13 = CONCAT44(a0->field_0x17d8,(unsigned int)v13);
  v36 = ((unsigned char *)&_ZN3mpr13sb_sidbLoadedE)[v29] & ((unsigned char *)&_ZN3mpr17sb_mediaProLoadedE)[v29] ^ 1;
  v37 = v16;
  v35 = v30;
  mpr::SetIssueEvent(0x1000,&v13,0x14);
  sub_d67ac(v12,v1);
  mpr::EventError::Update(&v8,sub_173e58(v2,(unsigned char)v31,v19,v12) & 0xffffffff);
  std::__cxx11::basic_string::_M_dispose(v12);
  mpr::evtLoadMovieFinishedParam::evtLoadMovieFinishedParam(v12);
  v53 = v8;
  v52 = a0->field_0x17d8;
  v55 = ((unsigned char *)&_ZN3mpr13sb_sidbLoadedE)[v29] & ((unsigned char *)&_ZN3mpr17sb_mediaProLoadedE)[v29] ^ 1;
  v56 = v17;
  v57 = 0;
  v54 = v30;
  mpr::SetIssueEvent(0x1001,v12,0x11c);
  mpr::NotifyMovieContentsChanged(v30);
  sub_176ea8(v2,1);
  mpr::SetStillRecStatusInLoad(v2,&v14,v18,v3);
  mpr::SetMovieRecStatusInLoad(v2,v18,v20,0,0);
  if (mpr::CheckRecordTarget(v30) & 0xff)
    mpr::EventError::Update(&v8,mpr::capidtbl::RemakeCapIdTbl(0) & 0xffffffff);
  mpr::evtLoadFinishedParam::evtLoadFinishedParam(&v4);
  v39 = v8;
  v4 = CONCAT44(a0->field_0x17d8,(unsigned int)v4);
  v43 = 0;
  v41 = ((unsigned char *)&_ZN3mpr13sb_sidbLoadedE)[v29] & ((unsigned char *)&_ZN3mpr17sb_mediaProLoadedE)[v29] ^ 1;
  v42 = v16 | v17;
  v40 = v30;
  mpr::SetIssueEvent(0x1002,&v4,0x14);
  v15 = 0x2040f2300;
  v33 = v8;
  v32 = v30;
  sub_d6654(0,&v15,0x10);
  std::__cxx11::basic_string::_M_dispose(&v5);
  if (v59 == *dat_4275e8)
    return;
  __stack_chk_fail(); // no-return
}
