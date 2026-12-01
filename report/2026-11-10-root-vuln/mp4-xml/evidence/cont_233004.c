undefined16 sub_233004(void *a0,unsigned long a1,char a2) // ternary
{
  unsigned long v1; // stack - 0x20 | x0 | x2
  unsigned long v2; // x0
  unsigned long v3; // x0
  char v4 [16]; // x1:x0 | x20
  unsigned long v5; // x1
  long v6; // x1
  unsigned long v7; // x2
  unsigned long v8; // x0 | x20
  unsigned long v9; // stack - 0x18 | x1 | x20
  unsigned long v10; // stack - 0x10 | x2
  long v11; // stack - 0x8 | x0 | x2
  
  v11 = *dat_4275e8;
  sub_232f78(a0,dat_4275e8,0);
  *(char *)(((long *)a0)[0xc] + 0xecf0) = a2;
  v7 = (a2) ? 1 : 3; // branch-flip
  v2 = ((unsigned long *)a0)[2];
  v5 = ((unsigned long *)a0)[4];
  if (sub_223714(v2,v5,v7,0)) { // branch-flip
    v8 = 3;
    sub_240218(2,"xavcIfo_CommonMediaProfileParserImplState.cpp",0x76);
  }
  else {
    v1 = 0;
    v3 = sub_223ad4(((unsigned long *)a0)[2],&v1);
    if ((int)v3) { // branch-flip
      v8 = 10;
      sub_240218(2,"xavcIfo_CommonMediaProfileParserImplState.cpp",0x83,v3 & 0xffffffff);
    }
    else {
      v6 = ((long *)a0)[0xc];
      *(int *)(v6 + 0xea80) = v1;
      v10 = ((unsigned long *)a0)[0xb];
      v1 = 0x422db0;
      v9 = a1;
      v3 = sub_2424e8(((unsigned long *)a0)[7],v6,&v1);
      v8 = v3 & 0xffffffff;
      if ((int)v3 != 0xe) {
        v8 = 0;
        sub_2305a0(((unsigned long *)a0)[1],1);
        goto label_23315c;
      }
      sub_240218(2,"xavcIfo_CommonMediaProfileParserImplState.cpp",0x91,v3 & 0xffffffff);
    }
  }
  v3 = sub_2237b8(((unsigned long *)a0)[2]);
  if ((int)v3)
    sub_240218(2,"xavcIfo_CommonMediaProfileParserImplState.cpp",0x9d,v3 & 0xffffffff);
  sub_2305a0(((unsigned long *)a0)[1],2);
label_23315c:
  if (v11 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v4[8] = 0;
  *(unsigned long *)v4 = v8;
  return *(unsigned __int128 *)v4;
}
