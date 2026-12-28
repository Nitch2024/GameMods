// Steam asset naming: file name = md5(lowercase virtual path). Contents are
// XORed with a 43-byte ring whose start is byte 7 of md5(file name) mod 43.
#pragma once
#include <string>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <cstddef>
static void md5raw(const void* data,size_t len,unsigned char out[16]){
 static const unsigned char rot[]={7,12,17,22,5,9,14,20,4,11,16,23,6,10,15,21};
 static const struct Table{uint32_t k[64];Table(){for(int i=0;i<64;i++)k[i]=(uint32_t)(int64_t)std::floor(std::fabs(std::sin(i+1.0))*4294967296.0);}} table;
 uint32_t h[]={0x67452301,0xefcdab89,0x98badcfe,0x10325476};
 auto block=[&](const unsigned char* p){
  uint32_t w[16];memcpy(w,p,64);uint32_t a=h[0],b=h[1],c=h[2],d=h[3];
  for(int i=0;i<64;i++){uint32_t f;int g;
   if(i<16){f=(b&c)|(~b&d);g=i;}else if(i<32){f=(d&b)|(~d&c);g=(5*i+1)%16;}
   else if(i<48){f=b^c^d;g=(3*i+5)%16;}else{f=c^(b|~d);g=(7*i)%16;}
   f+=a+table.k[i]+w[g];a=d;d=c;c=b;int r=rot[i/16*4+i%4];b+=(f<<r)|(f>>(32-r));}
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;};
 auto p=(const unsigned char*)data;size_t n=len;for(;n>=64;n-=64,p+=64)block(p);
 unsigned char tail[128]={};if(n)memcpy(tail,p,n);tail[n]=0x80;size_t total=n<56?64:128;uint64_t bits=(uint64_t)len*8;
 memcpy(tail+total-8,&bits,8);block(tail);if(total==128)block(tail+64);memcpy(out,h,16);
}
static std::string md5hex(const void* data,size_t len){
 unsigned char r[16];md5raw(data,len,r);std::string s;for(unsigned char c:r){s+="0123456789abcdef"[c>>4];s+="0123456789abcdef"[c&15];}return s;
}
static std::string assetName(const std::string& virt){return md5hex(virt.data(),virt.size());}
static void crypt(unsigned char* p,size_t n,const std::string& name){
 static const unsigned char ring[43]={0xf5,0x5c,0x84,0x2a,0xad,0x61,0x54,0xe7,0x0a,0xfc,0x99,0x6b,0xd5,0xa4,0xd3,0xd8,0x48,0x26,0x69,0xcb,0x07,0x42,
  0x13,0x5e,0x10,0x23,0xd2,0x6d,0x36,0xc7,0xc1,0x66,0xdf,0xa1,0xad,0xf1,0x44,0x44,0x7e,0xc9,0x8e,0x24,0x99};
 unsigned char r[16];md5raw(name.data(),name.size(),r);unsigned k=r[7]%43;
 for(size_t i=0;i<n;i++){p[i]^=ring[k];if(++k==43)k=0;}
}
