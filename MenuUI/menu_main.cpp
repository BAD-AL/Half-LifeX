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

//MARTY - Fixed slashes for the below block
#define ART_MINIMIZE_N	"gfx\\shell\\min_n" 
#define ART_MINIMIZE_F	"gfx\\shell\\min_f"
#define ART_MINIMIZE_D	"gfx\\shell\\min_d"
#define ART_CLOSEBTN_N	"gfx\\shell\\cls_n"
#define ART_CLOSEBTN_F	"gfx\\shell\\cls_f"
#define ART_CLOSEBTN_D	"gfx\\shell\\cls_d"

#define ID_BACKGROUND	0
#define ID_CONSOLE		1
#define ID_RESUME		2
#define ID_NEWGAME		3
#define ID_HAZARDCOURSE	4
#define ID_CONFIGURATION	5
#define ID_SAVERESTORE	6	
#define ID_MULTIPLAYER	7
#define ID_CUSTOMGAME	8
#define ID_CREDITS		9
#define ID_QUIT		10
#define ID_QUIT_BUTTON	11
#define ID_MINIMIZE		12
#define ID_MSGBOX	 	13
#define ID_MSGTEXT	 	14
#define ID_CHEATS	 	15
#define ID_GAMESPIN	16
#define ID_TESTS	 	17
#define ID_QUITGAME	18
#define ID_YES	 	130
#define ID_NO	 	131

typedef struct
{
	menuFramework_s	menu;

	menuBitmap_s	background;
	menuPicButton_s	console;
	menuPicButton_s	resumeGame;
	menuPicButton_s	newGame;
	menuPicButton_s	hazardCourse;
	menuPicButton_s	configuration;
	menuPicButton_s	saveRestore;
	menuPicButton_s	cheats;
	menuPicButton_s	tests;
	menuPicButton_s	quitGame;
	menuPicButton_s	multiPlayer;
	menuPicButton_s	customGame;
#ifdef _XBOX
	menuSpinControl_s	gameSpin;	// replaces the Select game button: spin through the games, A starts the one shown
#endif
	menuPicButton_s	credits;
	menuPicButton_s	quit;

#ifndef _XBOX // Remove mouse close and exit buttons
	menuBitmap_s	minimizeBtn;
	menuBitmap_s	quitButton;
#endif

	// quit dialog
	menuAction_s	logStatus;	// why the log is not running (xbox_logstatus), bottom of the screen
	menuAction_s	msgBox;
	menuAction_s	quitMessage;
	menuAction_s	dlgMessage1;
	menuPicButton_s	yes;
	menuPicButton_s	no;
} uiMain_t;

static uiMain_t		uiMain;

#ifdef _XBOX
// the test commands (menu_uitest.cpp) call the main menu "main"
bool UI_IsMainMenu( menuFramework_s *menu )
{
	return menu == &uiMain.menu;
}
#endif

static void UI_Main_Init( void );

/*
=================
UI_MsgBox_Ownerdraw
=================
*/
#ifdef _XBOX
// a failure of the log (enable_log.txt or Cheats, Log to): the text the engine left in xbox_logstatus
static void UI_Main_LogStatusDraw( void *self )
{
	menuCommon_s	*item = (menuCommon_s *)self;
	const char	*text = CVAR_GET_STRING( "xbox_logstatus" );
	int		w = UI_SMALL_CHAR_WIDTH * uiStatic.scaleX, h = UI_SMALL_CHAR_HEIGHT * uiStatic.scaleY;

	if( !text || !text[0] )
		return;

	UI_FillRect( item->x, item->y, item->width, item->height, uiPromptBgColor );
	UI_DrawString( item->x + 8 * uiStatic.scaleX, item->y + 4 * uiStatic.scaleY, item->width, h, text, uiColorWhite, true, w, h, 0, true );
}
#endif

static void UI_MsgBox_Ownerdraw( void *self )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	UI_FillRect( item->x, item->y, item->width, item->height, uiPromptBgColor );
}

/*
=================
UI_Background_Ownerdraw
=================
*/
#ifdef _XBOX
static char uiMainGameLine[96];	// "Playing: Half-Life: Opposing Force", empty when there is no choice of games
static char uiMainSelectHint[96];

#define UI_MAIN_MAXGAMES	16
static char uiGameFolder[UI_MAIN_MAXGAMES][64];
static char uiGameTitle[UI_MAIN_MAXGAMES][64];
static int uiGameCount;
static int uiGameRunning;	// the game that is running, an index into the lists above
static int uiGameShown;		// the one the spinner shows
static char uiGameSpinHint[128];

static int uiBaseGray[3];	// New game, Hazard course, Load game: grayed for their own reasons

// New game, Hazard course and Load game belong to the game that is running. While the spinner shows another game
// they are grayed, so choosing the game (A on the spinner restarts into it) comes first.
static void UI_Main_ApplyGameChoice( void )
{
	menuPicButton_s	*btn[3] = { &uiMain.newGame, &uiMain.hazardCourse, &uiMain.saveRestore };
	int		i, diverged = ( uiGameShown != uiGameRunning );

	for( i = 0; i < 3; i++ )
	{
		if( diverged || uiBaseGray[i] )
			btn[i]->generic.flags |= QMF_GRAYED;
		else btn[i]->generic.flags &= ~QMF_GRAYED;
	}
}

// the spinner is drawn like the buttons around it
static void UI_Main_GameSpinDraw( void *self )
{
	menuSpinControl_s	*sc = (menuSpinControl_s *)self;

	UI_XboxSpinAsButton( sc );

	// another game than the running one is shown: say what A does, in the place and style of the hints of the other buttons
	if( uiGameShown != uiGameRunning && (menuCommon_s *)sc == UI_ItemAtCursor( sc->generic.parent ))
	{
		static const char	hint[] = "Press A to switch to this game";
		int		x = 290, w = UI_SMALL_CHAR_WIDTH * strlen( hint ), r, g, b;

		UI_ScaleCoords( &x, NULL, &w, NULL );
		x += sc->generic.x2;	// where the item was placed; generic.x was moved left for the arrow bitmaps

		UnpackRGB( r, g, b, uiColorHelp );
		TextMessageSetColor( r, g, b );
		DrawConsoleString( x, sc->generic.y, (char *)hint );
	}
}

// the picture on the right: the game the spinner shows (outside a game) or the running one
static void UI_Main_GamePic( void )
{
	int	i = CL_IsActive() ? uiGameRunning : uiGameShown;

	if( uiGameCount > 0 )
		UI_XboxDrawGamePic( uiGameFolder[i], uiGameTitle[i], 640, 250, 280, 210 );
	else UI_XboxDrawGamePic( gMenu.m_gameinfo.gamefolder, gMenu.m_gameinfo.title, 640, 250, 280, 210 );
}
#endif

static void UI_Background_Ownerdraw( void *self )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	// map has background
	if( CVAR_GET_FLOAT( "cl_background" ))
		return;

	UI_DrawBackground_Callback( self );

#ifdef _XBOX
	// which game this is, above the buttons (only when there is more than one to choose from)
	// in a game: which game this is. On the main menu only while the spinner shows a different one, because then the
	// buttons above it (New game, Load game, Hazard course) still belong to the game that is running.
	if( uiMainGameLine[0] && ( CL_IsActive() || uiGameShown != uiGameRunning ))
	{
		int	w = UI_SMALL_CHAR_WIDTH * uiStatic.scaleX, h = UI_SMALL_CHAR_HEIGHT * uiStatic.scaleY;

		char	line[192];

		if( CL_IsActive( ))
			strcpy( line, uiMainGameLine );
		else sprintf( line, "Playing: %s (New game, Load game and Hazard course are for it)", gMenu.m_gameinfo.title );

		// top left corner, on a dark box so the background picture does not swallow it
		int	tw = (int)strlen( line ) * w;
		int	px = 60 * uiStatic.scaleX, py = 28 * uiStatic.scaleY;

		UI_FillRect( px - 10 * uiStatic.scaleX, py - 6 * uiStatic.scaleY, tw + 20 * uiStatic.scaleX, h + 12 * uiStatic.scaleY, PackRGBA( 0, 0, 0, 190 ));
		UI_DrawString( px, py, tw, h, line, uiColorHelp, true, w, h, 0, true );
	}

	UI_Main_GamePic();
#endif

	if (uiStatic.m_fHaveSteamBackground || uiStatic.m_fDisableLogo)
		return; // no logos for steam background

	if( GetLogoLength() <= 0.05f || GetLogoWidth() <= 32 )
		return;	// don't draw stub logo (GoldSrc rules)

	float	logoWidth, logoHeight, logoPosY;
	float	scaleX, scaleY;

	scaleX = ScreenWidth / 640.0f;
	scaleY = ScreenHeight / 480.0f;

	logoWidth = GetLogoWidth() * scaleX;
	logoHeight = GetLogoHeight() * scaleY;
	logoPosY = 70 * scaleY;	// 70 it's empirically determined value (magic number)

	DRAW_LOGO( "logo.avi", 0, logoPosY, logoWidth, logoHeight );
}

static void UI_QuitDialog( void )
{
	// toggle main menu between active\inactive
	// show\hide quit dialog
	uiMain.console.generic.flags ^= QMF_INACTIVE; 
	uiMain.resumeGame.generic.flags ^= QMF_INACTIVE;
	uiMain.newGame.generic.flags ^= QMF_INACTIVE;
	uiMain.hazardCourse.generic.flags ^= QMF_INACTIVE;
	uiMain.saveRestore.generic.flags ^= QMF_INACTIVE;
	uiMain.configuration.generic.flags ^= QMF_INACTIVE;
	uiMain.multiPlayer.generic.flags ^= QMF_INACTIVE;
	uiMain.customGame.generic.flags ^= QMF_INACTIVE;
	uiMain.credits.generic.flags ^= QMF_INACTIVE;
	uiMain.quit.generic.flags ^= QMF_INACTIVE;
#ifdef _XBOX
	uiMain.cheats.generic.flags ^= QMF_INACTIVE;	// or it stays usable under the prompt and A no longer means Ok
	uiMain.tests.generic.flags ^= QMF_INACTIVE;
	uiMain.quitGame.generic.flags ^= QMF_INACTIVE;
#endif
#ifndef _XBOX //MARTY - Remove mouse close and exit buttons
	uiMain.minimizeBtn.generic.flags ^= QMF_INACTIVE;
	uiMain.quitButton.generic.flags ^= QMF_INACTIVE;
#endif

	uiMain.msgBox.generic.flags ^= QMF_HIDDEN;
	uiMain.quitMessage.generic.flags ^= QMF_HIDDEN;
	uiMain.no.generic.flags ^= QMF_HIDDEN;
	uiMain.yes.generic.flags ^= QMF_HIDDEN;

}

static void UI_PromptDialog( void )
{
	// toggle main menu between active\inactive
	// show\hide quit dialog
	uiMain.console.generic.flags ^= QMF_INACTIVE; 
	uiMain.resumeGame.generic.flags ^= QMF_INACTIVE;
	uiMain.newGame.generic.flags ^= QMF_INACTIVE;
	uiMain.hazardCourse.generic.flags ^= QMF_INACTIVE;
	uiMain.saveRestore.generic.flags ^= QMF_INACTIVE;
	uiMain.configuration.generic.flags ^= QMF_INACTIVE;
	uiMain.multiPlayer.generic.flags ^= QMF_INACTIVE;
	uiMain.customGame.generic.flags ^= QMF_INACTIVE;
	uiMain.credits.generic.flags ^= QMF_INACTIVE;
	uiMain.quit.generic.flags ^= QMF_INACTIVE;
#ifdef _XBOX
	uiMain.cheats.generic.flags ^= QMF_INACTIVE;	// or it stays usable under the prompt and A no longer means Ok
	uiMain.tests.generic.flags ^= QMF_INACTIVE;
	uiMain.quitGame.generic.flags ^= QMF_INACTIVE;
#endif
#ifndef _XBOX //MARTY - Remove mouse close and exit buttons
	uiMain.minimizeBtn.generic.flags ^= QMF_INACTIVE;
	uiMain.quitButton.generic.flags ^= QMF_INACTIVE;
#endif

	uiMain.msgBox.generic.flags ^= QMF_HIDDEN;
	uiMain.dlgMessage1.generic.flags ^= QMF_HIDDEN;
	uiMain.no.generic.flags ^= QMF_HIDDEN;
	uiMain.yes.generic.flags ^= QMF_HIDDEN;

}

/*
=================
UI_Main_KeyFunc
=================
*/
static const char *UI_Main_KeyFunc( int key, int down )
{
	if( down && key == K_ESCAPE )
	{
		if ( CL_IsActive( ))
		{
			if(!( uiMain.dlgMessage1.generic.flags & QMF_HIDDEN ))
				UI_PromptDialog();
			else if(!( uiMain.quitMessage.generic.flags & QMF_HIDDEN ))
				UI_QuitDialog();
			else UI_CloseMenu();
		}
#ifndef _XBOX
		else UI_QuitDialog();
#endif
		return uiSoundNull;
	}
	return UI_DefaultKey( &uiMain.menu, key, down );
}

/*
=================
UI_Main_ActivateFunc
=================
*/
static void UI_Main_ActivateFunc( void )
{
	if ( !CL_IsActive( ))
		uiMain.resumeGame.generic.flags |= QMF_HIDDEN;

#ifdef _XBOX
	// the log can start after this menu was built (a card named in enable_log.txt): follow it
	if( CVAR_GET_FLOAT( "xbox_logdev" ) > 0.0f )
		uiMain.quitGame.generic.flags &= ~QMF_HIDDEN;
#endif

	if( gpGlobals->developer )
	{
		uiMain.console.generic.y = CL_IsActive() ? 180 : 230;
		UI_ScaleCoords( NULL, &uiMain.console.generic.y, NULL, NULL );
	}
}

/*
=================
UI_Main_HazardCourse
=================
*/
static void UI_Main_HazardCourse( void )
{
	if( CVAR_GET_FLOAT( "host_serverstate" ) && CVAR_GET_FLOAT( "maxplayers" ) > 1 )
		HOST_ENDGAME( "end of the game" );

	CVAR_SET_FLOAT( "skill", 1.0f );
	CVAR_SET_FLOAT( "deathmatch", 0.0f );
	CVAR_SET_FLOAT( "teamplay", 0.0f );
	CVAR_SET_FLOAT( "pausable", 1.0f ); // singleplayer is always allowing pause
	CVAR_SET_FLOAT( "coop", 0.0f );

	BACKGROUND_TRACK( NULL, NULL );

	CLIENT_COMMAND( FALSE, "hazardcourse\n" );
}

/*
=================
UI_Main_Callback
=================
*/
static void UI_Main_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	switch( item->id )
	{
	case ID_QUIT_BUTTON:
		if( event == QM_PRESSED )
			((menuBitmap_s *)self)->focusPic = ART_CLOSEBTN_D;
		else ((menuBitmap_s *)self)->focusPic = ART_CLOSEBTN_F;
		break;
	case ID_MINIMIZE:
		if( event == QM_PRESSED )
			((menuBitmap_s *)self)->focusPic = ART_MINIMIZE_D;
		else ((menuBitmap_s *)self)->focusPic = ART_MINIMIZE_F;
		break;
	}

#ifdef _XBOX
	if( item->id == ID_GAMESPIN )
	{
		menuSpinControl_s	*sc = (menuSpinControl_s *)self;

		if( event == QM_CHANGED )
		{
			uiGameShown = bound( 0, (int)( sc->curValue + 0.5f ), uiGameCount - 1 );
			sc->generic.name = uiGameTitle[uiGameShown];

			if( uiGameShown == uiGameRunning )
				sprintf( uiGameSpinHint, "Playing %s", uiGameTitle[uiGameShown] );
			else sprintf( uiGameSpinHint, "Press A to restart as %s", uiGameTitle[uiGameShown] );

			UI_Main_ApplyGameChoice();
		}
		else if( event == QM_ACTIVATED && uiGameShown != uiGameRunning )
		{
			char	cmd[128];

			// starts the XBE again with that game (Sys_XboxChangeGame)
			sprintf( cmd, "game %s\n", uiGameFolder[uiGameShown] );
			CLIENT_COMMAND( FALSE, cmd );
		}
		return;
	}
#endif

	if( event != QM_ACTIVATED )
		return;

	switch( item->id )
	{
	case ID_CONSOLE:
		UI_SetActiveMenu( FALSE );
		KEY_SetDest( KEY_CONSOLE );
		break;
	case ID_RESUME:
		UI_CloseMenu();
		break;
	case ID_NEWGAME:
		UI_NewGame_Menu();
		break;
	case ID_HAZARDCOURSE:
		if( CL_IsActive( ))
			UI_PromptDialog();
		else UI_Main_HazardCourse();
		break;
	case ID_MULTIPLAYER:
		UI_MultiPlayer_Menu();
		break;
	case ID_CONFIGURATION:
		UI_Options_Menu();
		break;
	case ID_SAVERESTORE:
		if( CL_IsActive( ))
			UI_SaveLoad_Menu();
		else UI_LoadGame_Menu();
		break;
	case ID_CUSTOMGAME:
		UI_CustomGame_Menu();
		break;
	case ID_CREDITS:
		UI_Credits_Menu();
		break;
	case ID_CHEATS:
		UI_Cheats_Menu();
		break;
	case ID_TESTS:
		UI_Tests_Menu();
		break;
	case ID_QUITGAME:
		CLIENT_COMMAND( FALSE, "quitgame\n" );	// leaves from the input loop like the quit combo: closes the log, back to the dashboard
		break;
	case ID_QUIT:
	case ID_QUIT_BUTTON:
		UI_QuitDialog();
		break;
	case ID_MINIMIZE:
		CLIENT_COMMAND( FALSE, "minimize\n" );
		break;
	case ID_YES:
		if( !( uiMain.quitMessage.generic.flags & QMF_HIDDEN ))
		{
#ifdef _XBOX
			// disconnect aborts the rest of the frame, so nothing after it would run: close the dialog first, and
			// rebuild this menu for "no game running" (menu_main) with the next command
			UI_QuitDialog();
			CLIENT_COMMAND( FALSE, "disconnect\nmenu_main\n" );
#else
			CLIENT_COMMAND( FALSE, "quit\n" );
#endif
		}
		else UI_Main_HazardCourse();
		break;
	case ID_NO:
		if( !( uiMain.quitMessage.generic.flags & QMF_HIDDEN ))
			UI_QuitDialog();
		else UI_PromptDialog();
		break;
	}
}

/*
=================
UI_Main_Init
=================
*/
static void UI_Main_Init( void )
{
	bool bTrainMap;
	bool bCustomGame;

	memset( &uiMain, 0, sizeof( uiMain_t ));

	// training map is present and not equal to startmap
	if( strlen( gMenu.m_gameinfo.trainmap ) && stricmp( gMenu.m_gameinfo.trainmap, gMenu.m_gameinfo.startmap ))
		bTrainMap = true;
	else bTrainMap = false;

	if( CVAR_GET_FLOAT( "host_allow_changegame" ))
		bCustomGame = true;
	else bCustomGame = false;

	// precache .avi file and get logo width and height
	PRECACHE_LOGO( "logo.avi" );

	uiMain.menu.vidInitFunc = UI_Main_Init;
	uiMain.menu.keyFunc = UI_Main_KeyFunc;
	uiMain.menu.activateFunc = UI_Main_ActivateFunc;

	uiMain.background.generic.id = ID_BACKGROUND;
	uiMain.background.generic.type = QMTYPE_BITMAP;
	uiMain.background.generic.flags = QMF_INACTIVE;
	uiMain.background.generic.x = 0;
	uiMain.background.generic.y = 0;
	uiMain.background.generic.width = 1024;
	uiMain.background.generic.height = 768;
#ifdef _XBOX_NOAVILOGO //MARTY
	uiMain.background.pic = UI_XboxBackgroundName();
#else
	uiMain.background.pic = ART_BACKGROUND;
#endif
	uiMain.background.generic.ownerdraw = UI_Background_Ownerdraw;

	uiMain.console.generic.id = ID_CONSOLE;
	uiMain.console.generic.type = QMTYPE_BM_BUTTON;
	uiMain.console.generic.name = "Console";
	uiMain.console.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiMain.console.generic.x = 72;
	uiMain.console.generic.y = CL_IsActive() ? 180 : 230;
	uiMain.console.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.console, PC_CONSOLE );

	uiMain.resumeGame.generic.id = ID_RESUME;
	uiMain.resumeGame.generic.type = QMTYPE_BM_BUTTON;
	uiMain.resumeGame.generic.name = "Resume game";
	uiMain.resumeGame.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.resumeGame.generic.statusText = "Return to game.";
	uiMain.resumeGame.generic.x = 72;
	uiMain.resumeGame.generic.y = 230;
	uiMain.resumeGame.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.resumeGame, PC_RESUME_GAME );

	uiMain.newGame.generic.id = ID_NEWGAME;
	uiMain.newGame.generic.type = QMTYPE_BM_BUTTON;
	uiMain.newGame.generic.name = "New game";
	uiMain.newGame.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.newGame.generic.statusText = "Start a new game.";
	uiMain.newGame.generic.x = 72;
	uiMain.newGame.generic.y = 280;
	uiMain.newGame.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.newGame, PC_NEW_GAME );

	if ( gMenu.m_gameinfo.gamemode == GAME_MULTIPLAYER_ONLY || !strlen( gMenu.m_gameinfo.startmap ))
		uiMain.newGame.generic.flags |= QMF_GRAYED;

	uiMain.hazardCourse.generic.id = ID_HAZARDCOURSE;
	uiMain.hazardCourse.generic.type = QMTYPE_BM_BUTTON;
	uiMain.hazardCourse.generic.name = "Hazard course";
	uiMain.hazardCourse.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.hazardCourse.generic.statusText = "Learn how to play the game";
	uiMain.hazardCourse.generic.x = 72;
	uiMain.hazardCourse.generic.y = 330;
	uiMain.hazardCourse.generic.callback = UI_Main_Callback;
	
	UI_UtilSetupPicButton( &uiMain.hazardCourse, PC_HAZARD_COURSE );

	// "Hazard course" is Half-Life's (and Blue Shift's) name for it; Opposing Force calls it Boot Camp. The Xbox menu
	// draws the button's name as text, so the label follows the game.
	{
		const char *train = gMenu.m_gameinfo.trainmap;

		if( !stricmp( train, "c1a0" ) || !stricmp( train, "ba_hazard1" ))
			uiMain.hazardCourse.generic.name = "Hazard course";
		else
		{
			if( !strnicmp( train, "ofboot", 6 ))
				uiMain.hazardCourse.generic.name = "Boot camp";
			else uiMain.hazardCourse.generic.name = "Training";
		}
	}

	uiMain.saveRestore.generic.id = ID_SAVERESTORE;
	uiMain.saveRestore.generic.type = QMTYPE_BM_BUTTON;
	uiMain.saveRestore.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;

	// server.dll needs for reading savefiles or startup newgame
	if( !CheckGameDll( ))
	{
		uiMain.saveRestore.generic.flags |= QMF_GRAYED;
		uiMain.hazardCourse.generic.flags |= QMF_GRAYED;
		uiMain.newGame.generic.flags |= QMF_GRAYED;
	}

	if( CL_IsActive( ))
	{
		uiMain.saveRestore.generic.name = "Save\\Load Game";
		uiMain.saveRestore.generic.statusText = "Load a saved game, save the current game.";
		UI_UtilSetupPicButton(&uiMain.saveRestore,PC_SAVE_LOAD_GAME);
	}
	else
	{
		uiMain.saveRestore.generic.name = "Load Game";
		uiMain.saveRestore.generic.statusText = "Load a previously saved game.";
		uiMain.resumeGame.generic.flags |= QMF_HIDDEN;
		UI_UtilSetupPicButton( &uiMain.saveRestore, PC_LOAD_GAME );
	}

	uiMain.saveRestore.generic.x = 72;
	uiMain.saveRestore.generic.y = bTrainMap ? 380 : 330;
	uiMain.saveRestore.generic.callback = UI_Main_Callback;

	uiMain.configuration.generic.id = ID_CONFIGURATION;
	uiMain.configuration.generic.type = QMTYPE_BM_BUTTON;
	uiMain.configuration.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.configuration.generic.name = "Configuration";
	uiMain.configuration.generic.statusText = "Change game settings, configure controls";
	uiMain.configuration.generic.x = 72;
	uiMain.configuration.generic.y = bTrainMap ? 430 : 380;
	uiMain.configuration.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.configuration, PC_CONFIG );

#ifdef _XBOX
	// only with D:\enable_cheats.txt (the engine sets xbox_cheats) and while a game is running
	uiMain.cheats.generic.id = ID_CHEATS;
	uiMain.cheats.generic.type = QMTYPE_BM_BUTTON;
	uiMain.cheats.generic.name = "Cheats";
	uiMain.cheats.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.cheats.generic.statusText = "God mode, weapons, jump to a map";
	uiMain.cheats.generic.x = 72;
	uiMain.cheats.generic.y = 330;
	uiMain.cheats.generic.callback = UI_Main_Callback;
	UI_UtilSetupPicButton( &uiMain.cheats, PC_CONFIG );

	if( !CL_IsActive() || CVAR_GET_FLOAT( "xbox_cheats" ) <= 0.0f )
		uiMain.cheats.generic.flags |= QMF_HIDDEN;

	// only with the folder D:\tests (the engine sets xbox_tests), in a game or not: the scripts to run are listed there
	uiMain.tests.generic.id = ID_TESTS;
	uiMain.tests.generic.type = QMTYPE_BM_BUTTON;
	uiMain.tests.generic.name = "Tests";
	uiMain.tests.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.tests.generic.statusText = "Run a test script from D:\\tests";
	uiMain.tests.generic.x = 72;
	uiMain.tests.generic.y = 330;
	uiMain.tests.generic.callback = UI_Main_Callback;
	UI_UtilSetupPicButton( &uiMain.tests, PC_CONFIG );

	if( CVAR_GET_FLOAT( "xbox_tests" ) <= 0.0f )
		uiMain.tests.generic.flags |= QMF_HIDDEN;

	// only while the log is on (Cheats: Log to): a test run ends with a clean quit, which closes the log, and nobody else needs it
	uiMain.quitGame.generic.id = ID_QUITGAME;
	uiMain.quitGame.generic.type = QMTYPE_BM_BUTTON;
	uiMain.quitGame.generic.name = "Quit game";
	uiMain.quitGame.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.quitGame.generic.statusText = "Close the game and go to the dashboard";
	uiMain.quitGame.generic.x = 72;
	uiMain.quitGame.generic.y = 380;
	uiMain.quitGame.generic.callback = UI_Main_Callback;
	UI_UtilSetupPicButton( &uiMain.quitGame, PC_EXIT );

	if( CVAR_GET_FLOAT( "xbox_logdev" ) <= 0.0f )
		uiMain.quitGame.generic.flags |= QMF_HIDDEN;
#endif

	uiMain.multiPlayer.generic.id = ID_MULTIPLAYER;
	uiMain.multiPlayer.generic.type = QMTYPE_BM_BUTTON;
	uiMain.multiPlayer.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.multiPlayer.generic.name = "Multiplayer";
	uiMain.multiPlayer.generic.statusText = "Search for internet servers, configure character";
	uiMain.multiPlayer.generic.x = 72;
	uiMain.multiPlayer.generic.y = bTrainMap ? 480 : 430;
	uiMain.multiPlayer.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.multiPlayer, PC_MULTIPLAYER );

	if ( gMenu.m_gameinfo.gamemode == GAME_SINGLEPLAYER_ONLY )
		uiMain.multiPlayer.generic.flags |= QMF_GRAYED;

	if ( gMenu.m_gameinfo.gamemode == GAME_MULTIPLAYER_ONLY )
	{
		uiMain.saveRestore.generic.flags |= QMF_GRAYED;
		uiMain.hazardCourse.generic.flags |= QMF_GRAYED;
	}

	uiMain.customGame.generic.id = ID_CUSTOMGAME;
	uiMain.customGame.generic.type = QMTYPE_BM_BUTTON;
	uiMain.customGame.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.customGame.generic.name = "Custom Game";
	uiMain.customGame.generic.statusText = "Select a custom game";
	uiMain.customGame.generic.x = 72;
	uiMain.customGame.generic.y = bTrainMap ? 530 : 480;
	uiMain.customGame.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.customGame, PC_CUSTOM_GAME );

	uiMain.credits.generic.id = ID_CREDITS;
	uiMain.credits.generic.type = QMTYPE_BM_BUTTON;
	uiMain.credits.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.credits.generic.name = "About";
	uiMain.credits.generic.statusText = "Game credits";
	uiMain.credits.generic.x = 72;
	uiMain.credits.generic.y = (bCustomGame) ? (bTrainMap ? 580 : 530) : (bTrainMap ? 530 : 480);
	uiMain.credits.generic.callback = UI_Main_Callback;
	// too short execute string - not a real command

	UI_UtilSetupPicButton( &uiMain.credits, PC_VIEW_README );

	uiMain.quit.generic.id = ID_QUIT;
	uiMain.quit.generic.type = QMTYPE_BM_BUTTON;
	uiMain.quit.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiMain.quit.generic.name = "Quit";
	uiMain.quit.generic.statusText = "Quit from game";
	uiMain.quit.generic.x = 72;
	uiMain.quit.generic.y = (bCustomGame) ? (bTrainMap ? 630 : 580) : (bTrainMap ? 580 : 530);
	uiMain.quit.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.quit, PC_QUIT );

#ifndef _XBOX // Remove mouse close and exit buttons
	uiMain.minimizeBtn.generic.id = ID_MINIMIZE;
	uiMain.minimizeBtn.generic.type = QMTYPE_BITMAP;
	uiMain.minimizeBtn.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_MOUSEONLY|QMF_ACT_ONRELEASE;
	uiMain.minimizeBtn.generic.x = 952;
	uiMain.minimizeBtn.generic.y = 13;
	uiMain.minimizeBtn.generic.width = 32;
	uiMain.minimizeBtn.generic.height = 32;
	uiMain.minimizeBtn.generic.callback = UI_Main_Callback;
	uiMain.minimizeBtn.pic = ART_MINIMIZE_N;
	uiMain.minimizeBtn.focusPic = ART_MINIMIZE_F;

	uiMain.quitButton.generic.id = ID_QUIT_BUTTON;
	uiMain.quitButton.generic.type = QMTYPE_BITMAP;
	uiMain.quitButton.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_MOUSEONLY|QMF_ACT_ONRELEASE;
	uiMain.quitButton.generic.x = 984;
	uiMain.quitButton.generic.y = 13;
	uiMain.quitButton.generic.width = 32;
	uiMain.quitButton.generic.height = 32;
	uiMain.quitButton.generic.callback = UI_Main_Callback;
	uiMain.quitButton.pic = ART_CLOSEBTN_N;
	uiMain.quitButton.focusPic = ART_CLOSEBTN_F;
#endif

#ifdef _XBOX
	uiMain.logStatus.generic.id = ID_MSGBOX;
	uiMain.logStatus.generic.type = QMTYPE_ACTION;
	uiMain.logStatus.generic.flags = QMF_INACTIVE;
	uiMain.logStatus.generic.ownerdraw = UI_Main_LogStatusDraw;
	uiMain.logStatus.generic.x = 40;
	uiMain.logStatus.generic.y = 712;
	uiMain.logStatus.generic.width = 944;
	uiMain.logStatus.generic.height = 30;
#endif

	uiMain.msgBox.generic.id = ID_MSGBOX;
	uiMain.msgBox.generic.type = QMTYPE_ACTION;
	uiMain.msgBox.generic.flags = QMF_INACTIVE|QMF_HIDDEN;
	uiMain.msgBox.generic.ownerdraw = UI_MsgBox_Ownerdraw; // just a fill rectangle
	uiMain.msgBox.generic.x = 192;
	uiMain.msgBox.generic.y = 256;
	uiMain.msgBox.generic.width = 640;
	uiMain.msgBox.generic.height = 256;

	uiMain.quitMessage.generic.id = ID_MSGBOX;
	uiMain.quitMessage.generic.type = QMTYPE_ACTION;
	uiMain.quitMessage.generic.flags = QMF_INACTIVE|QMF_DROPSHADOW|QMF_HIDDEN|QMF_CENTER_JUSTIFY;
	uiMain.quitMessage.generic.name = "Are you sure you want to quit?";
	uiMain.quitMessage.generic.x = 192;
	uiMain.quitMessage.generic.y = 280;
	uiMain.quitMessage.generic.width = 640;
	uiMain.quitMessage.generic.height = 256;

	uiMain.dlgMessage1.generic.id = ID_MSGTEXT;
	uiMain.dlgMessage1.generic.type = QMTYPE_ACTION;
	uiMain.dlgMessage1.generic.flags = QMF_INACTIVE|QMF_DROPSHADOW|QMF_HIDDEN|QMF_CENTER_JUSTIFY;
	uiMain.dlgMessage1.generic.name = "Starting a Hazard Course will exit";
	uiMain.dlgMessage1.generic.x = 192;
	uiMain.dlgMessage1.generic.y = 280;
	uiMain.dlgMessage1.generic.width = 640;
	uiMain.dlgMessage1.generic.height = 256;

	uiMain.yes.generic.id = ID_YES;
	uiMain.yes.generic.type = QMTYPE_BM_BUTTON;
	uiMain.yes.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_HIDDEN;
	uiMain.yes.generic.name = UI_LABEL_OK;
	uiMain.yes.generic.x = 380;
	uiMain.yes.generic.y = 460;
	uiMain.yes.generic.callback = UI_Main_Callback;

	UI_UtilSetupPicButton( &uiMain.yes, PC_OK );

	uiMain.no.generic.id = ID_NO;
	uiMain.no.generic.type = QMTYPE_BM_BUTTON;
	uiMain.no.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_HIDDEN;
	uiMain.no.generic.name = UI_LABEL_CANCEL;
	uiMain.no.generic.x = 530;
	uiMain.no.generic.y = 460;
	uiMain.no.generic.callback = UI_Main_Callback;
	
	UI_UtilSetupPicButton( &uiMain.no, PC_CANCEL );

#ifdef _XBOX
	{
		// Xbox: no network or mod support, and no new game over a running one. The rest is stacked with no gaps.
		menuPicButton_s	*order[] = { &uiMain.resumeGame, &uiMain.newGame, &uiMain.hazardCourse, &uiMain.saveRestore,
				&uiMain.customGame, &uiMain.cheats, &uiMain.tests, &uiMain.configuration, &uiMain.credits, &uiMain.quit, &uiMain.quitGame };
		int		n, y = 230, numGames = 0;

		GET_GAMES_LIST( &numGames );

		uiMain.console.generic.flags |= QMF_HIDDEN;
		uiMain.multiPlayer.generic.flags |= QMF_HIDDEN;

		// no Xbox game exits to the dashboard from its own menu: in a game this leaves it for the main menu,
		// and the main menu has no Quit
		if( CL_IsActive( ))
		{
			uiMain.quit.generic.name = "Quit to main menu";
			uiMain.quit.generic.statusText = "Leave this game and return to the main menu";
			uiMain.quitMessage.generic.name = "Quit to the main menu?";
		}
		else uiMain.quit.generic.flags |= QMF_HIDDEN;

		// the game selector: only on the main menu (choosing a game starts the XBE again), and only when there is a choice
		uiMain.customGame.generic.name = "Select game";
		if( numGames >= 2 && gMenu.m_gameinfo.title[0] )
		{
			sprintf( uiMainGameLine, "Playing: %s", gMenu.m_gameinfo.title );
			sprintf( uiMainSelectHint, "Playing %s. Choose another game", gMenu.m_gameinfo.title );
			uiMain.customGame.generic.statusText = uiMainSelectHint;
		}
		else
		{
			uiMainGameLine[0] = 0;
			uiMain.customGame.generic.statusText = "Choose which game to play";
		}
		if( CL_IsActive( ) || numGames < 2 )
			uiMain.customGame.generic.flags |= QMF_HIDDEN;

		if( CL_IsActive( ))
		{
			uiMain.newGame.generic.flags |= QMF_HIDDEN;
			uiMain.hazardCourse.generic.flags |= QMF_HIDDEN;
		}

		for( n = 0; n < (int)( sizeof( order ) / sizeof( order[0] )); n++ )
		{
			if( order[n]->generic.flags & QMF_HIDDEN )
				continue;

			order[n]->generic.y = y;
			y += 50;
		}

		// the list of games for the spinner and the picture
		{
			GAMEINFO	**games = GET_GAMES_LIST( &numGames );

			uiGameCount = 0;
			uiGameRunning = uiGameShown = 0;

			for( n = 0; n < numGames && uiGameCount < UI_MAIN_MAXGAMES; n++ )
			{
				strncpy( uiGameFolder[uiGameCount], games[n]->gamefolder, sizeof( uiGameFolder[0] ) - 1 );
				strncpy( uiGameTitle[uiGameCount], games[n]->title[0] ? games[n]->title : games[n]->gamefolder, sizeof( uiGameTitle[0] ) - 1 );

				if( !stricmp( games[n]->gamefolder, gMenu.m_gameinfo.gamefolder ))
					uiGameRunning = uiGameShown = uiGameCount;
				uiGameCount++;
			}
		}

		uiBaseGray[0] = ( uiMain.newGame.generic.flags & QMF_GRAYED ) != 0;
		uiBaseGray[1] = ( uiMain.hazardCourse.generic.flags & QMF_GRAYED ) != 0;
		uiBaseGray[2] = ( uiMain.saveRestore.generic.flags & QMF_GRAYED ) != 0;

		// the spinner takes the place of the Select game button
		uiMain.gameSpin.generic.id = ID_GAMESPIN;
		uiMain.gameSpin.generic.type = QMTYPE_SPINCONTROL;
		uiMain.gameSpin.generic.flags = QMF_CENTER_JUSTIFY|QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
		uiMain.gameSpin.generic.x = 72;
		uiMain.gameSpin.generic.y = uiMain.customGame.generic.y;
		uiMain.gameSpin.generic.width = 400;
		uiMain.gameSpin.generic.height = UI_BUTTONS_HEIGHT;
		uiMain.gameSpin.generic.ownerdraw = UI_Main_GameSpinDraw;
		uiMain.gameSpin.generic.callback = UI_Main_Callback;
		uiMain.gameSpin.minValue = 0.0f;
		uiMain.gameSpin.maxValue = (float)( uiGameCount > 0 ? uiGameCount - 1 : 0 );
		uiMain.gameSpin.range = 1.0f;
		uiMain.gameSpin.curValue = (float)uiGameShown;
		uiMain.gameSpin.generic.name = uiGameCount > 0 ? uiGameTitle[uiGameShown] : "";
		sprintf( uiGameSpinHint, "Playing %s", uiGameCount > 0 ? uiGameTitle[uiGameShown] : "" );
		uiMain.gameSpin.generic.statusText = uiGameSpinHint;
		if( CL_IsActive() || numGames < 2 )
			uiMain.gameSpin.generic.flags |= QMF_HIDDEN;
		uiMain.customGame.generic.flags |= QMF_HIDDEN;
	}
#endif

	UI_AddItem( &uiMain.menu, (void *)&uiMain.background );

	if ( gpGlobals->developer )
		UI_AddItem( &uiMain.menu, (void *)&uiMain.console );

	UI_AddItem( &uiMain.menu, (void *)&uiMain.resumeGame );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.newGame );

	if ( bTrainMap )
		UI_AddItem( &uiMain.menu, (void *)&uiMain.hazardCourse );

	UI_AddItem( &uiMain.menu, (void *)&uiMain.saveRestore );
#ifdef _XBOX
	UI_AddItem( &uiMain.menu, (void *)&uiMain.cheats );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.tests );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.quitGame );
#endif
	UI_AddItem( &uiMain.menu, (void *)&uiMain.configuration );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.multiPlayer );

	if ( bCustomGame )
		UI_AddItem( &uiMain.menu, (void *)&uiMain.customGame );
#ifdef _XBOX
	UI_AddItem( &uiMain.menu, (void *)&uiMain.gameSpin );
#endif

	UI_AddItem( &uiMain.menu, (void *)&uiMain.credits );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.quit );
#ifndef _XBOX //MARTY - Remove mouse close and exit buttons
	UI_AddItem( &uiMain.menu, (void *)&uiMain.minimizeBtn );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.quitButton );
#endif
#ifdef _XBOX
	UI_AddItem( &uiMain.menu, (void *)&uiMain.logStatus );
#endif
	UI_AddItem( &uiMain.menu, (void *)&uiMain.msgBox );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.quitMessage );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.dlgMessage1 );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.no );
	UI_AddItem( &uiMain.menu, (void *)&uiMain.yes );
}

/*
=================
UI_Main_Precache
=================
*/
void UI_Main_Precache( void )
{
#ifdef _XBOX_NOAVILOGO
	PIC_Load( UI_XboxBackgroundName( ));
#endif
	PIC_Load( ART_BACKGROUND );
	PIC_Load( ART_MINIMIZE_N );
	PIC_Load( ART_MINIMIZE_F );
	PIC_Load( ART_MINIMIZE_D );
	PIC_Load( ART_CLOSEBTN_N );
	PIC_Load( ART_CLOSEBTN_F );
	PIC_Load( ART_CLOSEBTN_D );

	// precache .avi file and get logo width and height
	PRECACHE_LOGO( "logo.avi" );
}

/*
=================
UI_Main_Menu
=================
*/
void UI_Main_Menu( void )
{
	UI_Main_Precache();
	UI_Main_Init();

	UI_PushMenu( &uiMain.menu );
}