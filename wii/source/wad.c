// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Empty Slot Creator by cmyksoda:
// https://github.com/cmyksoda/empty-slot-creator
#include <stdlib.h>
#include <string.h>
#include "crypto.h"
#include "wad.h"

#define MARKER "FWDPATH="
#define FIELD 256
#define WAD_ALIGN 64
#define BLOCK 16
#define CONTENT_RECORD 36
#define TITLE_ID_LENGTH 4
#define CRYPTO_FAILED "the console's AES or SHA-1 engine failed"

static const uint8_t common_key[16] = {
    0xeb,0xe4,0x2a,0x22,0x5e,0x85,0x93,0xe4,0x48,0xd9,0xc5,0x45,0x73,0x81,0xaa,0xf7
};
typedef struct { uint8_t *tik,*tmd,*contents; uint32_t tik_size,tmd_size,contents_size; } wad_parts;
static uint32_t align_to(uint32_t n,uint32_t to){return (n+to-1)/to*to;}
static uint16_t get16(const uint8_t*p){return (uint16_t)(p[0]<<8|p[1]);}
static uint32_t get32(const uint8_t*p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static const char *split_wad(uint8_t*wad,uint32_t size,wad_parts*w){
    if(size<0x20||get32(wad+4)!=0x49730000)return "invalid WAD template";
    uint8_t*part[4];uint32_t sizes[4],at=align_to(get32(wad),WAD_ALIGN);
    for(int i=0;i<4;i++){part[i]=wad+at;sizes[i]=get32(wad+8+i*4);at=align_to(at+sizes[i],WAD_ALIGN);}
    if(at+get32(wad+0x18)>size)return "WAD template is truncated";
    *w=(wad_parts){part[2],part[3],wad+at,sizes[2],sizes[3],get32(wad+0x18)};return NULL;
}
static void title_key_iv(const uint8_t*tik,uint8_t iv[16]){memset(iv,0,16);memcpy(iv,tik+0x1DC,8);}
static uint8_t *find_bytes(uint8_t*d,uint32_t n,const char*s){uint32_t z=(uint32_t)strlen(s);for(uint32_t i=0;i+z<=n;i++)if(!memcmp(d+i,s,z))return d+i;return NULL;}
static int fakesign(uint8_t*blob,uint32_t size,uint32_t spare){
    uint8_t hash[20];memset(blob+4,0,256);
    for(uint32_t v=0;v<0x10000;v++){put16(blob+spare,(uint16_t)v);if(sha1_hash(blob+0x140,size-0x140,hash))return 0;if(hash[0]==0)return 1;}
    return 0;
}
static const char *set_title_id(wad_parts*w,const uint8_t key[16],const char*id){
    uint8_t iv[16];memcpy(w->tmd+0x190,id,TITLE_ID_LENGTH);
    /* Keep the complete 64-bit title ID identical in TMD and ticket. */
    memcpy(w->tik+0x1DC,w->tmd+0x18C,8);
    title_key_iv(w->tik,iv);if(aes_cbc_encrypt(common_key,iv,key,w->tik+0x1BF,16))return CRYPTO_FAILED;
    if(!fakesign(w->tmd,w->tmd_size,0x1D4)||!fakesign(w->tik,w->tik_size,0x262))return "could not fake-sign WAD metadata";
    return NULL;
}
static void patch_path(uint8_t*field,const char*path){uint8_t*t=field+strlen(MARKER);memset(t,0,FIELD-strlen(MARKER));memcpy(t,path,strlen(path));}
const char *wad_retarget(uint8_t*wad,uint32_t size,const char*path,const char*id){
    if(!path||path[0]!='/'||strlen(path)>=FIELD-strlen(MARKER)-1)return "forwarder path must start with / and be shorter than 248 characters";
    if(!id||strlen(id)!=TITLE_ID_LENGTH)return "channel ID must be four characters";
    wad_parts w;const char*err=split_wad(wad,size,&w);if(err)return err;
    /* Validate fixed metadata fields before reading offsets inside the blobs. */
    if(w.tik_size<0x264)return "WAD ticket is truncated";
    if(w.tmd_size<0x1E4)return "WAD TMD is truncated";
    uint16_t count=get16(w.tmd+0x1DE);
    if(w.tmd_size<0x1E4+(uint32_t)count*CONTENT_RECORD)return "WAD TMD content table is truncated";
    uint8_t key[16],iv[16];title_key_iv(w.tik,iv);
    if(aes_cbc_decrypt(common_key,iv,w.tik+0x1BF,key,16))return CRYPTO_FAILED;
    uint8_t*content=w.contents;
    uint8_t*content_end=w.contents+w.contents_size;
    for(uint16_t i=0;i<count;i++){
        uint8_t*record=w.tmd+0x1E4+(uint32_t)i*CONTENT_RECORD;
        uint32_t plain=get32(record+12),stored=align_to(plain,BLOCK);
        if(stored>0xFFFFFFFFu-(uint32_t)(content-w.contents) ||
           content+stored>content_end)return "WAD content section is truncated";
        uint8_t civ[16]={record[4],record[5]};
        uint8_t*clear=malloc(stored);if(!clear)return "out of memory";
        if(aes_cbc_decrypt(key,civ,content,clear,stored)){free(clear);return CRYPTO_FAILED;}
        uint8_t*field=find_bytes(clear,plain,MARKER);
        if(field){
            if((uint32_t)(field-clear)>plain || FIELD>plain-(uint32_t)(field-clear)){
                free(clear);
                return "forwarder path field is truncated";
            }
            patch_path(field,path);
            int failed=sha1_hash(clear,plain,record+16)||aes_cbc_encrypt(key,civ,clear,content,stored);
            free(clear);return failed?CRYPTO_FAILED:set_title_id(&w,key,id);
        }
        free(clear);
        uint32_t advance=align_to(stored,WAD_ALIGN);
        if(advance> (uint32_t)(content_end-content))return "WAD content section is truncated";
        content+=advance;
    }
    return "template does not contain the forwarder FWDPATH marker";
}
