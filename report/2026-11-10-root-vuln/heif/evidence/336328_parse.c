undefined16 sub_336328(unsigned long *a0,struct_0 *a1,int *a2)
{
  char *v1; // x20
  unsigned int v2; // stack - 0x110 | w0
  unsigned long v3; // stack - 0x98 | x20
  unsigned short v4; // stack - 0xcc
  int v5; // stack - 0x88 | w0
  short v6; // stack - 0xca | w1
  long v7; // stack - 0xa8 | x20
  unsigned short v8; // stack - 0xb8
  unsigned long v9; // stack - 0xc8 | x0
  bool v10; // ng | stack - 0x114 | tmpng | w0 | w20
  unsigned short v11; // stack - 0xd6 | w0
  unsigned int v12; // stack - 0x98 | w0
  int v13; // stack - 0x10c | stack - 0x90 | w0 | w1 | w23
  unsigned int v14; // w0
  unsigned long v15; // x0 | x24
  unsigned long v16; // x0
  char v17 [16]; // x19 | x1:x0 | x20 | x25
  unsigned long v18; // x0 | x2
  unsigned long v19; // x0 | x19 | x20 | x25
  unsigned long v20; // x0 | x20
  unsigned long v21; // x20 | x25
  int *v22; // x2 | x23 | x26
  unsigned short v23; // stack - 0xc0 | w0
  unsigned char v24; // stack - 0xb6 | w0
  unsigned char v25; // stack - 0xb5 | w0
  unsigned int v26; // stack - 0xb4
  int v27; // stack - 0xb0 | w1
  int v28; // stack - 0xa0 | w0
  unsigned long v29; // stack - 0x90
  int v30; // stack - 0x84 | w0
  int v31; // stack - 0x80 | w1
  int v32; // stack - 0x7c | w0
  unsigned long v33; // stack - 0x78 | x2
  unsigned long v34; // stack - 0x70 | x3
  unsigned long v35; // stack - 0x68 | x1
  int v36; // stack - 0x60 | w1
  unsigned long v37; // stack - 0x58 | x0
  unsigned long v38; // stack - 0x50 | x1
  unsigned long v39; // stack - 0x48 | x0
  unsigned long v40; // stack - 0x40 | x0
  unsigned long v41; // stack - 0x38 | x1
  unsigned long v42; // stack - 0x30 | x0
  unsigned long v43; // stack - 0x28 | x0
  unsigned long v44; // stack - 0x20 | x1
  unsigned long v45; // stack - 0x18 | x0
  int v46; // stack - 0x10 | w0
  long v47; // stack - 0x8 | x1
  
  v47 = *dat_4275e8;
  v3 = (char *)0x230002262;
  v29 = 0;
  sub_33502c(0,&v3,0x10);
  memset(a2,0,0x1f8);
  *a0 = a1->field_0x0;
  a0[1] = a1->field_0x8;
  sub_3327d8(a0[2],a1);
  v15 = sub_333c48(a0[2],a1->field_0x8,a1->field_0x10);
  v19 = v15 & 0xffffffff;
  if ((int)v15) {
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x23f,"Ana");
    sub_32b624(0,"anaBox ret %d\n",v19);
    sub_32b610(1,3,0x240,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v13 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v13)
      _ZN3mpr3log22log_remaine_size_errorE = v13;
    v3 = (char *)0x430102262;
    sub_33502c(0 <= v13,&v3,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    goto label_336468;
  }
  v11 = sub_331164(a0[2]);
  v15 = sub_3316b0(a0[2]);
  if (v15 & 0xffff) { // branch-flip
    v13 = sub_33176c(a0[2],v11,v15 & 0xffffffff);
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0x253,"Ana");
    sub_32b624(1,"addCount %d\n",v13);
    v18 = a0[2];
    v2 = sub_331234(v18,&v4) & 0xffff;
    v15 = sub_3347dc(a0[2],&a2[0x7a]);
    v20 = v15 & 0xffffffff;
    if ((int)v15) {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
        v19 = 1;
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      }
      v12 = 0x30212262;
      goto label_336500;
    }
    v15 = sub_3349e8(a0[2],&a2[0x76]);
    v19 = v15 & 0xffffffff;
    if (!(int)v15) {
      v18 = a0[2];
      if (sub_334af8(v18,&a2[0x78])) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
          v19 = 1;
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        }
        v12 = 0x30232262;
        goto label_336500;
      }
      v15 = 0;
      sub_333570(a0[2],&a2[0x7c]);
      v22 = a2;
      do {
        v20 = sub_335d98(a0,v15 & 0xffffffff,&v6);
        v19 = v20 & 0xffffffff;
        if ((int)v20) {
          ((char *)a2)[(v15 & 0xffffffff) + 0x1a0] = 0;
          sub_32b610(1,3,0x286,0,0);
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v10 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10;
          if (v10)
            _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
          v3 = (char *)0x230502262;
label_3368b4:
          v29 = 0;
          sub_33502c(v10,&v3,0x10);
label_3368bc:
          mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
          v19 = 1;
          goto label_336468;
        }
        if (!v6) {
          ((char *)a2)[v15 + 0x1a0] = 0;
          if (v15) {
            sub_32b624(1,"HEIFLib CORE:%4d %s ",0x27f,"Ana");
            sub_32b624(1,"## NoItem\n");
            goto label_336784;
          }
          sub_32b610(1,3,0x27b,0,0);
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
            v19 = 1;
            _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
          }
          v12 = 0x30302262;
label_336738:
          v3 = (unsigned long)CONCAT44(2,v12);
          v29 = 0;
          sub_33502c(v19,&v3,0x10);
          goto label_3368bc;
        }
        ((char *)a2)[v15 + 0x1a0] = 1;
        if (!v15) {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x28e,"Ana");
          sub_32b624(1,"DBG GridCmpNum %d\n",v2);
          if (v2) { // branch-flip
            v20 = sub_335f88(a0,v4,&v5);
            v21 = v20 & 0xffffffff;
            if ((int)v20) {
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
                v19 = 1;
                _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              }
              v12 = 0x30602262;
              goto label_33695c;
            }
            a2[0x21] = v5;
            a2[0x20] = v30;
            *(unsigned long *)&a2[4] = CONCAT44(v32,v31);
            *(char *)&a2[0x68] = 1;
            *(unsigned long *)&a2[0xe] = v37;
            *(unsigned long *)&a2[0x10] = v38;
            *(unsigned long *)&a2[0x12] = v39;
            *(unsigned long *)&a2[0x14] = v40;
            *(unsigned long *)&a2[0x16] = v41;
            *(unsigned long *)&a2[0x18] = v42;
            *(unsigned long *)&a2[0x1a] = v43;
            *(unsigned long *)&a2[0x1c] = v44;
            *(unsigned long *)&a2[0x1e] = v45;
            *(unsigned long *)&a2[6] = v33;
            *(unsigned long *)&a2[8] = v34;
            *(unsigned long *)&a2[10] = v35;
            a2[0xc] = v36;
            v20 = sub_32c388(a0[2]);
            if (!(v20 & 0xffff)) {
              sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2a4,"Ana");
              sub_32b624(0,"PrimItemErr\n");
              sub_32b610(1,3,0x2a5,0,0);
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              v10 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10;
              if (v10)
                _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              v3 = (char *)0x230702262;
              goto label_3368b4;
            }
            v16 = sub_335f88(a0,v20 & 0xffffffff,&v5);
            if ((int)v16) {
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
                v21 = 1;
                _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              }
              v3 = (char *)0x230742262;
              v29 = 0;
              sub_33502c(v21,&v3,0x10);
              mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
              v19 = v16 & 0xffffffff;
              goto label_336468;
            }
            *(unsigned long *)&a2[2] = CONCAT44(v32,v31);
            a2[0x6a] = v46;
            sub_3333a4(a0[2],v20 & 0xffffffff,&v7);
            v20 = sub_3336e0(a0[2],&v7,&v8);
            v21 = v20 & 0xffffffff;
            if ((int)v20 != 1) {
              *a2 = v25 + 1;
              a2[1] = v24 + 1;
              goto label_336784;
            }
            sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2b8,"Ana");
            sub_32b624(0,"gridInfoErr\n");
            sub_32b610(v21,3,0x2b9,0,0);
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v19 = v16 & 0xffffffff;
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
              _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              v19 = v21;
            }
            v3 = (char *)0x230802262;
            v29 = 0;
            sub_33502c(v19,&v3,0x10);
          }
          else {
            v20 = sub_32c388(a0[2]);
            if (!(v20 & 0xffff)) {
              sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2c2,"Ana");
              sub_32b624(0,"PrimItemErr\n");
              sub_32b610(1,3,0x2c3,0,0);
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
                v19 = 1;
                _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              }
              v12 = 0x30902262;
              goto label_336738;
            }
            v20 = sub_335f88(a0,v20 & 0xffffffff,&v5);
            v21 = v20 & 0xffffffff;
            if (!(int)v20) {
              a2[0x21] = v5;
              a2[0x20] = v30;
              *(unsigned long *)&a2[0xe] = v37;
              *(unsigned long *)&a2[0x10] = v38;
              *(unsigned long *)&a2[0x12] = v39;
              *(unsigned long *)&a2[0x14] = v40;
              *(unsigned long *)&a2[0x16] = v41;
              *(unsigned long *)&a2[0x18] = v42;
              *(unsigned long *)&a2[0x1a] = v43;
              *(unsigned long *)&a2[0x1c] = v44;
              *(unsigned long *)&a2[0x1e] = v45;
              *(unsigned long *)&a2[10] = v35;
              a2[0] = 1;
              a2[1] = 1;
              a2[0xc] = v36;
              a2[2] = v31;
              a2[3] = v32;
              a2[4] = v31;
              a2[5] = v32;
              *(unsigned long *)&a2[6] = v33;
              *(unsigned long *)&a2[8] = v34;
              a2[0x6a] = v46;
              goto label_336784;
            }
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
              v19 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
            }
            v12 = 0x30a02262;
label_33695c:
            v3 = (unsigned long)CONCAT44(2,v12);
            v29 = 0;
            sub_33502c(v19,&v3,0x10);
          }
          mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
          v19 = v21;
          goto label_336468;
        }
        if ((int)v15 != 3) { // branch-flip
          v20 = sub_335f88(a0,(unsigned short)v6,&v5);
          v21 = v20 & 0xffffffff;
          if ((int)v20) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
              v19 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
            }
            v12 = 0x30b02262;
            goto label_33695c;
          }
          v22[0x21] = v5;
          v22[0x20] = v30;
          *(unsigned long *)&v22[0xe] = v37;
          *(unsigned long *)&v22[0x10] = v38;
          *(unsigned long *)&v22[0x12] = v39;
          *(unsigned long *)&v22[0x14] = v40;
          *(unsigned long *)&v22[0x16] = v41;
          *(unsigned long *)&v22[0x18] = v42;
          *(unsigned long *)&v22[0x1a] = v43;
          *(unsigned long *)&v22[0x1c] = v44;
          *(unsigned long *)&v22[0x1e] = v45;
          *(unsigned long *)&v22[10] = v35;
          *v22 = 1;
          v22[1] = 1;
          v22[0xc] = v36;
          v22[2] = v31;
          v22[3] = v32;
          v22[4] = v31;
          v22[5] = v32;
          *(unsigned long *)&v22[6] = v33;
          *(unsigned long *)&v22[8] = v34;
        }
        else {
          v20 = sub_335f88(a0,(unsigned short)v6,&v5);
          v21 = v20 & 0xffffffff;
          if ((int)v20) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
              v19 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
            }
            v12 = 0x30c02262;
            goto label_33695c;
          }
          *(unsigned long *)&a2[0x66] = CONCAT44(v32,v31);
        }
label_336784:
        v15 += 1;
        v22 = &v22[0x22];
      } while (v15 != 4);
      sub_333614(a0[2],v11,&v8);
      a2[0x6e] = v13;
      *(unsigned long *)&a2[0x6b] = CONCAT44(v26,CONCAT13(v25,CONCAT12(v24,v8)));
      v18 = a0[2];
      *(unsigned short *)&a2[0x6f] = 0;
      a2[0x6d] = v27;
      sub_3335fc(v18,&v7);
      if (!v28) {
label_336f50:
        v3 = (char *)0x230ff2262;
        v29 = 0;
        sub_33502c(0,&v3,0x10);
        goto label_336468;
      }
      v13 = (int)strnlen((char *)(v7 + 4),100);
      if (v13 != 100) { // branch-flip
        v1 = &((char *)(v7 + 4))[v13 + 1];
        v14 = (int)strnlen(v1,100);
        if (v14 != 100) {
          v13 = (v28 + -6) - (v14 + v13);
          v3 = &v1[v14 + 1];
          *(char **)&a2[0x72] = v3;
          a2[0x74] = v13;
          v29 = CONCAT44(((unsigned int *)&v29)[1],v13);
          if (!mpr::libcrypt::IsSonyCryptMeta(&v3)) {
            *(char *)&a2[0x6f] = 1;
            v9 = 0;
            v23 = 0;
            if (!mpr::libcrypt::getUTCfromCryptMeta(&v3,&v9)) {
              ((char *)a2)[0x1bd] = 1;
              *(unsigned long *)((long)a2 + 0x1be) = v9;
              ((unsigned short *)a2)[0xe3] = v23;
            }
          }
          goto label_336f50;
        }
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
          v19 = 1;
          _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
        }
        v12 = 0x30d62262;
      }
      else {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
          v19 = 1;
          _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
        }
        v12 = 0x30d52262;
      }
      v18 = 0x10;
      v3 = (unsigned long)CONCAT44(2,v12);
      v29 = 0;
      goto label_336508;
    }
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
      v20 = 1;
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    }
    v3 = (char *)0x430222262;
    sub_33502c(v20,&v3,8);
  }
  else {
    sub_32b610(1,3,0x24d,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
      v19 = 1;
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    }
    v12 = 0x30202262;
label_336500:
    v18 = 8;
    v3 = (unsigned long)CONCAT44(4,v12);
label_336508:
    sub_33502c(v19,&v3,v18);
  }
  v19 = 1;
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_336468:
  if (v47 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v17[8] = 0;
  *(unsigned long *)v17 = v19;
  return *(unsigned __int128 *)v17;
}
