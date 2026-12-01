void sub_327f20(struct_0 *a0,void *a1,struct_1 *a2)
{
  long v1; // x0 | x1
  unsigned long v2; // x3
  unsigned short v3; // w0 | w1
  
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x5e,"setFixInfo");
  sub_32b624(1,"start\n");
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7a,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.configurationVersion                          is 0x%08X\n",(unsigned char)((char *)a1)[0x18c]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7b,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_profile.general_profile_space         is 0x%08X\n",((unsigned char *)a1)[0x18d] & 3);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7c,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_profile.general_tier_flag             is 0x%08X\n",((unsigned char *)a1)[0x18d] >> 2 & 1);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7d,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_profile.general_profile_idc           is 0x%08X\n",((unsigned char *)a1)[0x18d] >> 3);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7e,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_profile_compatibility_flags           is 0x%08X\n",((unsigned int *)a1)[100]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x7f,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[0]          is 0x%08X\n",(unsigned char)((char *)a1)[0x194]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x80,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[1]          is 0x%08X\n",(unsigned char)((char *)a1)[0x195]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x81,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[2]          is 0x%08X\n",(unsigned char)((char *)a1)[0x196]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x82,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[3]          is 0x%08X\n",(unsigned char)((char *)a1)[0x197]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x83,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[4]          is 0x%08X\n",(unsigned char)((char *)a1)[0x198]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x84,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_constraint_indicator_flag[5]          is 0x%08X\n",(unsigned char)((char *)a1)[0x199]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x85,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.general_level_idc                             is 0x%08X\n",(unsigned char)((char *)a1)[0x19a]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x86,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.segmentation_idc.reserved1                    is 0x%08X\n",((unsigned char *)a1)[0x19c] & 0xf);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x87,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.segmentation_idc.min_spatial_segmentation_idc is 0x%16X\n",((unsigned short *)a1)[0xce] >> 4);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x88,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.parallelism_type.reserved2                    is 0x%08X\n",((unsigned char *)a1)[0x19e] & 0x3f);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x89,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.parallelism_type.parallelismType              is 0x%08X\n",((unsigned char *)a1)[0x19e] >> 6);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8a,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.chroma_format.reserved2                       is 0x%08X\n",((unsigned char *)a1)[0x19f] & 0x3f);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8b,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.chroma_format.chromaFormat                    is 0x%08X\n",((unsigned char *)a1)[0x19f] >> 6);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8c,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.bit_depth_luma.reserved3                      is 0x%08X\n",((unsigned char *)a1)[0x1a0] & 0x1f);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8d,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.bit_depth_luma.bitDepthLumaMinus8             is 0x%08X\n",((unsigned char *)a1)[0x1a0] >> 5);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8e,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.bit_depth_chroma.reserved4                    is 0x%08X\n",((unsigned char *)a1)[0x1a1] & 0x1f);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x8f,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.bit_depth_chroma.bitDepthChromaMinus8         is 0x%08X\n",((unsigned char *)a1)[0x1a1] >> 5);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x90,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.avgFrameRate                                  is 0x%08X\n",((unsigned short *)a1)[0xd1]);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x91,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.other_info.constantFrameRate                  is 0x%08X\n",((unsigned char *)a1)[0x1a4] & 3);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x92,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.other_info.numTemporalLayers                  is 0x%08X\n",((unsigned char *)a1)[0x1a4] >> 2 & 7);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x93,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.other_info.temporalIdNested                   is 0x%08X\n",((unsigned char *)a1)[0x1a4] >> 5 & 1);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x94,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.other_info.lengthSizeMinusOne                 is 0x%08X\n",((unsigned char *)a1)[0x1a4] >> 6);
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x96,"setFixInfo");
  sub_32b624(1,"pStill->hvcc_info.filler_size                                   is 0x%08X\n",((unsigned short *)a1)[0xd4]);
  if (((char *)a1)[0x3e] != '\x01') {
    puts("HEIFASSERT");
    __printf_chk(1,"vps");
    sub_32b610(3,0,0x98,0,0);
  }
  if (((char *)a1)[0x42] != '\x01') {
    puts("HEIFASSERT");
    __printf_chk(1,"sps");
    sub_32b610(3,0,0x99,0,0);
  }
  if (((char *)a1)[0x46] != '\x01') {
    puts("HEIFASSERT");
    __printf_chk(1,"pps");
    sub_32b610(3,0,0x9a,0,0);
  }
  a0->field_0x0 = (unsigned int)((unsigned short *)a1)[0xd4];
  a0->field_0x4 = ((unsigned int *)a1)[3];
  a0->field_0x8 = ((unsigned int *)a1)[4];
  a0->field_0xc = ((unsigned int *)a1)[1];
  a0->field_0x10 = ((unsigned int *)a1)[2];
  a0->field_0x14 = ((unsigned int *)a1)[5];
  a0->field_0x18 = ((unsigned int *)a1)[6];
  v2 = *(unsigned long *)((long)a1 + 0x194);
  *(unsigned long *)a0->field_0x1c = *(unsigned long *)((long)a1 + 0x18c);
  *(unsigned long *)&a0->field_0x1c[8] = v2;
  *(unsigned long *)&a0->field_0x1c[0x10] = *(unsigned long *)((long)a1 + 0x19c);
  a0->field_0x34 = ((unsigned int *)a1)[0x69];
  v1 = a2->field_0x0 + ((long *)a1)[4];
  a0->field_0x38 = v1;
  a0->field_0x40 = (a2->field_0x8 - a2->field_0x0) + v1;
  v3 = ((unsigned short *)a1)[0x1e];
  a0->field_0x48 = (unsigned int)v3;
  v1 += (unsigned long)v3;
  a0->field_0x50 = v1;
  a0->field_0x58 = (a2->field_0x8 - a2->field_0x0) + v1;
  v3 = ((unsigned short *)a1)[0x20];
  a0->field_0x60 = (unsigned int)v3;
  v1 += (unsigned long)v3;
  a0->field_0x68 = v1;
  a0->field_0x70 = (a2->field_0x8 - a2->field_0x0) + v1;
  a0->field_0x78 = (unsigned int)((unsigned short *)a1)[0x22];
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0xb5,"setFixInfo");
  sub_32b624(1,"end\n"); // tail-call
  return;
}
