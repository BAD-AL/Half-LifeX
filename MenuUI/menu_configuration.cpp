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
#include ".\common\keydefs.h"
#include "menu_btnsbmp_table.h"

#define ART_BANNER	     	"gfx/shell/head_config"

#define ID_BACKGROUND    	0
#define ID_BANNER	     	1

#define ID_CONTROLS		2
#define ID_AUDIO	     	3
#define ID_VIDEO	     	4
#define ID_UPDATE   	5
#define ID_DONE	     	6
#define ID_MSGBOX	 	7
#define ID_CLEAR		9
#define ID_FONTTEST	10
#define ID_MSGTEXT	 	8
#define ID_YES	 	130
#define ID_NO	 	131

typedef struct
{
	menuFramework_s	menu;
	
	menuBitmap_s	background;
	menuBitmap_s	banner;

	menuPicButton_s	controls;
	menuPicButton_s	audio;
	menuPicButton_s	video;
	menuPicButton_s	update;
	menuPicButton_s	clear;
	menuPicButton_s	fontTest;
	menuPicButton_s	done;

	// update dialog
	menuAction_s	msgBox;
	menuAction_s	updatePrompt;
	menuPicButton_s	yes;
	menuPicButton_s	no;
} uiOptions_t;

static uiOptions_t		uiOptions;

/*
=================
UI_MsgBox_Ownerdraw
=================
*/
static void UI_MsgBox_Ownerdraw( void *self )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	UI_FillRect( item->x, item->y, item->width, item->height, uiPromptBgColor );
}

static void UI_CheckUpdatesDialog( void )
{
	// toggle configuration menu between active\inactive
	// show\hide CheckUpdates dialog
	uiOptions.controls.generic.flags ^= QMF_INACTIVE; 
	uiOptions.audio.generic.flags ^= QMF_INACTIVE;
	uiOptions.video.generic.flags ^= QMF_INACTIVE;
	uiOptions.update.generic.flags ^= QMF_INACTIVE;
	uiOptions.clear.generic.flags ^= QMF_INACTIVE;
	uiOptions.fontTest.generic.flags ^= QMF_INACTIVE;
	uiOptions.done.generic.flags ^= QMF_INACTIVE;

	uiOptions.msgBox.generic.flags ^= QMF_HIDDEN;
	uiOptions.updatePrompt.generic.flags ^= QMF_HIDDEN;
	uiOptions.no.generic.flags ^= QMF_HIDDEN;
	uiOptions.yes.generic.flags ^= QMF_HIDDEN;

}

/*
=================
UI_Options_KeyFunc
=================
*/
static const char *UI_Options_KeyFunc( int key, int down )
{
	if( down && key == K_ESCAPE && uiOptions.done.generic.flags & QMF_INACTIVE )
	{
		UI_CheckUpdatesDialog ();	// cancel 'check updates' dialog
		return uiSoundNull;
	}
	return UI_DefaultKey( &uiOptions.menu, key, down );
}

/*
=================
Font test: the text sizes the menus use, with the resolution, for judging readability
=================
*/
#define ART_FONTTEST_BANNER	"gfx/shell/head_fonttest"
#define IDF_BACKGROUND	0
#define IDF_BANNER		1
#define IDF_DONE		2
#define IDF_SAMPLE		3

typedef struct
{
	menuFramework_s	menu;

	menuBitmap_s	background;
	menuBitmap_s	banner;
	menuPicButton_s	done;
	menuAction_s	sample;
} uiFontTest_t;

static uiFontTest_t	uiFontTest;

// the looks the D-pad cycles through (left and right): fonts.wad font 0/1/2 are 14, 16 and 20 pixel rows (drawn enlarged by the scale)
typedef struct
{
	int		font;
	float		scale;
	int		bold;
	int		smooth;
	const char	*name;
} fontPreset_t;

static const fontPreset_t fontPresets[] =
{
	{ 2, 1.50f, 1, 1, "Large font, size 1.5, bold, smooth  (the default)" },
	{ 2, 1.25f, 1, 1, "Large font, size 1.25, bold, smooth" },
	{ 2, 1.00f, 1, 1, "Large font, size 1.0, bold, smooth" },
	{ 2, 1.50f, 0, 1, "Large font, size 1.5, not bold, smooth" },
	{ 2, 1.50f, 1, 0, "Large font, size 1.5, bold, sharp (no smoothing)" },
	{ 2, 1.75f, 1, 1, "Large font, size 1.75, bold, smooth" },
	{ 1, 1.50f, 1, 1, "Medium font, size 1.5, bold, smooth" },
	{ 1, 1.25f, 1, 1, "Medium font, size 1.25, bold, smooth" },
	{ 0, 1.50f, 1, 1, "Small font, size 1.5, bold, smooth" }
};

#define NUM_FONTPRESETS	( (int)( sizeof( fontPresets ) / sizeof( fontPresets[0] )))

static int	fontPresetCur;

static void UI_FontTest_FindPreset( void )
{
	int	i;

	fontPresetCur = -1;	// custom: the cvars were set some other way
	for( i = 0; i < NUM_FONTPRESETS; i++ )
	{
		if( (int)CVAR_GET_FLOAT( "ui_xfont" ) == fontPresets[i].font
		 && fabs( CVAR_GET_FLOAT( "ui_xfont_scale" ) - fontPresets[i].scale ) < 0.01f
		 && (int)CVAR_GET_FLOAT( "ui_xfont_bold" ) == fontPresets[i].bold
		 && (int)CVAR_GET_FLOAT( "ui_xfont_smooth" ) == fontPresets[i].smooth )
		{
			fontPresetCur = i;
			return;
		}
	}
}

static void UI_FontTest_StepPreset( int step )
{
	const fontPreset_t	*p;

	if( fontPresetCur < 0 )	// custom settings: right starts at the first look, left at the last
		fontPresetCur = ( step > 0 ) ? NUM_FONTPRESETS - 1 : 0;

	fontPresetCur = ( fontPresetCur + step + NUM_FONTPRESETS ) % NUM_FONTPRESETS;
	p = &fontPresets[fontPresetCur];

	CVAR_SET_FLOAT( "ui_xfont", p->font );
	CVAR_SET_FLOAT( "ui_xfont_scale", p->scale );
	CVAR_SET_FLOAT( "ui_xfont_bold", p->bold );
	CVAR_SET_FLOAT( "ui_xfont_smooth", p->smooth );
}

static void UI_FontTest_Ownerdraw( void *self )
{
	static const struct { int w, h; } sizes[] =
	{
		{ UI_SMALL_CHAR_WIDTH, UI_SMALL_CHAR_HEIGHT },
		{ UI_MED_CHAR_WIDTH, UI_MED_CHAR_HEIGHT },
		{ UI_BIG_CHAR_WIDTH, UI_BIG_CHAR_HEIGHT }
	};
	menuCommon_s	*item = (menuCommon_s *)self;
	char		line[160];
	int		i, x, y, w, h;

	UI_FillRect( item->x, item->y, item->width, item->height, uiPromptBgColor );

	x = item->x + 12 * uiStatic.scaleX;
	y = item->y + 4 * uiStatic.scaleY;
	w = UI_SMALL_CHAR_WIDTH * uiStatic.scaleX;
	h = UI_SMALL_CHAR_HEIGHT * uiStatic.scaleY;

	sprintf( line, "Screen %i x %i.  D-pad < > : change the look (%i of %i)", (int)ScreenWidth, (int)ScreenHeight, fontPresetCur + 1, NUM_FONTPRESETS );
	UI_DrawString( x, y, item->width, h, line, uiColorWhite, true, w, h, 0, true );
	y += h;

	UI_DrawString( x, y, item->width, h, fontPresetCur >= 0 ? fontPresets[fontPresetCur].name : "Custom settings (press < or > to start the list)", uiColorHelp, true, w, h, 0, true );
	y += h * 3 / 2;

	// the font of the menu buttons and titles, as the other screens draw it
	UI_XboxDrawText( x, y, "Configuration", PackRGB( 255, 200, 90 ), UI_XTEXT_TITLE );
	y += UI_XboxTextHeight( UI_XTEXT_TITLE ) + h / 2;
	UI_XboxDrawText( x, y, "Controls   Audio   Video   Done", PackRGB( 236, 177, 62 ), UI_XTEXT_BUTTON );
	y += UI_XboxTextHeight( UI_XTEXT_BUTTON );
	UI_XboxDrawText( x, y, "Focused button  0123456789", PackRGB( 255, 232, 160 ), UI_XTEXT_BUTTON );
	y += UI_XboxTextHeight( UI_XTEXT_BUTTON ) + h / 2;

	// the small menu font, in its three sizes
	for( i = 0; i < 3; i++ )
	{
		w = sizes[i].w * uiStatic.scaleX;
		h = sizes[i].h * uiStatic.scaleY;

		UI_DrawString( x, y, item->width, h, "ABCDEFGHIJKLMNOPQRSTUVWXYZ .,:;!?'-/()", uiColorWhite, true, w, h, 0, true );
		y += h;
		UI_DrawString( x, y, item->width, h, "abcdefghijklmnopqrstuvwxyz 0123456789", uiColorWhite, true, w, h, 0, true );
		y += h + h / 4;
	}
}

static const char *UI_FontTest_KeyFunc( int key, int down )
{
	if( down && ( key == K_DPAD_LEFT || key == K_LEFTARROW ))
	{
		UI_FontTest_StepPreset( -1 );
		return uiSoundMove;
	}
	if( down && ( key == K_DPAD_RIGHT || key == K_RIGHTARROW ))
	{
		UI_FontTest_StepPreset( 1 );
		return uiSoundMove;
	}
	return UI_DefaultKey( &uiFontTest.menu, key, down );
}

static void UI_FontTest_Callback( void *self, int event )
{
	if( event == QM_ACTIVATED && ((menuCommon_s *)self)->id == IDF_DONE )
		UI_PopMenu();
}

static void UI_FontTest_Init( void )
{
	memset( &uiFontTest, 0, sizeof( uiFontTest_t ));

	uiFontTest.menu.vidInitFunc = UI_FontTest_Init;
	uiFontTest.menu.keyFunc = UI_FontTest_KeyFunc;
	uiFontTest.menu.closeFunc = UI_SaveSettings;	// the chosen look is kept

	uiFontTest.background.generic.id = IDF_BACKGROUND;
	uiFontTest.background.generic.type = QMTYPE_BITMAP;
	uiFontTest.background.generic.flags = QMF_INACTIVE;
	uiFontTest.background.generic.x = 0;
	uiFontTest.background.generic.y = 0;
	uiFontTest.background.generic.width = 1024;
	uiFontTest.background.generic.height = 768;
	uiFontTest.background.pic = ART_BACKGROUND;

	uiFontTest.banner.generic.id = IDF_BANNER;
	uiFontTest.banner.generic.type = QMTYPE_BITMAP;
	uiFontTest.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiFontTest.banner.generic.x = UI_BANNER_POSX;
	uiFontTest.banner.generic.y = UI_BANNER_POSY;
	uiFontTest.banner.generic.width = UI_BANNER_WIDTH;
	uiFontTest.banner.generic.height = UI_BANNER_HEIGHT;
	uiFontTest.banner.pic = ART_FONTTEST_BANNER;

	uiFontTest.done.generic.id = IDF_DONE;
	uiFontTest.done.generic.type = QMTYPE_BM_BUTTON;
	uiFontTest.done.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiFontTest.done.generic.x = 72;
	uiFontTest.done.generic.y = 680;
	uiFontTest.done.generic.name = "Done";
	uiFontTest.done.generic.statusText = "This is the small status line at the bottom: can you read it comfortably? the D-pad left and right change the look";
	uiFontTest.done.generic.callback = UI_FontTest_Callback;

	UI_UtilSetupPicButton( &uiFontTest.done, PC_DONE );

	uiFontTest.sample.generic.id = IDF_SAMPLE;
	uiFontTest.sample.generic.type = QMTYPE_ACTION;
	uiFontTest.sample.generic.flags = QMF_INACTIVE;
	uiFontTest.sample.generic.ownerdraw = UI_FontTest_Ownerdraw;
	uiFontTest.sample.generic.x = 72;
	uiFontTest.sample.generic.y = 200;
	uiFontTest.sample.generic.width = 880;
	uiFontTest.sample.generic.height = 460;

	UI_AddItem( &uiFontTest.menu, (void *)&uiFontTest.background );
	UI_AddItem( &uiFontTest.menu, (void *)&uiFontTest.banner );
	UI_AddItem( &uiFontTest.menu, (void *)&uiFontTest.sample );
	UI_AddItem( &uiFontTest.menu, (void *)&uiFontTest.done );
}

static void UI_FontTest_Menu( void )
{
	PIC_Load( ART_BACKGROUND );
	UI_FontTest_FindPreset();
	UI_FontTest_Init();
	UI_PushMenu( &uiFontTest.menu );
}

/*
=================
UI_Options_Callback
=================
*/
static void UI_Options_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	if( event != QM_ACTIVATED )
		return;

	switch( item->id )
	{
	case ID_DONE:
		UI_PopMenu();
		break;
	case ID_CONTROLS:
		UI_Controls_Menu();
		break;
	case ID_AUDIO:
		UI_Audio_Menu();
		break;
	case ID_VIDEO:
		UI_Video_Menu();
		break;
	case ID_UPDATE:
	case ID_CLEAR:
		UI_CheckUpdatesDialog();
		break;
	case ID_FONTTEST:
		UI_FontTest_Menu();
		break;
	case ID_YES:
#ifdef _XBOX
		CLIENT_COMMAND( TRUE, "clearsettings\n" );	// deletes the saved settings and goes back to the dashboard
#else
		SHELL_EXECUTE( gMenu.m_gameinfo.update_url, NULL, TRUE );
#endif
		break;
	case ID_NO:
		UI_CheckUpdatesDialog();
		break;
	}
}

/*
=================
UI_Options_Init
=================
*/
static void UI_Options_Init( void )
{
	memset( &uiOptions, 0, sizeof( uiOptions_t ));

	uiOptions.menu.vidInitFunc = UI_Options_Init;
	uiOptions.menu.keyFunc = UI_Options_KeyFunc;

	uiOptions.background.generic.id = ID_BACKGROUND;
	uiOptions.background.generic.type = QMTYPE_BITMAP;
	uiOptions.background.generic.flags = QMF_INACTIVE;
	uiOptions.background.generic.x = 0;
	uiOptions.background.generic.y = 0;
	uiOptions.background.generic.width = 1024;
	uiOptions.background.generic.height = 768;
	uiOptions.background.pic = ART_BACKGROUND;

	uiOptions.banner.generic.id = ID_BANNER;
	uiOptions.banner.generic.type = QMTYPE_BITMAP;
	uiOptions.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiOptions.banner.generic.x = UI_BANNER_POSX;
	uiOptions.banner.generic.y = UI_BANNER_POSY;
	uiOptions.banner.generic.width = UI_BANNER_WIDTH;
	uiOptions.banner.generic.height = UI_BANNER_HEIGHT;
	uiOptions.banner.pic = ART_BANNER;

	uiOptions.controls.generic.id	= ID_CONTROLS;
	uiOptions.controls.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.controls.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.controls.generic.x = 72;
	uiOptions.controls.generic.y = 230;
	uiOptions.controls.generic.name = "Controls";
	uiOptions.controls.generic.statusText = "Change keyboard and mouse settings";
	uiOptions.controls.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.controls, PC_CONTROLS );

	uiOptions.audio.generic.id = ID_AUDIO;
	uiOptions.audio.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.audio.generic.flags	= QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.audio.generic.x = 72;
	uiOptions.audio.generic.y = 280;
	uiOptions.audio.generic.name = "Audio";
	uiOptions.audio.generic.statusText = "Change sound volume and quality";
	uiOptions.audio.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.audio, PC_AUDIO );

	uiOptions.video.generic.id = ID_VIDEO;
	uiOptions.video.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.video.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.video.generic.x = 72;
	uiOptions.video.generic.y = 330;
	uiOptions.video.generic.name = "Video";
	uiOptions.video.generic.statusText = "Change screen size, video mode and gamma";
	uiOptions.video.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.video, PC_VIDEO );

	uiOptions.update.generic.id = ID_UPDATE;
	uiOptions.update.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.update.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.update.generic.x = 72;
	uiOptions.update.generic.y = 380;
	uiOptions.update.generic.name = "Update";
	uiOptions.update.generic.statusText = "Donwload the latest version of the Xash3D engine";
	uiOptions.update.generic.callback = UI_Options_Callback;
	UI_UtilSetupPicButton(&uiOptions.update,PC_UPDATE);

	if( !strlen( gMenu.m_gameinfo.update_url ))
		uiOptions.update.generic.flags |= QMF_GRAYED;

	uiOptions.clear.generic.id = ID_CLEAR;
	uiOptions.clear.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.clear.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.clear.generic.x = 72;
	uiOptions.clear.generic.y = 380;
	uiOptions.clear.generic.name = "Clear settings";
	uiOptions.clear.generic.statusText = "Delete the saved controls, audio and video settings. The game closes and starts fresh next time";
	uiOptions.clear.generic.callback = UI_Options_Callback;
	UI_UtilSetupPicButton( &uiOptions.clear, PC_UPDATE );

	uiOptions.fontTest.generic.id = ID_FONTTEST;
	uiOptions.fontTest.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.fontTest.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.fontTest.generic.x = 72;
	uiOptions.fontTest.generic.y = 430;
	uiOptions.fontTest.generic.name = "Font Select";
	uiOptions.fontTest.generic.statusText = "Choose the menu font and size, and check the text sizes are readable at this resolution";
	uiOptions.fontTest.generic.callback = UI_Options_Callback;
	UI_UtilSetupPicButton( &uiOptions.fontTest, PC_UPDATE );

#ifndef _XBOX
	uiOptions.clear.generic.flags |= QMF_HIDDEN;	// the console builds only
	uiOptions.fontTest.generic.flags |= QMF_HIDDEN;
#endif

	uiOptions.done.generic.id = ID_DONE;
	uiOptions.done.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.done.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiOptions.done.generic.x = 72;
	uiOptions.done.generic.y = 430;
	uiOptions.done.generic.name = "Done";
	uiOptions.done.generic.statusText = "Go back to the Main Menu";
	uiOptions.done.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.done, PC_DONE );

	uiOptions.msgBox.generic.id = ID_MSGBOX;
	uiOptions.msgBox.generic.type = QMTYPE_ACTION;
	uiOptions.msgBox.generic.flags = QMF_INACTIVE|QMF_HIDDEN;
	uiOptions.msgBox.generic.ownerdraw = UI_MsgBox_Ownerdraw; // just a fill rectangle
	uiOptions.msgBox.generic.x = 192;
	uiOptions.msgBox.generic.y = 256;
	uiOptions.msgBox.generic.width = 640;
	uiOptions.msgBox.generic.height = 256;

	uiOptions.updatePrompt.generic.id = ID_MSGBOX;
	uiOptions.updatePrompt.generic.type = QMTYPE_ACTION;
	uiOptions.updatePrompt.generic.flags = QMF_INACTIVE|QMF_DROPSHADOW|QMF_HIDDEN;
	uiOptions.updatePrompt.generic.name = "Check the Internet for updates?";
	uiOptions.updatePrompt.generic.x = 248;
	uiOptions.updatePrompt.generic.y = 280;

	uiOptions.yes.generic.id = ID_YES;
	uiOptions.yes.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.yes.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_HIDDEN;
	uiOptions.yes.generic.name = UI_LABEL_OK;
	uiOptions.yes.generic.x = 380;
	uiOptions.yes.generic.y = 460;
	uiOptions.yes.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.yes, PC_OK );

	uiOptions.no.generic.id = ID_NO;
	uiOptions.no.generic.type = QMTYPE_BM_BUTTON;
	uiOptions.no.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_HIDDEN;
	uiOptions.no.generic.name = UI_LABEL_CANCEL;
	uiOptions.no.generic.x = 530;
	uiOptions.no.generic.y = 460;
	uiOptions.no.generic.callback = UI_Options_Callback;

	UI_UtilSetupPicButton( &uiOptions.no, PC_CANCEL );

#ifdef _XBOX
	// no internet update on a console
	uiOptions.update.generic.flags |= QMF_HIDDEN;
	uiOptions.done.generic.y = 480;
	uiOptions.updatePrompt.generic.name = "Clear all settings and quit?";
	uiOptions.updatePrompt.generic.x = 330;
#endif

	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.background );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.banner );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.done );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.controls );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.audio );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.video );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.update );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.clear );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.fontTest );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.msgBox );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.updatePrompt );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.no );
	UI_AddItem( &uiOptions.menu, (void *)&uiOptions.yes );
}

/*
=================
UI_Options_Precache
=================
*/
void UI_Options_Precache( void )
{
	PIC_Load( ART_BACKGROUND );
	PIC_Load( ART_BANNER );
}

/*
=================
UI_Options_Menu
=================
*/
void UI_Options_Menu( void )
{
	UI_Options_Precache();
	UI_Options_Init();
	
	UI_PushMenu( &uiOptions.menu );
}