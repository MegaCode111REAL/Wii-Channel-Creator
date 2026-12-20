// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WCC_WAD_H
#define WCC_WAD_H
#include <stdint.h>
const char *wad_retarget(uint8_t *wad,uint32_t size,const char *path,const char *id);
const char *wad_inject_banner(uint8_t **wad,uint32_t *size,const uint8_t *app,uint32_t app_size);
#endif
