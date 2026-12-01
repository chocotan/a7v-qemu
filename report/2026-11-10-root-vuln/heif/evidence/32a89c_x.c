unsigned long sub_32a89c(unsigned long *a0,unsigned int a1,unsigned long *a2)
{
  unsigned long v1; // x0
  unsigned long v2; // x1 | x3
  unsigned long *v3; // x19
  unsigned long v4; // x20
  unsigned long *v5; // x23
  unsigned int *v6; // x27
  
  sub_32b60c(0,0,8,0x2f0,0,0);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2f4,"GetForEdit");
  v5 = &a0[0x41];
  sub_32b624(1,"start  ------------------------\n");
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2f6,"GetForEdit");
  sub_32b624(1,"unitNo = %d\n",a1);
  v1 = sub_336f94(*a0,a1,v5);
  if ((int)v1) { // branch-flip
    sub_32b614(a1,0,0x2f9);
    v2 = 0x2fa;
  }
  else {
    v3 = &a0[2];
    v4 = 0;
    do {
      v6 = (unsigned int *)*a2;
      if (v6) { // branch-flip
        if (*(unsigned int *)&a2[1] <= 0x3ef) {
          sub_32b624(0,"HEIFLib LIB :ERROR %4d %s ",0x307,"GetForEdit");
          sub_32b624(0,"cod header info mem less\n");
          sub_32b610(0,0,0x308,0,0);
          v2 = 0x309;
          sub_32b60c(0,1,8,v2,0,0); // return-dupe
          return 1;
        }
        memset(v6,0,0x3f0);
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x30d,"GetForEdit");
        sub_32b624(1,"image[%d].num = %d\n",v4 & 0xffffffff,*(unsigned int *)v5);
        if (((char *)a0)[v4 + 0x1b0]) { // branch-flip
          *v6 = *(unsigned int *)v5;
          v6[1] = *(unsigned int *)v3;
          v6[2] = ((unsigned int *)v3)[1];
          v6[3] = *(unsigned int *)&v3[1];
          v6[4] = ((unsigned int *)v3)[3];
          v6[5] = *(unsigned int *)&v3[2];
          v6[6] = ((unsigned int *)v3)[5];
          v6[8] = ((unsigned int *)v3)[0x21];
          v6[7] = *(unsigned int *)&v3[0x10];
          v6[9] = (unsigned int)((((unsigned char *)a0)[(v4 & 0xffffffff) * 0x88 + 0x3c] & 0xe0) != 0);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x31a,"GetForEdit");
          sub_32b624(1,"image[%d] WxH = %d x %d\n",v4 & 0xffffffff,*(unsigned int *)v3,((unsigned int *)v3)[1]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x31b,"GetForEdit");
          sub_32b624(1,"image[%d] whole= %d\n",v4 & 0xffffffff,*(unsigned int *)&v3[1]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x31c,"GetForEdit");
          sub_32b624(1,"image[%d] oneview.width = %d oneview.height = %d\n",v4 & 0xffffffff,*(unsigned int *)&v3[2],((unsigned int *)v3)[5]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x31d,"GetForEdit");
          sub_32b624(1,"image[%d] color  = %d\n",v4 & 0xffffffff,v6[8]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x31e,"GetForEdit");
          sub_32b624(1,"image[%d] chroma  = %d\n",v4 & 0xffffffff,v6[7]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",799,"GetForEdit");
          sub_32b624(1,"bitDepth    = %d\n",v6[9]);
        }
        else {
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x321,"GetForEdit");
          sub_32b624(1," No Data\n");
        }
        v2 = v3[4];
        *(unsigned long *)&v6[10] = v3[3];
        *(unsigned long *)&v6[0xc] = v2;
        *(unsigned long *)&v6[0xe] = v3[5];
        v6[0x10] = *(unsigned int *)&v3[6];
        v2 = v3[8];
        *(unsigned long *)&v6[0x12] = v3[7];
        *(unsigned long *)&v6[0x14] = v2;
        *(unsigned long *)&v6[0x16] = v3[9];
        v2 = v3[0xb];
        *(unsigned long *)&v6[0x18] = v3[10];
        *(unsigned long *)&v6[0x1a] = v2;
        *(unsigned long *)&v6[0x1c] = v3[0xc];
        v2 = v3[0xe];
        *(unsigned long *)&v6[0x1e] = v3[0xd];
        *(unsigned long *)&v6[0x20] = v2;
        *(unsigned long *)&v6[0x22] = v3[0xf];
        v6[0x16] = *(int *)&v3[9] + 4;
        v6[0x1c] = *(int *)&v3[0xc] + 4;
        v6[0x22] = *(int *)&v3[0xf] + 4;
        if (0x41 <= *(unsigned int *)&v3[9] + 4) {
          sub_32b60c(0,1,8,0x32e,0,0);
          v2 = 0x32f;
          sub_32b60c(0,1,8,v2,0,0);
          return 1;
        }
        if (0x301 <= *(int *)&v3[0xc] + 4U) {
          sub_32b60c(0,1,8,0x333,0,0);
          v2 = 0x334;
          sub_32b60c(0,1,8,v2,0,0);
          return 1;
        }
        if (0x21 <= *(int *)&v3[0xf] + 4U) {
          sub_32b60c(0,1,8,0x338,0,0);
          v2 = 0x339;
          sub_32b60c(0,1,8,v2,0,0);
          return 1;
        }
        memcpy(&v6[0x25],(void *)v3[8],*(unsigned int *)&v3[9]);
        memcpy(&v6[0x35],(void *)v3[0xb],*(unsigned int *)&v3[0xc]);
        memcpy(&v6[0xf5],(void *)v3[0xe],*(unsigned int *)&v3[0xf]);
      }
      else {
        sub_32b624(1,"HEIFLib LIB :%4d %s ",0x303,"GetForEdit");
        sub_32b624(1,"apl setting : logic null\n");
      }
      v4 += 1;
      a2 = &a2[2];
      v3 = &v3[0x11];
      v5 = &v5[0xe];
    } while (v4 != 3);
    v2 = 0x347;
  }
  sub_32b60c(0,1,8,v2,0,0);
  return v1 & 0xffffffff;
}
