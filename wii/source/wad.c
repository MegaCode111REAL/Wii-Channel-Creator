// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * WAD inspection/retargeting boundary for Wii Channel Creator.
 *
 * WCC can inspect WAD structure and export banner-content projects, but it
 * does not create forged title signatures or bypass console signature checks.
 * A modified installable WAD must be produced by a legitimate signing process
 * with authorized signing credentials.
 */
#include <stdint.h>
#include "wad.h"

const char *wad_retarget(uint8_t *wad, uint32_t size,
                         const char *path, const char *id) {
    (void)wad;
    (void)size;
    (void)path;
    (void)id;
    return "WAD retargeting requires a legitimate title-signing key; signature bypass is not supported.";
}
