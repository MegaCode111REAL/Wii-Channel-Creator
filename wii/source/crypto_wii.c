// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Empty Slot Creator by cmyksoda:
// https://github.com/cmyksoda/empty-slot-creator
#include <malloc.h>
#include <string.h>
#include <gccore.h>
#include <ogc/aes.h>
#include <ogc/sha.h>
#include "crypto.h"
static u8 key_copy[16] ATTRIBUTE_ALIGN(32),iv_copy[16] ATTRIBUTE_ALIGN(32),digest_copy[20] ATTRIBUTE_ALIGN(32);
static int aes(bool encrypt,const uint8_t key[16],const uint8_t iv[16],const uint8_t*in,uint8_t*out,uint32_t size){
 static bool opened; if(!opened)opened=AES_Init()>=0;
 u8*src=memalign(32,size),*dst=memalign(32,size);s32 ret=-1;
 if(opened&&src&&dst){memcpy(key_copy,key,16);memcpy(iv_copy,iv,16);memcpy(src,in,size);
  ret=encrypt?AES_Encrypt(key_copy,16,iv_copy,16,src,dst,size):AES_Decrypt(key_copy,16,iv_copy,16,src,dst,size);
  if(ret>=0)memcpy(out,dst,size);}
 free(src);free(dst);return ret<0?-1:0;
}
int aes_cbc_decrypt(const uint8_t k[16],const uint8_t iv[16],const uint8_t*in,uint8_t*out,uint32_t n){return aes(false,k,iv,in,out,n);}
int aes_cbc_encrypt(const uint8_t k[16],const uint8_t iv[16],const uint8_t*in,uint8_t*out,uint32_t n){return aes(true,k,iv,in,out,n);}
int sha1_hash(const uint8_t*data,uint32_t size,uint8_t digest[20]){
 static bool opened;if(!opened)opened=SHA_Init()>=0;
 if(!opened||SHA_Calculate(data,size,digest_copy)<0)return -1;
 memcpy(digest,digest_copy,20);return 0;
}
