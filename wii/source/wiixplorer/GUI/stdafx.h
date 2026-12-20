/****************************************************************************
 * Wii Channel Creator compatibility precompiled header for WiiXplorer GUI.
 * WiiXplorer GUI portions retain their original GPL-3.0-or-later notices.
 ****************************************************************************/
#ifndef WCC_WIIXPLORER_STDAFX_H
#define WCC_WIIXPLORER_STDAFX_H
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <wiiuse/wpad.h>
#include <ogc/pad.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <math.h>
#include <wchar.h>
#include <string>
#include <vector>
#include <new>

#ifndef UNUSED
#define UNUSED __attribute__((unused))
#endif
#include "sigslot.h"
extern u32 frameCount;
extern int screenwidth;
extern int screenheight;
extern Mtx GXmodelView2D;
#ifndef PI
#define PI 3.14159265358979323846
#endif
#ifndef MAX_LINES_TO_DRAW
#define MAX_LINES_TO_DRAW 10
#endif
#endif
