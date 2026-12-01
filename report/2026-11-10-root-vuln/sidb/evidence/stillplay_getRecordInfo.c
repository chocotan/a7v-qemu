undefined16 mpr::stillplay::getRecordInfo(unsigned long a0,unsigned long a1,void *a2,bool a3)
{
  int v1; // w2
  char v2 [12]; // stack - 0x8a8
  char v3 [8]; // stack - 0x408
  unsigned long v4; // stack - 0x8d8 | stack - 0x908 | x2
  unsigned long v5; // stack - 0x928
  unsigned long v6; // stack - 0x908 | x2
  unsigned int v7; // stack - 0x918
  char v8 [4]; // stack - 0x7f8 | w0
  char v9 [228]; // stack - 0x168
  char v10 [8]; // stack - 0x920
  int v11; // stack - 0x8cc | stack - 0x8e8 | w0 | w1 | w20 | w22 | w25
  int v12; // stack - 0x8d0 | stack - 0x934 | w0 | w1
  unsigned int *v13; // x0 | x24
  unsigned long v14; // x0
  unsigned long v15; // x0
  unsigned long v16; // x0
  unsigned long *v17; // x0
  char v18 [16]; // x1:x0 | x21
  long *v19; // x0 | x20
  unsigned long v20; // x0 | x21
  unsigned int v21; // stack - 0x914
  int v22; // stack - 0x910 | w0 | w25
  unsigned long v23; // stack - 0x900 | x3
  unsigned long v24; // stack - 0x8f8 | x2
  unsigned long v25; // stack - 0x8f0 | x3
  unsigned long v26; // stack - 0x8e8 | x2
  unsigned long v27; // stack - 0x8e0 | x3
  unsigned long v28; // stack - 0x8d0 | stack - 0x900 | x3
  unsigned long v29; // stack - 0x8c8 | stack - 0x8f8 | x2
  unsigned long v30; // stack - 0x8c0 | stack - 0x8f0 | x3
  unsigned long v31; // stack - 0x8b8 | stack - 0x8e8 | x2
  unsigned long v32; // stack - 0x8b0 | stack - 0x8e0 | x3
  int v33; // stack - 0x89c | w0
  unsigned short v34; // stack - 0x7f4
  unsigned short v35; // stack - 0x7f0
  char *v36; // stack - 0x400 | x0 | x1
  unsigned short v37; // stack - 0x358
  unsigned long v38; // stack - 0x84 | x2
  unsigned long v39; // stack - 0x7c | x3
  unsigned long v40; // stack - 0x74 | x2
  unsigned long v41; // stack - 0x6c | x3
  unsigned long v42; // stack - 0x64 | x2
  unsigned long v43; // stack - 0x5c | x3
  long v44; // stack - 0x8 | x0 | x1
  
  v44 = *dat_4275e8;
  memset(v2,0,0xb0);
  v6 = 0;
  v23 = 0;
  v24 = 0;
  v25 = 0;
  v26 = 0;
  v27 = 0;
  memset(v3,0,0x400);
  mpr::stillplay::_init_get_if_t(v3);
  v13 = (unsigned int *)operator new(4);
  *v13 = 0;
  v14 = sub_e9ea8(a1);
  v15 = Fsys_Open(a1,&v5,1);
  v20 = v15 & 0xffffffff;
  if ((int)v15) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v11 = _ZN3mpr3log22log_remaine_size_errorE + -0xc;
    if (0 <= v11)
      _ZN3mpr3log22log_remaine_size_errorE = v11;
    v4 = 0x321002140;
    v28 = CONCAT44(((unsigned int *)&v28)[1],(int)v15);
    sub_e9ba4(0 <= v11,&v4,0xc);
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
label_eb270:
    v19 = NULL;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_eb278:
    v20 = 0xb;
    goto label_eb300;
  }
  v16 = sub_35015c(0x40000,0);
  if (!sub_350e24(v16,v2,1,v13)) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v11 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v11)
      _ZN3mpr3log22log_remaine_size_errorE = v11;
    v4 = 0x422002140;
    sub_e9ba4(0 <= v11,&v4,8);
    v20 = 2;
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    v19 = NULL;
    goto label_eb300;
  }
  sub_e9f64(v2,&v6);
  v11 = Fsys_Read(v5,v24,v23 & 0xffffffff);
  v26 = CONCAT44(((unsigned int *)&v26)[1],v11);
  v12 = Fsys_Close(v5);
  if (v12 || v11 < 1) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v28 = CONCAT44(v11,v12);
    v4 = 0x223002140;
    sub_e9ba4(0 <= v1,&v4,0x10);
    goto label_eb270;
  }
  v19 = (long *)stillutil::creater(v14 & 0xffffffff);
  if (!v19) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v11 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v11)
      _ZN3mpr3log22log_remaine_size_errorE = v11;
    v4 = 0x423102140;
    sub_e9ba4(0 <= v11,&v4,8);
label_eb450:
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    goto label_eb278;
  }
  v4 = v6;
  v28 = v23;
  v29 = v24;
  v30 = v25;
  v31 = v26;
  v32 = v27;
  v11 = libstill::ana_if(v19,&v4,0);
  if (v11) {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v21 = 3;
    v12 = _ZN3mpr3log22log_remaine_size_errorE + -0xc;
    if (0 <= v12)
      _ZN3mpr3log22log_remaine_size_errorE = v12;
    v7 = 0x24002140;
    v22 = v11;
    sub_e9ba4(0 <= v12,&v7,0xc);
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    goto label_eb450;
  }
  v36 = v8;
  sub_34168c(v19,v3);
  if (a3) goto label_eb300;
  if (v36[0x1d])
    ((char *)a2)[0x25] = v36[0x1e];
  if (v36[0x34]) {
    *(unsigned long *)((long)a2 + 0xc) = *(unsigned long *)&v36[0x36];
    ((unsigned int *)a2)[5] = *(unsigned int *)&v36[0x3e];
  }
  ((char *)a2)[0x6f8] = v36[0x24];
  v11 = v14;
  ((char *)a2)[0x6f9] = v36[0x25];
  switch(v11) {
    case 1:
      v17 = (unsigned long *)((long)a2 + 0x514);
      break;
    case 2:
      v17 = (unsigned long *)((long)a2 + 0x534);
      break;
    default:
      v20 = 3;
      goto label_eb590;
    case 4:
      v17 = (unsigned long *)((long)a2 + 0x554);
      break;
    case 8:
      v17 = (unsigned long *)((long)a2 + 0x574);
    
  }
  *v17 = v38;
  v17[1] = v39;
  v17[2] = v40;
  v17[3] = v41;
label_eb590:
  *(unsigned long *)((long)a2 + 0x6fb) = v42;
  *(unsigned long *)((long)a2 + 0x703) = v43;
  if (v11 != 2) { // branch-flip
    if (v11 != 4) { // branch-flip
      if (v11 == 1) {
        if (v8[0]) { // branch-flip
          ((unsigned short *)a2)[0x276] = v34;
          ((unsigned short *)a2)[0x277] = v35;
        }
        else {
          ((unsigned int *)a2)[0x13b] = 0;
        }
        ((unsigned short *)a2)[0x27e] = v37;
      }
    }
    else {
      if (v8[0]) { // branch-flip
        ((unsigned short *)a2)[0x27a] = v34;
        ((unsigned short *)a2)[0x27b] = v35;
      }
      else {
        ((unsigned int *)a2)[0x13d] = 0;
      }
      mpr::stillplay::_calc_image_area(v9,v10,&v7);
      ((unsigned short *)a2)[0x286] = (short)v7;
    }
  }
  else {
    if (v8[0]) { // branch-flip
      ((unsigned short *)a2)[0x278] = v34;
      ((unsigned short *)a2)[0x279] = v35;
    }
    else {
      ((unsigned int *)a2)[0x13c] = 0;
    }
    ((unsigned short *)a2)[0x282] = v37;
  }
label_eb300:
  if (v33)
    sub_350604(v33);
  if (v19)
    (**(void **)(*v19 + 8))(v19);
  operator delete(v13,4);
  if (v44 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v18[8] = 0;
  *(unsigned long *)v18 = v20;
  return *(unsigned __int128 *)v18;
}
