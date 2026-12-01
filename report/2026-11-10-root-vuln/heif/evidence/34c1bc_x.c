undefined16 sub_34c1bc(long a0,long a1,unsigned int a2,int a3,bool a4)
{
  char *v1; // x22
  unsigned int v2; // stack - 0x10 | w1 | w19 | w2 | w22
  unsigned int v3; // stack - 0xc | w0 | w26
  unsigned int v4; // stack - 0x10 | w1 | w19 | w2 | w22
  int v5; // stack - 0xc | w0 | w26
  unsigned long v6; // x0
  unsigned long v7; // x0
  char v8 [16]; // x19 | x1:x0
  unsigned long v9; // x0 | x19
  unsigned int v10; // w23
  long v11; // stack - 0x8 | x0 | x5
  
  v11 = *dat_4275e8;
  v4 = 0;
  v5 = 0;
  v6 = sub_34b990();
  v9 = v6 & 0xffffffff;
  if ((int)v6) goto label_34c2a0;
  if (a3 != 1) // branch-flip
    v4 = a2;
  else {
    v6 = sub_34bcf0(a0,a1,a2,&v5,&v4);
    v9 = v6 & 0xffffffff;
    if (!a4) {
      if ((int)v6) {
        v7 = std::operator<<(std::operator<<(dat_4283c0,"[XMP] File:"),"XMP.cpp");
        v7 = std::ostream::operator<<(std::operator<<(v7,0x37a944),0x10d);
        v7 = std::operator<<(std::operator<<(v7,"), Func:"),"Analyze");
        std::operator<<(std::operator<<(v7,"(), Error : "),"APP1 none.");
        std::endl();
        goto label_34c2a0;
      }
      if (a2 < v5 + v4) {
        v9 = 0x69;
        v7 = std::operator<<(std::operator<<(dat_4283c0,"[XMP] File:"),"XMP.cpp");
        v7 = std::ostream::operator<<(std::operator<<(v7,0x37a944),0x112);
        v7 = std::operator<<(std::operator<<(v7,"), Func:"),"Analyze");
        v7 = std::operator<<(std::operator<<(v7,"(), Error : "),"ReadSize(");
        v7 = std::operator<<(std::ostream::_M_insert(v7,a2),") is smaller than APP1 offset(");
        v7 = std::operator<<(std::ostream::_M_insert(v7,v5),") + APP1 size(");
        std::operator<<(std::ostream::_M_insert(v7,v4),0x36f4b3);
        std::endl();
        goto label_34c2a0;
      }
    }
  }
  v3 = v5;
  v2 = v4;
  for (v10 = 0; v2 != v10; v10 = v10 + 1) {
    v1 = (char *)(a1 + (unsigned long)(v3 + v10));
    if (!strncmp(v1,"<?xpacket",9)) {
      v6 = sub_34bf4c(a0,v1,v2 - v10);
      v9 = v6 & 0xffffffff;
      if ((int)v6) { // branch-flip
        *(unsigned long *)(a0 + 0x1d040) = 0;
        *(unsigned int *)(a0 + 0x1d048) = 0;
      }
      else {
        *(char **)(a0 + 0x1d040) = v1;
        *(unsigned int *)(a0 + 0x1d048) = v2 - v10;
        *(char *)(a0 + 0x1d058) = 1;
      }
      goto label_34c2a0;
    }
  }
  v9 = 0x5d;
  v7 = std::operator<<(std::operator<<(dat_4283c0,"[XMP] File:"),"XMP.cpp");
  v7 = std::ostream::operator<<(std::operator<<(v7,0x37a944),0x12e);
  v7 = std::operator<<(std::operator<<(v7,"), Func:"),"Analyze");
  std::operator<<(std::operator<<(v7,"(), Error : "),"XMP packet start position was not found.");
  std::endl();
label_34c2a0:
  if (v11 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v9;
  return *(unsigned __int128 *)v8;
}
