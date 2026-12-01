void sub_34b4b8(unsigned long *a0)
{
  unsigned long *v1; // x21
  void *v2; // x0 | x3
  
  v1 = &a0[1];
  *a0 = 0x426bd8;
  a0[0x3a08] = 0;
  *(unsigned int *)&a0[0x3a09] = 0;
  a0[0x3a0a] = 0;
  *(char *)&a0[0x3a0b] = 0;
  memset(v1,0,0xdfe3);
  memset((void *)((long)a0 + 0xdfeb),0,0xe000);
  memset((void *)((long)a0 + 0x1bfeb),0,0x1000);
  *(unsigned long *)((long)a0 + 0x1cfec) = 0;
  *(unsigned long *)((long)a0 + 0x1cff4) = 0;
  *(unsigned long *)((long)a0 + 0x1cffc) = 0;
  *(unsigned long *)((long)a0 + 0x1d004) = 0;
  *(unsigned long *)((long)a0 + 0x1d00c) = 0;
  *(unsigned long *)((long)a0 + 0x1d014) = 0;
  *(unsigned long *)((long)a0 + 0x1d01c) = 0;
  *(unsigned long *)((long)a0 + 0x1d024) = 0;
  *(unsigned long *)((long)a0 + 0x1d02c) = 0;
  *(unsigned long *)((long)a0 + 0x1d034) = 0;
  a0[1] = *(unsigned long *)s_384d4a;
  a0[2] = *(unsigned long *)&s_384d4a[8];
  *(char *)&a0[3] = s_384d4a[0x10];
  ((char *)a0)[0x19] = 0xef;
  ((unsigned short *)a0)[0xd] = 0xbfbb;
  *(unsigned long *)((long)a0 + 0x1c) = *(unsigned long *)s_384d5c;
  *(unsigned long *)((long)a0 + 0x24) = *(unsigned long *)&s_384d5c[8];
  *(unsigned long *)((long)a0 + 0x2c) = *(unsigned long *)&s_384d5c[0x10];
  *(unsigned long *)((long)a0 + 0x34) = *(unsigned long *)&s_384d5c[0x18];
  ((unsigned short *)a0)[0x1e] = *(unsigned short *)&s_384d5c[0x20];
  *(unsigned long *)((long)a0 + 0x3e) = *(unsigned long *)s_384b2b;
  *(unsigned long *)((long)a0 + 0x46) = *(unsigned long *)&s_384b2b[8];
  *(unsigned long *)((long)a0 + 0x4e) = *(unsigned long *)&s_384b2b[0x10];
  *(unsigned long *)((long)a0 + 0x56) = *(unsigned long *)&s_384b2b[0x18];
  *(unsigned long *)((long)a0 + 0x5e) = *(unsigned long *)&s_384b2b[0x20];
  *(unsigned long *)((long)a0 + 0x66) = *(unsigned long *)&s_384b2b[0x28];
  memcpy((void *)((long)a0 + 0x6e),"<rdf:RDF xmlns:rdf=\'http://www.w3.org/1999/02/22-rdf-syntax-ns#\'>\n",0x42);
  memcpy(&a0[0x16]," <rdf:Description rdf:about=\'\'\n  xmlns:xmp=\'http://ns.adobe.com/xap/1.0/\'>\n",0x4b);
  *(unsigned long *)((long)a0 + 0xfb) = *(unsigned long *)s_384beb;
  *(unsigned long *)((long)a0 + 0x103) = *(unsigned long *)&s_384beb[8];
  *(unsigned long *)((long)a0 + 0x10b) = CONCAT35(s_384beb._21_3_,s_384beb._16_5_);
  a0[0x22] = CONCAT53(s_384beb._24_5_,s_384beb._21_3_);
  a0[0x23] = *(unsigned long *)s_384c09;
  a0[0x24] = *(unsigned long *)&s_384c09[8];
  *(unsigned int *)&a0[0x25] = *(unsigned int *)&s_384c09[0x10];
  memcpy((void *)((long)a0 + 300)," <rdf:Description rdf:about=\'\'\n  xmlns:xmpMM=\'http://ns.adobe.com/xap/1.0/mm/\'>\n",0x50);
  memcpy((void *)((long)a0 + 0x17c),"  <xmpMM:DocumentID>urn:uuid:12345678-1234-1234-1234-123456789abc</xmpMM:DocumentID>\n",0x55);
  memcpy((void *)((long)a0 + 0x1d1),"  <xmpMM:InstanceID>urn:uuid:12345678-1234-1234-1234-123456789abc</xmpMM:InstanceID>\n",0x55);
  *(unsigned long *)((long)a0 + 0x226) = *(unsigned long *)s_384d1b;
  *(unsigned long *)((long)a0 + 0x22e) = *(unsigned long *)&s_384d1b[8];
  *(unsigned int *)((long)a0 + 0x236) = *(unsigned int *)&s_384d1b[0x10];
  *(unsigned long *)((long)a0 + 0x23a) = CONCAT17(s_384d30[7],s_384d30._0_7_);
  *(unsigned int *)((long)a0 + 0x241) = *(unsigned int *)&s_384d30[7];
  *(unsigned long *)((long)a0 + 0x245) = CONCAT35(s_384d3c._5_3_,s_384d3c._0_5_);
  *(unsigned long *)((long)a0 + 0x24a) = CONCAT53(s_384d3c._8_5_,s_384d3c._5_3_);
  memcpy((void *)((long)a0 + 0x1bfeb),v1,0x24a);
  memcpy((void *)((long)a0 + 0xdfeb),v1,0x24a);
  v2 = &((char *)a0)[0x1c235];
  do {
    v2 = memset(v2,0x20,100);
    ((char *)v2)[100] = 10;
    v2 = &((char *)v2)[0x65];
  } while ((void *)((long)a0 + 0x1cf9f) != v2);
  memset((void *)((long)a0 + 0x1cf9f),0x20,0x38);
  ((char *)a0)[0x1cfd7] = 10;
  a0[0x39fb] = *(unsigned long *)s_384d7f;
  a0[0x39fc] = CONCAT17(s_384d7f[0xf],s_384d7f._8_7_);
  *(unsigned int *)((long)a0 + 0x1cfe7) = *(unsigned int *)&s_384d7f[0xf];
  v2 = &((char *)a0)[0xe235];
  do {
    v2 = memset(v2,0x20,100);
    ((char *)v2)[100] = 10;
    v2 = &((char *)v2)[0x65];
  } while ((void *)((long)a0 + 0x1bf8a) != v2);
  memset((void *)((long)a0 + 0x1bf8a),0x20,0x4d);
  ((char *)a0)[0x1bfd7] = 10;
  a0[0x37fb] = *(unsigned long *)s_384d7f;
  a0[0x37fc] = CONCAT17(s_384d7f[0xf],s_384d7f._8_7_);
  v2 = &((char *)a0)[0x252];
  *(unsigned int *)((long)a0 + 0x1bfe7) = *(unsigned int *)&s_384d7f[0xf];
  do {
    v2 = memset(v2,0x20,100);
    ((char *)v2)[100] = 10;
    v2 = &((char *)v2)[0x65];
  } while ((void *)((long)a0 + 0xdfa7) != v2);
  memset((void *)((long)a0 + 0xdfa7),0x20,0x30);
  ((char *)a0)[0xdfd7] = 10;
  a0[0x1bfb] = *(unsigned long *)s_384d7f;
  a0[0x1bfc] = CONCAT17(s_384d7f[0xf],s_384d7f._8_7_);
  *(unsigned int *)((long)a0 + 0xdfe7) = *(unsigned int *)&s_384d7f[0xf];
  return;
}
