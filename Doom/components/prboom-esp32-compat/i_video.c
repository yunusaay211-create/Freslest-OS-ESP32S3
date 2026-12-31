/* Emacs style mode select   -*- C++ -*-
 *-----------------------------------------------------------------------------
 *
 *
 *  PrBoom: a Doom port merged with LxDoom and LSDLDoom
 *  based on BOOM, a modified and improved DOOM engine
 *  Copyright (C) 1999 by
 *  id Software, Chi Hoang, Lee Killough, Jim Flynn, Rand Phares, Ty Halderman
 *  Copyright (C) 1999-2006 by
 *  Jess Haas, Nicolas Kalkhof, Colin Phipps, Florian Schulze
 *  Copyright 2005, 2006 by
 *  Florian Schulze, Colin Phipps, Neil Stevens, Andrey Budko
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License
 *  as published by the Free Software Foundation; either version 2
 *  of the License, or (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 *  02111-1307, USA.
 *
 * DESCRIPTION:
 *  DOOM graphics stuff for SDL
 *
 *-----------------------------------------------------------------------------
 */

#include "config.h"
#include <stdlib.h>
#include <unistd.h>
#include "m_argv.h"
#include "doomstat.h"
#include "doomdef.h"
#include "doomtype.h"
#include "v_video.h"
#include "GAMMATBL.h"
#include "r_draw.h"
#include "d_main.h"
#include "d_event.h"
#include "gamepad.h"
#include "i_video.h"
#include "z_zone.h"
#include "s_sound.h"
#include "sounds.h"
#include "w_wad.h"
#include "st_stuff.h"
#include "lprintf.h"

#include "rom/ets_sys.h"
#include "spi_lcd.h"
#include "doom_vga_present.h"
#include <freslest_video.h>

#include "esp_heap_caps.h"
#include <assert.h>
#include "esp_timer.h"

int use_fullscreen=0;
int use_doublebuffer=0;


void I_StartTic (void)
{
	gamepadPoll();
}


static void I_InitInputs(void)
{
}



static unsigned char *screenbuf;

void I_ShutdownGraphics(void)
{
    spi_lcd_shutdown();
    doom_vga_release_cache();
    // PrBoom owns its auxiliary screens via Z_Malloc. The primary buffer
    // belongs to heap_caps and must never go through the zone free macro.
    V_FreeScreens();
    screens[0].data = NULL;
    heap_caps_free(screenbuf);
    screenbuf = NULL;
}

//
// I_UpdateNoBlit
//
void I_UpdateNoBlit (void)
{
}


static int64_t frame_start_us = 0;

void I_StartFrame(void)
{
    frame_start_us = esp_timer_get_time();
}


int I_StartDisplay(void)
{
  return true;
}

void I_EndDisplay(void)
{
}





//
// I_FinishUpdate
//

#include "freslest_ota.h"

static void frame_complete(void)
{
    if (!freslest_video_starting())
        freslest_ota_health_tick(freslest_video_healthy());
}

void I_FinishUpdate (void)
{
    spi_lcd_send((uint16_t *)screens[0].data);
}

int16_t lcdpal[256];

void I_SetPalette (int pal)
{
	int i, v;
	int pplump = W_GetNumForName("PLAYPAL");
	const byte * palette = W_CacheLumpNum(pplump);
	palette+=pal*(3*256);
    // Correct each channel once per palette change, before either physical
    // output quantizes it. Never modify the memory-mapped WAD palette.
    static byte corrected_palette[3*256];
    int gamma = usegamma >= 0 && usegamma <= 4 ? usegamma : 0;
    const byte *gtable = GAMMATBL_dat + gamma*256;
    for (i=0; i<3*256; ++i) corrected_palette[i] = gtable[palette[i]];
    palette = corrected_palette;
    if(freslest_video_output()==FRESLEST_DISPLAY_VGA){
        spi_lcd_set_palette_rgb888(palette);
        lprintf(LO_INFO,"DOOM_COLOR:C5 PLAYPAL=%d gamma=%d RGB888 index4=%u,%u,%u\n",pal,gamma,palette[12],palette[13],palette[14]);
        W_UnlockLumpNum(pplump);
        return;
    }
	for (i=0; i<256 ; i++) {
		v=((palette[0]>>3)<<11)+((palette[1]>>2)<<5)+(palette[2]>>3);
		lcdpal[i]=(v>>8)+(v<<8);
//		lcdpal[i]=v;
		palette += 3;
	}
	W_UnlockLumpNum(pplump);
    // RGB conversion is performed on palette change, not each LCD frame.
    spi_lcd_set_palette(lcdpal);
}



void I_PreInitGraphics(void)
{
    if (!screenbuf)
        screenbuf = heap_caps_malloc(SCREENPITCH * SCREENHEIGHT,
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!screenbuf) I_Error("Doom framebuffer allocation failed");
}


// CPhipps -
// I_SetRes
// Sets the screen resolution
void I_SetRes(void)
{
  int i;

//  I_CalculateRes(SCREENWIDTH, SCREENHEIGHT);

  // set first three to standard values
  for (i=0; i<3; i++) {
    screens[i].width = SCREENWIDTH;
    screens[i].height = SCREENHEIGHT;
    screens[i].byte_pitch = SCREENPITCH;
    screens[i].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16);
    screens[i].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32);
  }

  // statusbar
  screens[4].width = SCREENWIDTH;
  screens[4].height = (ST_SCALED_HEIGHT+1);
  screens[4].byte_pitch = SCREENPITCH;
  screens[4].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16);
  screens[4].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32);

  screens[0].not_on_heap = true;
  screens[0].data = screenbuf;
  assert(screens[0].data);

  lprintf(LO_INFO,"I_SetRes: Using resolution %dx%d\n", SCREENWIDTH, SCREENHEIGHT);
}

void I_InitGraphics(void)
{
  static int    firsttime=1;

  if (firsttime)
  {
    firsttime = 0;

    atexit(I_ShutdownGraphics);
    lprintf(LO_INFO, "I_InitGraphics: %dx%d\n", SCREENWIDTH, SCREENHEIGHT);

    /* Set the video mode */
    I_UpdateVideoMode();

    /* Initialize the input system */
    I_InitInputs();
	gamepadInit();
    // Capture actual VGA routes after all Doom peripherals have initialized.
    if(freslest_video_output()==FRESLEST_DISPLAY_VGA)freslest_video_diagnostics();
    spi_lcd_start_presenter(frame_complete);

  }
}


void I_UpdateVideoMode(void)
{

  lprintf(LO_INFO, "I_UpdateVideoMode: %dx%d\n", SCREENWIDTH, SCREENHEIGHT);

  V_InitMode(VID_MODE8);
  V_DestroyUnusedTrueColorPalettes();
  V_FreeScreens();

  I_SetRes();

  V_AllocScreens();

  R_InitBuffer(SCREENWIDTH, SCREENHEIGHT);

}
