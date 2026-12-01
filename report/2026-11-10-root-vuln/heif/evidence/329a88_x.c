undefined16 sub_329a88(unsigned long *a0,unsigned long a1,int *a2)
{
  int v1; // w0
  unsigned long v2; // stack - 0x18
  unsigned long v3; // x0
  char v4 [16]; // x1:x0 | x26
  unsigned long *v5; // x21
  unsigned long v6; // x25
  int v7; // stack - 0x10 | w0 | w25 | w26
  unsigned int v8; // stack - 0xc | w22
  long v9; // stack - 0x8 | x1
  
  v9 = *dat_4275e8;
  sub_32b60c(0,0,4,0x248,0,0);
  v2 = 0x230012261;
  v7 = (unsigned int)a1;
  v8 = SUB84(a2,0);
  sub_32865c(0,&v2,0x10);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x24a,"Ana");
  sub_32b624(1,"start  ------------------------\n");
  v5 = &a0[2];
  v3 = sub_336328(*a0,a1,v5);
  if ((int)v3) { // branch-flip
    sub_32b624(0,"HEIFLib LIB :ERROR %4d %s ",0x24e,"Ana");
    sub_32b624(0,"Analized fail\n");
    pthread_mutex_lock((void *)0x5096d8);
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -0xc;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v2 = 0x330022261;
    v7 = v3;
    sub_32865c(0 <= v1,&v2,0xc);
    _ZN3mpr3log22log_remaine_size_errorE -= 0xc;
    pthread_mutex_unlock((void *)0x5096d8);
  }
  else {
    *(unsigned long *)&a2[9] = a0[0x3d];
    v6 = 0;
    *(unsigned long *)&a2[0xb] = a0[0x3e];
    *(unsigned long *)&a2[0xd] = a0[0x3f];
    *(unsigned long *)&a2[0xf] = a0[0x40];
    do {
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x25d,"Ana");
      sub_32b624(1,"%d -------------------\n",v6 & 0xffffffff);
      if (((char *)a0)[v6 + 0x1b0]) { // branch-flip
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x25f,"Ana");
        sub_32b624(1,"exist[%d]     %d\n",v6 & 0xffffffff,(unsigned char)((char *)a0)[v6 + 0x1b0]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x260,"Ana");
        sub_32b624(1,"gridWidthNum  %d\n",*(unsigned int *)v5);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x261,"Ana");
        sub_32b624(1,"gridHeightNum %d\n",((unsigned int *)v5)[1]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x262,"Ana");
        sub_32b624(1,"width         %d\n",*(unsigned int *)&v5[1]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x263,"Ana");
        sub_32b624(1,"height        %d\n",((unsigned int *)v5)[3]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x264,"Ana");
        sub_32b624(1,"tileWidth     %d\n",*(unsigned int *)&v5[2]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x265,"Ana");
        sub_32b624(1,"tileHeight    %d\n",((unsigned int *)v5)[5]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x266,"Ana");
        sub_32b624(1,"color         %d\n",((unsigned int *)v5)[0x21]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x267,"Ana");
        sub_32b624(1,"chroma        %d\n",*(unsigned int *)&v5[0x10]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x268,"Ana");
        sub_32b624(1,"VPS Ad        L:0x%08X\n",v5[8]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x269,"Ana");
        sub_32b624(1,"VPS Ad        P:0x%08X\n",v5[7]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x26a,"Ana");
        sub_32b624(1,"SPS Ad        L:0x%08X\n",v5[0xb]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x26b,"Ana");
        sub_32b624(1,"SPS Ad        P:0x%08X\n",v5[10]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x26c,"Ana");
        sub_32b624(1,"PPS Ad        L:0x%08X\n",v5[0xe]);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x26d,"Ana");
        sub_32b624(1,"PPS Ad        P:0x%08X\n",v5[0xd]);
      }
      else {
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x26f,"Ana");
        sub_32b624(1,"  No Data\n");
      }
      v6 += 1;
      v5 = &v5[0x11];
    } while (v6 != 3);
    if (((char *)a0)[0x1b3]) { // branch-flip
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x273,"Ana");
      sub_32b624(1,"exist         %d\n",(unsigned char)((char *)a0)[0x1b3]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x274,"Ana");
      sub_32b624(1,"width         %d\n",*(unsigned int *)&a0[0x35]);
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x275,"Ana");
      sub_32b624(1,"height        %d\n",((unsigned int *)a0)[0x6b]);
    }
    else {
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x277,"Ana");
      sub_32b624(1,"  No Jpeg Thumb Data\n");
      v2 = 0x430202261;
      sub_32865c(0,&v2,8);
    }
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x27b,"Ana");
    sub_32b624(1,"Common -------------------\n");
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x27c,"Ana");
    sub_32b624(1,"angle             %d\n",*(unsigned int *)&a0[0x37]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x27d,"Ana");
    sub_32b624(1,"addCount          %d\n",*(unsigned int *)&a0[0x39]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x280,"Ana");
    sub_32b624(1,"xmpOffset         %d\n",((unsigned int *)a0)[0x6f]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x281,"Ana");
    sub_32b624(1,"xmpSize           %d\n",*(unsigned int *)&a0[0x38]);
    *a2 = *(int *)&a0[0x39];
    *(unsigned long *)&a2[2] = a0[0x3b];
    a2[4] = *(int *)&a0[0x3c];
    *(char *)&a2[6] = ((char *)a0)[0x1cc];
    ((char *)a2)[0x19] = ((char *)a0)[0x1cd];
    *(unsigned long *)((long)a2 + 0x1a) = *(unsigned long *)((long)a0 + 0x1ce);
    ((unsigned short *)a2)[0x11] = ((unsigned short *)a0)[0xeb];
    sub_32b60c(0,1,4,0x28b,0,0);
    v2 = 0x330f02261;
    v7 = *a2;
    sub_32865c(0,&v2,0xc);
  }
  if (v9 == *dat_4275e8) {
    *(unsigned long *)&v4[8] = 0;
    *(unsigned long *)v4 = v3 & 0xffffffff;
    return *(unsigned __int128 *)v4;
  }
  __stack_chk_fail(); // no-return
}
