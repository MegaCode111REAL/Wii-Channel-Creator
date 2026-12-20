// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WCC_WAD_H
#define WCC_WAD_H
#include <stdint.h>
const char *wad_retarget(uint8_t *wad,uint32_t size,const char *path,const char *id);
const char *wad_retarget_with_banner(uint8_t *wad,uint32_t template_size,uint32_t capacity,const char *path,const char *id,const uint8_t *banner,uint32_t banner_size,uint32_t *output_size);
#endif
