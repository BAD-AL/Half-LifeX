/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "extdll.h"
#include "basemenu.h"
#include "utils.h"
#include "menu_btnsbmp_table.h"

#define ART_BANNER	  	"gfx/shell/head_vidoptions"
#define ART_GAMMA		"gfx/shell/gamma"

#define ID_BACKGROUND 	0
#define ID_BANNER	  	1
#define ID_DONE	  	2
#define ID_SCREEN_SIZE	3
#define ID_GAMMA		4
#define ID_SIMPLE_SKY	6
#define ID_ALLOW_MATERIALS	7
#define ID_SHOW_INFO	8
#define ID_TEXTURES	9
#define ID_RESOLUTION	10
#define ID_BRIGHTNESS	11

typedef struct
{
	int		outlineWidth;
	menuFramework_s	menu;

	menuBitmap_s	background;
	menuBitmap_s	banner;
	menuBitmap_s	testImage;

	menuPicButton_s	done;

	menuSlider_s	screenSize;
	menuSlider_s	gammaIntensity;
	menuSlider_s	brightness;
	menuCheckBox_s	fastSky;
	menuCheckBox_s	hiTextures;
	menuCheckBox_s	showInfo;
	menuSpinControl_s	textures;
	menuSpinControl_s	resolution;

	HIMAGE		hTestImage;
} uiVidOptions_t;

static uiVidOptions_t	uiVidOptions;

// gl_xbox_16bit: -1 auto, 0 32-bit, 1 16-bit, 2 DXT compressed; the spin control shows 0..3 in that order
static const char *uiTextureNames[] = { "Textures: Auto", "Textures: Best", "Textures: Balanced", "Textures: Compact" };

static const char *uiResolutionNames[] = { "Resolution: 480p", "Resolution: 720p", "Resolution: 1080i" };

static void UI_VidOptions_ResolutionText( void )
{
	int	i = (int)( uiVidOptions.resolution.curValue + 0.5f );

	if( i < 0 ) i = 0;
	if( i > 2 ) i = 2;
	uiVidOptions.resolution.generic.name = uiResolutionNames[i];
}

static void UI_VidOptions_TextureText( void )
{
	int	i = (int)( uiVidOptions.textures.curValue + 0.5f );

	if( i < 0 ) i = 0;
	if( i > 3 ) i = 3;
	uiVidOptions.textures.generic.name = uiTextureNames[i];
}


/*
=================
UI_VidOptions_GetConfig
=================
*/
static void UI_VidOptions_GetConfig( void )
{
	uiVidOptions.screenSize.curValue = RemapVal( CVAR_GET_FLOAT( "viewsize" ), 30.0f, 120.0f, 0.0f, 1.0f );

	if( CVAR_GET_FLOAT( "gl_ignorehwgamma" ))
	{
		uiVidOptions.gammaIntensity.curValue = RemapVal( CVAR_GET_FLOAT( "gamma" ), 1.8f, 3.0f, 0.0f, 1.0f );
		PIC_SetGamma( uiVidOptions.hTestImage, CVAR_GET_FLOAT( "gamma" ));
	}
	else uiVidOptions.gammaIntensity.curValue = RemapVal( CVAR_GET_FLOAT( "gamma" ), 1.8f, 3.0f, 0.0f, 1.0f );

	// brightness 0 (off) .. 3: below 1 it lifts the dark end, above 1 it multiplies all the light
	uiVidOptions.brightness.curValue = bound( 0.0f, CVAR_GET_FLOAT( "brightness" ) / 3.0f, 1.0f );

	if( CVAR_GET_FLOAT( "r_fastsky" ))
		uiVidOptions.fastSky.enabled = 1;

	if( CVAR_GET_FLOAT( "host_allow_materials" ))
		uiVidOptions.hiTextures.enabled = 1;

	if( CVAR_GET_FLOAT( "cl_showfps" ))
		uiVidOptions.showInfo.enabled = 1;

	uiVidOptions.textures.curValue = (float)( (int)CVAR_GET_FLOAT( "gl_xbox_16bit" ) + 1 );
	UI_VidOptions_TextureText();

	uiVidOptions.resolution.curValue = (float)bound( 0, (int)( CVAR_GET_FLOAT( "vid_hd" ) + 0.5f ), 2 );
	UI_VidOptions_ResolutionText();

	uiVidOptions.outlineWidth = 2;
	UI_ScaleCoords( NULL, NULL, &uiVidOptions.outlineWidth, NULL );
}

/*
=================
UI_VidOptions_UpdateConfig
=================
*/
static void UI_VidOptions_UpdateConfig( void )
{
	CVAR_SET_FLOAT( "cl_showfps", uiVidOptions.showInfo.enabled );
	CVAR_SET_FLOAT( "viewsize", RemapVal( uiVidOptions.screenSize.curValue, 0.0f, 1.0f, 30.0f, 120.0f ));
	CVAR_SET_FLOAT( "r_fastsky", uiVidOptions.fastSky.enabled );
	CVAR_SET_FLOAT( "host_allow_materials", uiVidOptions.hiTextures.enabled );
	CVAR_SET_FLOAT( "gl_xbox_16bit", uiVidOptions.textures.curValue - 1.0f );
	UI_VidOptions_TextureText();
	CVAR_SET_FLOAT( "vid_hd", uiVidOptions.resolution.curValue );
	UI_VidOptions_ResolutionText();

	if( CVAR_GET_FLOAT( "gl_ignorehwgamma" ))
		PIC_SetGamma( uiVidOptions.hTestImage, RemapVal( uiVidOptions.gammaIntensity.curValue, 0.0f, 1.0f, 1.8f, 3.0f ));
	else CVAR_SET_FLOAT( "gamma", RemapVal( uiVidOptions.gammaIntensity.curValue, 0.0f, 1.0f, 1.8f, 3.0f ));
	CVAR_SET_FLOAT( "brightness", uiVidOptions.brightness.curValue * 3.0f );
}

static void UI_VidOptions_SetConfig( void )
{
	CVAR_SET_FLOAT( "cl_showfps", uiVidOptions.showInfo.enabled );
	CVAR_SET_FLOAT( "viewsize", RemapVal( uiVidOptions.screenSize.curValue, 0.0f, 1.0f, 30.0f, 120.0f ));
	CVAR_SET_FLOAT( "r_fastsky", uiVidOptions.fastSky.enabled );
	CVAR_SET_FLOAT( "host_allow_materials", uiVidOptions.hiTextures.enabled );
	CVAR_SET_FLOAT( "gl_xbox_16bit", uiVidOptions.textures.curValue - 1.0f );
	UI_VidOptions_TextureText();
	CVAR_SET_FLOAT( "vid_hd", uiVidOptions.resolution.curValue );
	UI_VidOptions_ResolutionText();

	if( CVAR_GET_FLOAT( "gl_ignorehwgamma" ))
		CVAR_SET_FLOAT( "gamma", RemapVal( uiVidOptions.gammaIntensity.curValue, 0.0f, 1.0f, 1.8f, 3.0f ));
	else CVAR_SET_FLOAT( "gamma", RemapVal( uiVidOptions.gammaIntensity.curValue, 0.0f, 1.0f, 1.8f, 3.0f ));
	CVAR_SET_FLOAT( "brightness", uiVidOptions.brightness.curValue * 3.0f );
}

/*
=================
UI_VidOptions_Ownerdraw
=================
*/
static void UI_VidOptions_Ownerdraw( void *self )
{
	menuCommon_s	*item = (menuCommon_s *)self;
	int		color = 0xFFFF0000; // 255, 0, 0, 255
	int		viewport[4];
	int		viewsize, size, sb_lines;

	viewsize = CVAR_GET_FLOAT( "viewsize" );

	if( viewsize >= 120 )
		sb_lines = 0;	// no status bar at all
	else if( viewsize >= 110 )
		sb_lines = 24;	// no inventory
	else sb_lines = 48;

	size = min( viewsize, 100 );

	viewport[2] = item->width * size / 100;
	viewport[3] = item->height * size / 100;

	if( viewport[3] > item->height - sb_lines )
		viewport[3] = item->height - sb_lines;
	if( viewport[3] > item->height )
		viewport[3] = item->height;

	viewport[2] &= ~7;
	viewport[3] &= ~1;

	viewport[0] = (item->width - viewport[2]) / 2;
	viewport[1] = (item->height - sb_lines - viewport[3]) / 2;

	// the picture is a plain texture that the engine's gamma does not touch, so show the gamma setting by dimming it:
	// the top of the slider (3.0) is the picture as stored, the bottom (1.8) is 60% of it
	float		shown = RemapVal( uiVidOptions.gammaIntensity.curValue, 0.0f, 1.0f, 0.6f, 1.0f );
	int		level = (int)( 255.0f * shown );
	int		tint = 0xFF000000 | ( level << 16 ) | ( level << 8 ) | level;

	UI_DrawPic( item->x + viewport[0], item->y + viewport[1], viewport[2], viewport[3], tint, ((menuBitmap_s *)self)->pic );

	// brightness: the same picture again, added on top. Adding light is the one way to get brighter than the picture as stored
	int		add = (int)( 255.0f * 0.8f * uiVidOptions.brightness.curValue );
	if( add > 0 )
		UI_DrawPicAdditive( item->x + viewport[0], item->y + viewport[1], viewport[2], viewport[3], 0xFF000000 | ( add << 16 ) | ( add << 8 ) | add, ((menuBitmap_s *)self)->pic );
	UI_DrawRectangleExt( item->x, item->y, item->width, item->height, color, uiVidOptions.outlineWidth );
}

/*
=================
UI_VidOptions_Callback
=================
*/
static void UI_VidOptions_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	switch( item->id )
	{
	case ID_SIMPLE_SKY:
	case ID_ALLOW_MATERIALS:
	case ID_SHOW_INFO:
		if( event == QM_PRESSED )
			((menuCheckBox_s *)self)->focusPic = UI_CHECKBOX_PRESSED;
		else ((menuCheckBox_s *)self)->focusPic = UI_CHECKBOX_FOCUS;
		break;
	}

	if( event == QM_CHANGED )
	{
		UI_VidOptions_UpdateConfig();
		return;
	}

	if( event != QM_ACTIVATED )
		return;

	switch( item->id )
	{
	case ID_DONE:
		UI_VidOptions_SetConfig();
		UI_PopMenu();
		break;
	}
}

/*
=================
UI_VidOptions_Init
=================
*/
static void UI_VidOptions_Init( void )
{
	memset( &uiVidOptions, 0, sizeof( uiVidOptions_t ));

	uiVidOptions.hTestImage = PIC_Load( ART_GAMMA, PIC_KEEP_RGBDATA );

	uiVidOptions.menu.vidInitFunc = UI_VidOptions_Init;
	uiVidOptions.menu.closeFunc = UI_SaveSettings;	// Done and B both leave through UI_PopMenu

	uiVidOptions.background.generic.id = ID_BACKGROUND;
	uiVidOptions.background.generic.type = QMTYPE_BITMAP;
	uiVidOptions.background.generic.flags = QMF_INACTIVE;
	uiVidOptions.background.generic.x = 0;
	uiVidOptions.background.generic.y = 0;
	uiVidOptions.background.generic.width = 1024;
	uiVidOptions.background.generic.height = 768;
	uiVidOptions.background.pic = ART_BACKGROUND;

	uiVidOptions.banner.generic.id = ID_BANNER;
	uiVidOptions.banner.generic.type = QMTYPE_BITMAP;
	uiVidOptions.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiVidOptions.banner.generic.x = UI_BANNER_POSX;
	uiVidOptions.banner.generic.y = UI_BANNER_POSY;
	uiVidOptions.banner.generic.width = UI_BANNER_WIDTH;
	uiVidOptions.banner.generic.height = UI_BANNER_HEIGHT;
	uiVidOptions.banner.pic = ART_BANNER;

	uiVidOptions.testImage.generic.id = ID_BANNER;
	uiVidOptions.testImage.generic.type = QMTYPE_BITMAP;
	uiVidOptions.testImage.generic.flags = QMF_INACTIVE;
	uiVidOptions.testImage.generic.x = 520;
	uiVidOptions.testImage.generic.y = 225;
	uiVidOptions.testImage.generic.width = 440;
	uiVidOptions.testImage.generic.height = 412;
	uiVidOptions.testImage.pic = ART_GAMMA;
	uiVidOptions.testImage.generic.ownerdraw = UI_VidOptions_Ownerdraw;

	uiVidOptions.done.generic.id = ID_DONE;
	uiVidOptions.done.generic.type = QMTYPE_BM_BUTTON;
	uiVidOptions.done.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.done.generic.x = 72;
	uiVidOptions.done.generic.y = 640;
	uiVidOptions.done.generic.name = "Done";
	uiVidOptions.done.generic.statusText = "Go back to the Video Menu";
	uiVidOptions.done.generic.callback = UI_VidOptions_Callback;

	UI_UtilSetupPicButton( &uiVidOptions.done, PC_DONE );

	uiVidOptions.screenSize.generic.id = ID_SCREEN_SIZE;
	uiVidOptions.screenSize.generic.type = QMTYPE_SLIDER;
	uiVidOptions.screenSize.generic.flags = QMF_PULSEIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.screenSize.generic.name = "Screen size";
	uiVidOptions.screenSize.generic.x = 72;
	uiVidOptions.screenSize.generic.y = 250;
	uiVidOptions.screenSize.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.screenSize.generic.statusText = "Set the screen size";
	uiVidOptions.screenSize.minValue = 0.0;
	uiVidOptions.screenSize.maxValue = 1.0;
	uiVidOptions.screenSize.range = 0.05f;

	uiVidOptions.gammaIntensity.generic.id = ID_GAMMA;
	uiVidOptions.gammaIntensity.generic.type = QMTYPE_SLIDER;
	uiVidOptions.gammaIntensity.generic.flags = QMF_PULSEIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.gammaIntensity.generic.name = "Gamma";
	uiVidOptions.gammaIntensity.generic.x = 72;
	uiVidOptions.gammaIntensity.generic.y = 335;
	uiVidOptions.gammaIntensity.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.gammaIntensity.generic.statusText = "Set gamma value (1.8 - 3.0, the default is 2.5): higher is brighter";
	uiVidOptions.gammaIntensity.minValue = 0.0;
	uiVidOptions.gammaIntensity.maxValue = 1.0;
	uiVidOptions.gammaIntensity.range = 0.05f;

	uiVidOptions.brightness.generic.id = ID_BRIGHTNESS;
	uiVidOptions.brightness.generic.type = QMTYPE_SLIDER;
	uiVidOptions.brightness.generic.flags = QMF_PULSEIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.brightness.generic.name = "Brightness";
	uiVidOptions.brightness.generic.x = 72;
	uiVidOptions.brightness.generic.y = 410;
	uiVidOptions.brightness.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.brightness.generic.statusText = "Brighten dark levels (0 is off, the default): the left half lifts the dark parts, the right half brightens everything";
	uiVidOptions.brightness.minValue = 0.0;
	uiVidOptions.brightness.maxValue = 1.0;
	uiVidOptions.brightness.range = 0.05f;

	uiVidOptions.fastSky.generic.id = ID_SIMPLE_SKY;
	uiVidOptions.fastSky.generic.type = QMTYPE_CHECKBOX;
	uiVidOptions.fastSky.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_ACT_ONRELEASE|QMF_MOUSEONLY|QMF_DROPSHADOW;
	uiVidOptions.fastSky.generic.name = "Draw simple sky";
	uiVidOptions.fastSky.generic.x = 72;
	uiVidOptions.fastSky.generic.y = 615;
	uiVidOptions.fastSky.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.fastSky.generic.statusText = "enable/disable fast sky rendering (for old computers)";

	uiVidOptions.hiTextures.generic.id = ID_ALLOW_MATERIALS;
	uiVidOptions.hiTextures.generic.type = QMTYPE_CHECKBOX;
	uiVidOptions.hiTextures.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_ACT_ONRELEASE|QMF_MOUSEONLY|QMF_DROPSHADOW;
	uiVidOptions.hiTextures.generic.name = "Allow materials";
	uiVidOptions.hiTextures.generic.x = 72;
	uiVidOptions.hiTextures.generic.y = 665;
	uiVidOptions.hiTextures.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.hiTextures.generic.statusText = "let engine replace 8-bit textures with full color hi-res prototypes (if present)";

	uiVidOptions.showInfo.generic.id = ID_SHOW_INFO;
	uiVidOptions.showInfo.generic.type = QMTYPE_CHECKBOX;
	uiVidOptions.showInfo.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_ACT_ONRELEASE|QMF_MOUSEONLY|QMF_DROPSHADOW;
	uiVidOptions.showInfo.generic.name = "Show debug info";
	uiVidOptions.showInfo.generic.x = 72;
	uiVidOptions.showInfo.generic.y = 580;
	uiVidOptions.showInfo.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.showInfo.generic.statusText = "show the frame rate, resolution and free memory at the top of the screen";

	uiVidOptions.textures.generic.id = ID_TEXTURES;
	uiVidOptions.textures.generic.type = QMTYPE_SPINCONTROL;
	uiVidOptions.textures.generic.flags = QMF_CENTER_JUSTIFY|QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.textures.generic.x = 100;	// the arrows are drawn 39 to the left of this; 100 puts their edge on the slider track (the track outline sticks out to the left of the slider x)
	uiVidOptions.textures.generic.y = 485;
	uiVidOptions.textures.generic.width = 330;
	uiVidOptions.textures.generic.height = 26;
	uiVidOptions.textures.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.textures.generic.statusText = "Best: most memory. Balanced: 16-bit. Compact: smallest, fits big maps. Applies to the next level you load.";
	uiVidOptions.resolution.generic.id = ID_RESOLUTION;
	uiVidOptions.resolution.generic.type = QMTYPE_SPINCONTROL;
	uiVidOptions.resolution.generic.flags = QMF_CENTER_JUSTIFY|QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiVidOptions.resolution.generic.x = 100;	// the arrows are drawn 39 to the left of this; 100 puts their edge on the slider track (the track outline sticks out to the left of the slider x)
	uiVidOptions.resolution.generic.y = 530;
	uiVidOptions.resolution.generic.width = 330;
	uiVidOptions.resolution.generic.height = 26;
	uiVidOptions.resolution.generic.callback = UI_VidOptions_Callback;
	uiVidOptions.resolution.generic.statusText = "720p and 1080i need an HDTV cable and that mode turned on in the dashboard. No anti-aliasing. 720p uses about 4 MB more memory, 1080i about 16 MB more (experimental on a 64 MB console). Applies the next time the game starts.";
	uiVidOptions.resolution.minValue = 0.0f;
	uiVidOptions.resolution.maxValue = 2.0f;
	uiVidOptions.resolution.range = 1.0f;

	uiVidOptions.textures.minValue = 0.0f;
	uiVidOptions.textures.maxValue = 3.0f;
	uiVidOptions.textures.range = 1.0f;

	UI_VidOptions_GetConfig();

#ifdef _XBOX
	// "Allow materials" would load bigger textures, and the simple sky only looks worse: not for a 64 MB console
	uiVidOptions.fastSky.generic.flags |= QMF_HIDDEN;
	uiVidOptions.hiTextures.generic.flags |= QMF_HIDDEN;
#endif

	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.background );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.banner );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.done );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.screenSize );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.gammaIntensity );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.brightness );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.fastSky );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.hiTextures );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.testImage );
#ifdef _XBOX
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.showInfo );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.textures );
	UI_AddItem( &uiVidOptions.menu, (void *)&uiVidOptions.resolution );
#endif
}

/*
=================
UI_VidOptions_Precache
=================
*/
void UI_VidOptions_Precache( void )
{
	PIC_Load( ART_BACKGROUND );
	PIC_Load( ART_BANNER );
}

/*
=================
UI_VidOptions_Menu
=================
*/
void UI_VidOptions_Menu( void )
{
	UI_VidOptions_Precache();
	UI_VidOptions_Init();

	UI_PushMenu( &uiVidOptions.menu );
}