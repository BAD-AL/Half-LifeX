/*
Xbox cheats menu: only offered when D:\enable_cheats.txt exists (xbox_cheats cvar) and a game is running.
The engine switches sv_cheats on at start-up in that case, so every level loaded afterwards has the weapon
cheats enabled (the game DLL reads sv_cheats once per level).
*/

#include "extdll.h"
#include "basemenu.h"
#include "utils.h"
#include "menu_btnsbmp_table.h"

#define ART_BANNER		"gfx/shell/head_cheats"

#define ID_BACKGROUND	0
#define ID_BANNER		1
#define ID_GOD		2
#define ID_NOCLIP		3
#define ID_NOTARGET		4
#define ID_WEAPONS		5
#define ID_HEAL		6
#define ID_DONE		7
#define ID_MAPLIST		8
#define ID_MSGHINT		9
#define ID_GRAVITY		10
#define ID_TOUR		11
#define ID_LOGTO		12
#define ID_COMMANDS	13
#define ID_CMDLIST	14
#define ID_CMDDONE	15

#define CHEAT_MAXCMDS	32
#define CHEAT_CMDLEN	96
#define CHEAT_CMDLABEL	48

#define CHEAT_MAXMAPS	200
#define CHEAT_MAPLEN	32

typedef struct
{
	menuFramework_s	menu;

	menuBitmap_s	background;
	menuBitmap_s	banner;

	menuPicButton_s	god;
	menuPicButton_s	noclip;
	menuPicButton_s	notarget;
	menuPicButton_s	gravity;
	menuPicButton_s	weapons;
	menuPicButton_s	heal;
	menuPicButton_s	tour;
	menuPicButton_s	commands;
	menuPicButton_s	done;
	menuSpinControl_s	logTo;

	menuAction_s	hintMessage;
	menuScrollList_s	mapList;

	char		godText[32];
	char		noclipText[32];
	char		notargetText[32];
	char		gravityText[32];

	int		numCmds;	// lines of enable_cheats.txt that are commands
	char		mapName[CHEAT_MAXMAPS][CHEAT_MAPLEN];
	char		mapLabel[CHEAT_MAXMAPS][64];
	const char	*mapPtr[CHEAT_MAXMAPS + 1];
} uiCheats_t;

static uiCheats_t	uiCheats;

// "Log to": the device the log goes to. The engine (sys_xbox.c) tells which devices exist (xbox_logavail, a bit
// mask), where it logs now (xbox_logdev, 0 none, 1 hard drive, 2 .. 9 cards 1A .. 4B) and whether a card log
// stopped (xbox_logfull). Leaving the menu starts the logging (logto command); after that it can't change.
static const char *s_logNames[] =
{
	"Log to: None", "Log to: HDD", "Log to: 1A", "Log to: 1B", "Log to: 2A",
	"Log to: 2B", "Log to: 3A", "Log to: 3B", "Log to: 4A", "Log to: 4B"
};
static int		s_logChoice;	// chosen while not logging, kept when the menu is closed and opened again
static int		s_logPrev, s_logDev, s_logFull;
static unsigned int	s_logAvail = 1;
static char		s_logLabel[32];

static void UI_Cheats_LogRead( void )
{
	CLIENT_COMMAND( TRUE, "logscan\n" );	// look for cards now
	s_logDev = (int)( CVAR_GET_FLOAT( "xbox_logdev" ) + 0.5f );
	s_logFull = CVAR_GET_FLOAT( "xbox_logfull" ) > 0.5f;
	s_logAvail = (unsigned int)( CVAR_GET_FLOAT( "xbox_logavail" ) + 0.5f );
}

static void UI_Cheats_LogText( void )
{
	int	i = (int)( uiCheats.logTo.curValue + 0.5f );

	if( i < 0 ) i = 0;
	if( i > 9 ) i = 9;

	if( s_logDev && s_logFull )
	{
		_snprintf( s_logLabel, sizeof( s_logLabel ), "%s (full)", s_logNames[i] );
		uiCheats.logTo.generic.name = s_logLabel;
	}
	else uiCheats.logTo.generic.name = s_logNames[i];
}

static void UI_Cheats_LogSetup( void )
{
	UI_Cheats_LogRead();

	if( s_logDev )
		s_logChoice = s_logDev;
	else if( !( s_logAvail & ( 1 << s_logChoice )))
		s_logChoice = 0;

	uiCheats.logTo.curValue = (float)s_logChoice;
	s_logPrev = s_logChoice;

	// logging already, or nothing but None to choose: show it, but it can't be changed
	if( s_logDev || s_logAvail <= 1 )
		uiCheats.logTo.generic.flags |= QMF_GRAYED;

	UI_Cheats_LogText();
}

// the spin control moved: skip the devices that aren't there
static void UI_Cheats_LogChanged( void )
{
	int	cur = (int)( uiCheats.logTo.curValue + 0.5f );
	int	step = ( cur >= s_logPrev ) ? 1 : -1;

	while( cur >= 0 && cur <= 9 && !( s_logAvail & ( 1 << cur )))
		cur += step;

	if( cur < 0 || cur > 9 )
		cur = s_logPrev;

	uiCheats.logTo.curValue = (float)cur;
	s_logPrev = s_logChoice = cur;
	UI_Cheats_LogText();
}

// leaving the menu (Done, B, or a button that closes it): start the logging on the chosen device
static void UI_Cheats_LogApply( void )
{
	char	cmd[32];

	if( CVAR_GET_FLOAT( "xbox_logdev" ) > 0.5f || s_logChoice <= 0 )
		return;

	_snprintf( cmd, sizeof( cmd ), "logto %i\n", s_logChoice );
	CLIENT_COMMAND( TRUE, cmd );	// now, so a Memory tour started right after finds the log running

	// it didn't start (no space, no card): back to None, the engine said why
	if( CVAR_GET_FLOAT( "xbox_logdev" ) < 0.5f )
		s_logChoice = 0;
}

// chapter names for the map list (the campaign maps of each chapter)
static const struct { const char *chapter; const char *maps; } s_chapters[] =
{
	{ "Black Mesa Inbound",		"c0a0 c0a0a c0a0b c0a0c c0a0d c0a0e" },
	{ "Anomalous Materials",	"c1a0 c1a0a c1a0b c1a0d c1a0e" },
	{ "Unforeseen Consequences",	"c1a0c c1a1 c1a1a c1a1b c1a1c c1a1d c1a1f" },
	{ "Hazard Course",		"t0a0 t0a0a t0a0b t0a0b1 t0a0b2 t0a0c t0a0d" },
	{ "(empty map)",		"c1a4e" },
	{ "Office Complex",		"c1a2 c1a2a c1a2b c1a2c c1a2d" },
	{ "We've Got Hostiles",		"c1a3 c1a3a c1a3b c1a3c c1a3d" },
	{ "Blast Pit",			"c1a4 c1a4b c1a4d c1a4f c1a4g c1a4i c1a4j c1a4k" },
	{ "Power Up",			"c2a1 c2a1a c2a1b" },
	{ "On a Rail",			"c2a2 c2a2a c2a2b1 c2a2b2 c2a2c c2a2d c2a2e c2a2f c2a2g c2a2h" },
	{ "Apprehension",		"c2a3 c2a3a c2a3b c2a3c c2a3d c2a3e" },
	{ "Residue Processing",		"c2a4 c2a4a c2a4b c2a4c" },
	{ "Questionable Ethics",	"c2a4d c2a4e c2a4f c2a4g" },
	{ "Surface Tension",		"c2a5 c2a5a c2a5b c2a5c c2a5d c2a5e c2a5f c2a5g c2a5w c2a5x" },
	{ "Forget About Freeman!",	"c3a1 c3a1a c3a1b" },
	{ "Lambda Core",		"c3a2 c3a2a c3a2b c3a2c c3a2d c3a2e c3a2f" },
	{ "Xen",			"c4a1" },
	{ "Interloper",			"c4a1a c4a1b c4a1c c4a1d c4a1e c4a1f" },
	{ "Gonarch's Lair",		"c4a2 c4a2a c4a2b" },
	{ "Nihilanth",			"c4a3" },
	{ "Conclusion",			"c5a1" },
};

static const char *UI_Cheats_ChapterOf( const char *map )
{
	int	len = strlen( map );

	for( int i = 0; i < (int)( sizeof( s_chapters ) / sizeof( s_chapters[0] )); i++ )
	{
		const char *p = s_chapters[i].maps;

		while( *p )
		{
			const char *end = strchr( p, ' ' );
			int tokenLen = end ? (int)( end - p ) : (int)strlen( p );

			if( tokenLen == len && !strnicmp( p, map, len ))
				return s_chapters[i].chapter;

			if( !end ) break;
			p = end + 1;
		}
	}

	return NULL;
}

static void UI_Cheats_Labels( void )
{
	sprintf( uiCheats.gravityText, "Low gravity: %s", CVAR_GET_FLOAT( "sv_gravity" ) < 800.0f ? "ON" : "off" );
	sprintf( uiCheats.godText, "God mode: %s", CVAR_GET_FLOAT( "xbox_god" ) > 0.0f ? "ON" : "off" );
	sprintf( uiCheats.noclipText, "No clip: %s", CVAR_GET_FLOAT( "xbox_noclip" ) > 0.0f ? "ON" : "off" );
	sprintf( uiCheats.notargetText, "No target: %s", CVAR_GET_FLOAT( "xbox_notarget" ) > 0.0f ? "ON" : "off" );
}

// The engine commands god, noclip and notarget only toggle, and the game clears them on death or respawn, so the labels
// follow the real state the engine publishes every frame (xbox_god, xbox_noclip, xbox_notarget in sv_main.c).
static void UI_Cheats_Draw( void )
{
	UI_Cheats_Labels();
	UI_DrawMenu( &uiCheats.menu );
}

static int UI_Cheats_CompareMaps( const void *a, const void *b )
{
	return strcmp(( const char * )a, ( const char * )b );
}

// maplist.txt (optional, in the game folder): "Chapter name | map map map" per line, "//" for comments.
// Gives the list in that order with those chapter names (the memory tour reads it too, see sv_cmds.c).
// Returns the number of maps, 0 if there is no file.
static int UI_Cheats_ReadMapFile( void )
{
	char	*buf = (char *)LOAD_FILE( "maplist.txt", NULL );
	char	*p;
	int	n = 0;

	if( !buf ) return 0;

	for( p = buf; *p && n < CHEAT_MAXMAPS; )
	{
		char	*line = p, *bar, *end;
		char	chapter[48];
		int	len;

		while( *p && *p != '\n' ) p++;
		if( *p ) *p++ = 0;

		if( line[0] == '/' && line[1] == '/' ) continue;
		bar = strchr( line, '|' );
		if( !bar ) continue;

		// the chapter name is the text in front of the bar
		while( *line == ' ' || *line == '\t' ) line++;
		end = bar;
		while( end > line && ( end[-1] == ' ' || end[-1] == '\t' )) end--;
		len = (int)( end - line );
		if( len > (int)sizeof( chapter ) - 1 ) len = sizeof( chapter ) - 1;
		memcpy( chapter, line, len );
		chapter[len] = 0;

		line = bar + 1;
		while( *line && n < CHEAT_MAXMAPS )
		{
			char	name[CHEAT_MAPLEN];
			char	path[CHEAT_MAPLEN + 16];
			int	i, j;

			while( *line == ' ' || *line == '\t' || *line == '\r' ) line++;
			for( i = 0; *line && *line != ' ' && *line != '\t' && *line != '\r' && i < CHEAT_MAPLEN - 1; line++ )
				name[i++] = *line;
			name[i] = 0;
			while( *line && *line != ' ' && *line != '\t' && *line != '\r' ) line++;
			if( !name[0] ) break;

			sprintf( path, "maps/%s.bsp", name );
			if( !FILE_EXISTS( path )) continue;

			for( j = 0; j < n; j++ )
				if( !stricmp( uiCheats.mapName[j], name ))
					break;
			if( j < n ) continue;

			strcpy( uiCheats.mapName[n], name );
			if( chapter[0] )
				_snprintf( uiCheats.mapLabel[n], sizeof( uiCheats.mapLabel[n] ), "%s - %s", name, chapter );
			else strcpy( uiCheats.mapLabel[n], name );
			uiCheats.mapLabel[n][sizeof( uiCheats.mapLabel[n] ) - 1] = 0;
			n++;
		}
	}

	FREE_FILE( buf );
	return n;
}

static void UI_Cheats_GetMapList( void )
{
	char	**filenames;
	int	i, n = 0, numFiles;

	n = UI_Cheats_ReadMapFile();
	if( n > 0 )
	{
		for( i = 0; i < n; i++ )
			uiCheats.mapPtr[i] = uiCheats.mapLabel[i];
		uiCheats.mapPtr[n] = NULL;
		uiCheats.mapList.itemNames = uiCheats.mapPtr;
		return;
	}
	n = 0;

	// the maps of the game that is running: the game folder first; Half-Life's maps (the base game folder is on the
	// search path too) only when the game has none of its own
	filenames = FS_SEARCH( "maps/*.bsp", &numFiles, TRUE );
	if( numFiles == 0 )
		filenames = FS_SEARCH( "maps/*.bsp", &numFiles, FALSE );

	for( i = 0; i < numFiles && n < CHEAT_MAXMAPS; i++ )
	{
		char	name[CHEAT_MAPLEN];
		int	j;

		COM_FileBase( filenames[i], name );
		if( !name[0] || name[0] == '_' )
			continue;

		for( j = 0; j < n; j++ )
			if( !stricmp( uiCheats.mapName[j], name ))
				break;
		if( j < n ) continue;	// the same map in a pak and in a folder

		strncpy( uiCheats.mapName[n], name, CHEAT_MAPLEN - 1 );
		n++;
	}

	qsort( uiCheats.mapName, n, CHEAT_MAPLEN, UI_Cheats_CompareMaps );

	for( i = 0; i < n; i++ )
	{
		// the title the map carries itself (worldspawn "message"), so the list names the maps of any game without a
		// maplist.txt; Half-Life's own chapter table is the fallback for maps without one
		const char *title = GET_MAP_TITLE( uiCheats.mapName[i] );
		const char *chapter = ( title && title[0] ) ? title : UI_Cheats_ChapterOf( uiCheats.mapName[i] );

		memset( uiCheats.mapLabel[i], 0, sizeof( uiCheats.mapLabel[i] ));
		if( chapter )
			_snprintf( uiCheats.mapLabel[i], sizeof( uiCheats.mapLabel[i] ) - 1, "%s - %s", uiCheats.mapName[i], chapter );
		else strncpy( uiCheats.mapLabel[i], uiCheats.mapName[i], sizeof( uiCheats.mapLabel[i] ) - 1 );

		uiCheats.mapPtr[i] = uiCheats.mapLabel[i];
	}
	uiCheats.mapPtr[n] = NULL;

	uiCheats.mapList.itemNames = uiCheats.mapPtr;
}

// The commands from D:\enable_cheats.txt: one per line, "Label | command" (the command may hold several, split by ;),
// or just the command. Blank lines and lines starting with // or # are skipped. The Commands screen lists them.
typedef struct
{
	menuFramework_s	menu;
	menuBitmap_s	background;
	menuBitmap_s	banner;
	menuAction_s	hintMessage;
	menuPicButton_s	done;
	menuScrollList_s	list;

	char		label[CHEAT_MAXCMDS][CHEAT_CMDLABEL];
	char		cmd[CHEAT_MAXCMDS][CHEAT_CMDLEN];
	const char	*ptr[CHEAT_MAXCMDS + 1];
	int		count;
} uiCheatCmds_t;

static uiCheatCmds_t	uiCmds;

static void UI_Cheats_ReadCommands( void )
{
	FILE	*f;
	char	line[256];

	uiCmds.count = 0;
	uiCmds.ptr[0] = NULL;

#ifdef _XBOX
	f = fopen( "D:\\enable_cheats.txt", "rb" );
	if( !f ) return;

	while( uiCmds.count < CHEAT_MAXCMDS && fgets( line, sizeof( line ), f ))
	{
		char	*p = line, *bar, *end;
		int	n = uiCmds.count;

		while( *p == ' ' || *p == '\t' ) p++;
		end = p + strlen( p );
		while( end > p && ( end[-1] == '\r' || end[-1] == '\n' || end[-1] == ' ' || end[-1] == '\t' )) end--;
		*end = 0;

		if( !*p || *p == '#' || ( p[0] == '/' && p[1] == '/' )) continue;

		bar = strchr( p, '|' );
		if( bar )
		{
			char	*le = bar, *c = bar + 1;

			while( le > p && ( le[-1] == ' ' || le[-1] == '\t' )) le--;
			*le = 0;
			while( *c == ' ' || *c == '\t' ) c++;
			if( !*c ) continue;
			strncpy( uiCmds.label[n], p, CHEAT_CMDLABEL - 1 );
			strncpy( uiCmds.cmd[n], c, CHEAT_CMDLEN - 1 );
		}
		else
		{
			strncpy( uiCmds.label[n], p, CHEAT_CMDLABEL - 1 );
			strncpy( uiCmds.cmd[n], p, CHEAT_CMDLEN - 1 );
		}
		uiCmds.label[n][CHEAT_CMDLABEL - 1] = 0;
		uiCmds.cmd[n][CHEAT_CMDLEN - 1] = 0;
		if( !uiCmds.label[n][0] ) strcpy( uiCmds.label[n], uiCmds.cmd[n] );

		uiCmds.ptr[n] = uiCmds.label[n];
		uiCmds.count++;
		uiCmds.ptr[uiCmds.count] = NULL;
	}
	fclose( f );
#endif
}

static void UI_CheatCmds_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	if( event != QM_ACTIVATED ) return;

	if( item->id == ID_CMDDONE )
		UI_PopMenu();
	else if( item->id == ID_CMDLIST && uiCmds.ptr[uiCmds.list.curItem] )
	{
		char	cmd[CHEAT_CMDLEN + 2];

		_snprintf( cmd, sizeof( cmd ) - 1, "%s\n", uiCmds.cmd[uiCmds.list.curItem] );
		cmd[sizeof( cmd ) - 1] = 0;
		CLIENT_COMMAND( FALSE, cmd );
		UI_CloseMenu();
	}
}

static void UI_CheatCmds_Init( void )
{
	// keep the entries read when the menu is only rebuilt (video change)
	int	count = uiCmds.count;

	if( !count ) UI_Cheats_ReadCommands();

	uiCmds.menu.vidInitFunc = UI_CheatCmds_Init;

	uiCmds.background.generic.id = ID_BACKGROUND;
	uiCmds.background.generic.type = QMTYPE_BITMAP;
	uiCmds.background.generic.flags = QMF_INACTIVE;
	uiCmds.background.generic.x = 0;
	uiCmds.background.generic.y = 0;
	uiCmds.background.generic.width = 1024;
	uiCmds.background.generic.height = 768;
	uiCmds.background.pic = ART_BACKGROUND;

	uiCmds.banner.generic.id = ID_BANNER;
	uiCmds.banner.generic.type = QMTYPE_BITMAP;
	uiCmds.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiCmds.banner.generic.x = UI_BANNER_POSX;
	uiCmds.banner.generic.y = UI_BANNER_POSY;
	uiCmds.banner.generic.width = UI_BANNER_WIDTH;
	uiCmds.banner.generic.height = UI_BANNER_HEIGHT;
	uiCmds.banner.pic = ART_BANNER;

	uiCmds.done.generic.id = ID_CMDDONE;
	uiCmds.done.generic.type = QMTYPE_BM_BUTTON;
	uiCmds.done.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiCmds.done.generic.name = "Done";
	uiCmds.done.generic.statusText = "Go back";
	uiCmds.done.generic.x = 72;
	uiCmds.done.generic.y = 580;
	uiCmds.done.generic.callback = UI_CheatCmds_Callback;
	UI_UtilSetupPicButton( &uiCmds.done, PC_CONFIG );

	uiCmds.hintMessage.generic.id = ID_MSGHINT;
	uiCmds.hintMessage.generic.type = QMTYPE_ACTION;
	uiCmds.hintMessage.generic.flags = QMF_INACTIVE|QMF_SMALLFONT;
	uiCmds.hintMessage.generic.color = uiColorHelp;
	uiCmds.hintMessage.generic.name = "Run command (A):";
	uiCmds.hintMessage.generic.x = 560;
	uiCmds.hintMessage.generic.y = 225;

	uiCmds.list.generic.id = ID_CMDLIST;
	uiCmds.list.generic.type = QMTYPE_SCROLLLIST;
	uiCmds.list.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_SMALLFONT;
	uiCmds.list.generic.x = 560;
	uiCmds.list.generic.y = 255;
	uiCmds.list.generic.width = 440;
	uiCmds.list.generic.height = 360;
	uiCmds.list.generic.callback = UI_CheatCmds_Callback;
	uiCmds.list.itemNames = uiCmds.ptr;

	UI_AddItem( &uiCmds.menu, (void *)&uiCmds.background );
	UI_AddItem( &uiCmds.menu, (void *)&uiCmds.banner );
	UI_AddItem( &uiCmds.menu, (void *)&uiCmds.done );
	UI_AddItem( &uiCmds.menu, (void *)&uiCmds.hintMessage );
	UI_AddItem( &uiCmds.menu, (void *)&uiCmds.list );
}

static void UI_CheatCmds_Menu( void )
{
	memset( &uiCmds, 0, sizeof( uiCmds ));
	UI_CheatCmds_Init();
	UI_PushMenu( &uiCmds.menu );
	UI_SetCursorToItem( &uiCmds.menu, &uiCmds.list );
}

static void UI_Cheats_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	if( event == QM_CHANGED && item->id == ID_LOGTO )
	{
		UI_Cheats_LogChanged();
		return;
	}

	if( event != QM_ACTIVATED )
		return;

	switch( item->id )
	{
	case ID_GOD:
		CLIENT_COMMAND( FALSE, "god\n" );
		break;
	case ID_NOCLIP:
		CLIENT_COMMAND( FALSE, "noclip\n" );
		break;
	case ID_NOTARGET:
		CLIENT_COMMAND( FALSE, "notarget\n" );
		break;
	case ID_GRAVITY:
		// Xen gravity: the game puts it back to normal (800) when a level loads
		CVAR_SET_FLOAT( "sv_gravity", CVAR_GET_FLOAT( "sv_gravity" ) < 800.0f ? 800.0f : 200.0f );
		UI_Cheats_Labels();
		break;
	case ID_WEAPONS:
		CLIENT_COMMAND( FALSE, "impulse 101\n" );
		UI_Cheats_LogApply();
		UI_CloseMenu();
		break;
	case ID_HEAL:
		CLIENT_COMMAND( FALSE, "give item_healthkit\n" );
		CLIENT_COMMAND( FALSE, "give item_battery\n" );
		UI_Cheats_LogApply();
		UI_CloseMenu();
		break;
	case ID_TOUR:
		{
			// memory test: every campaign map in turn from the highlighted one (maptour in sv_cmds.c)
			char	cmd[64];

			UI_Cheats_LogApply();
			sprintf( cmd, "maptour %s\n", uiCheats.mapPtr[uiCheats.mapList.curItem] ? uiCheats.mapName[uiCheats.mapList.curItem] : "" );
			CLIENT_COMMAND( FALSE, cmd );
			UI_CloseMenu();
		}
		break;
	case ID_MAPLIST:
		if( uiCheats.mapPtr[uiCheats.mapList.curItem] )
		{
			char	cmd[64];

			// keeps the inventory, like walking through a level change
			UI_Cheats_LogApply();
			sprintf( cmd, "changelevel %s\n", uiCheats.mapName[uiCheats.mapList.curItem] );
			CLIENT_COMMAND( FALSE, cmd );
			UI_CloseMenu();
		}
		break;
	case ID_COMMANDS:
		UI_CheatCmds_Menu();
		break;
	case ID_DONE:
		UI_PopMenu();
		break;
	}
}

static void UI_Cheats_SetupButton( menuPicButton_s *b, int id, const char *name, const char *status, int y )
{
	b->generic.id = id;
	b->generic.type = QMTYPE_BM_BUTTON;
	b->generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	b->generic.name = name;
	b->generic.statusText = status;
	b->generic.x = 72;
	b->generic.y = y;
	b->generic.callback = UI_Cheats_Callback;

	UI_UtilSetupPicButton( b, PC_CONFIG );
}

static void UI_Cheats_Init( void )
{
	memset( &uiCheats, 0, sizeof( uiCheats_t ));

	uiCheats.menu.vidInitFunc = UI_Cheats_Init;
	uiCheats.menu.closeFunc = UI_Cheats_LogApply;
	uiCheats.menu.drawFunc = UI_Cheats_Draw;	// the engine publishes the real state (xbox_god, xbox_noclip, xbox_notarget)

	UI_Cheats_Labels();
	UI_Cheats_GetMapList();
	UI_Cheats_ReadCommands();
	uiCheats.numCmds = uiCmds.count;

	uiCheats.background.generic.id = ID_BACKGROUND;
	uiCheats.background.generic.type = QMTYPE_BITMAP;
	uiCheats.background.generic.flags = QMF_INACTIVE;
	uiCheats.background.generic.x = 0;
	uiCheats.background.generic.y = 0;
	uiCheats.background.generic.width = 1024;
	uiCheats.background.generic.height = 768;
	uiCheats.background.pic = ART_BACKGROUND;

	uiCheats.banner.generic.id = ID_BANNER;
	uiCheats.banner.generic.type = QMTYPE_BITMAP;
	uiCheats.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiCheats.banner.generic.x = UI_BANNER_POSX;
	uiCheats.banner.generic.y = UI_BANNER_POSY;
	uiCheats.banner.generic.width = UI_BANNER_WIDTH;
	uiCheats.banner.generic.height = UI_BANNER_HEIGHT;
	uiCheats.banner.pic = ART_BANNER;

	UI_Cheats_SetupButton( &uiCheats.god, ID_GOD, uiCheats.godText, "Take no damage", 230 );
	UI_Cheats_SetupButton( &uiCheats.noclip, ID_NOCLIP, uiCheats.noclipText, "Fly through walls", 280 );
	UI_Cheats_SetupButton( &uiCheats.notarget, ID_NOTARGET, uiCheats.notargetText, "Enemies don't notice you", 330 );
	UI_Cheats_SetupButton( &uiCheats.gravity, ID_GRAVITY, uiCheats.gravityText, "Float like in Xen", 380 );
	UI_Cheats_SetupButton( &uiCheats.weapons, ID_WEAPONS, "All weapons", "All weapons and ammo", 430 );
	UI_Cheats_SetupButton( &uiCheats.heal, ID_HEAL, "Health + armor", "A health kit and a battery", 480 );
	UI_Cheats_SetupButton( &uiCheats.commands, ID_COMMANDS, "Commands", "Your own commands from enable_cheats.txt", 580 );
	UI_Cheats_SetupButton( &uiCheats.done, ID_DONE, "Done", "Go back", uiCheats.numCmds ? 630 : 580 );
	if( !uiCheats.numCmds ) uiCheats.commands.generic.flags |= QMF_HIDDEN;
	UI_Cheats_SetupButton( &uiCheats.tour, ID_TOUR, "Memory tour", "Visit every campaign map from the highlighted one and log the memory (starts the log set in Log to)", 530 );

	uiCheats.logTo.generic.id = ID_LOGTO;
	uiCheats.logTo.generic.type = QMTYPE_SPINCONTROL;
	uiCheats.logTo.generic.flags = QMF_CENTER_JUSTIFY|QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiCheats.logTo.generic.x = 72;
	uiCheats.logTo.generic.y = uiCheats.numCmds ? 690 : 640;
	uiCheats.logTo.generic.width = 330;
	uiCheats.logTo.generic.height = 26;
	uiCheats.logTo.generic.callback = UI_Cheats_Callback;
	uiCheats.logTo.generic.statusText = "Where the memory log is written (hard drive or a memory card). It starts when you leave this menu and can't be changed after that.";
	uiCheats.logTo.minValue = 0.0f;
	uiCheats.logTo.maxValue = 9.0f;
	uiCheats.logTo.range = 1.0f;
	UI_Cheats_LogSetup();

	uiCheats.hintMessage.generic.id = ID_MSGHINT;
	uiCheats.hintMessage.generic.type = QMTYPE_ACTION;
	uiCheats.hintMessage.generic.flags = QMF_INACTIVE|QMF_SMALLFONT;
	uiCheats.hintMessage.generic.color = uiColorHelp;
	uiCheats.hintMessage.generic.name = "Jump to map (A):";
	uiCheats.hintMessage.generic.x = 560;
	uiCheats.hintMessage.generic.y = 225;

	uiCheats.mapList.generic.id = ID_MAPLIST;
	uiCheats.mapList.generic.type = QMTYPE_SCROLLLIST;
	uiCheats.mapList.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_SMALLFONT;
	uiCheats.mapList.generic.x = 560;
	uiCheats.mapList.generic.y = 255;
	uiCheats.mapList.generic.width = 440;
	uiCheats.mapList.generic.height = 360;
	uiCheats.mapList.generic.callback = UI_Cheats_Callback;

	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.background );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.banner );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.god );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.noclip );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.notarget );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.gravity );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.weapons );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.heal );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.tour );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.commands );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.done );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.logTo );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.hintMessage );
	UI_AddItem( &uiCheats.menu, (void *)&uiCheats.mapList );
}

void UI_Cheats_Precache( void )
{
	PIC_Load( ART_BACKGROUND );
	PIC_Load( ART_BANNER );
}

void UI_Cheats_Menu( void )
{
	UI_Cheats_Precache();
	UI_Cheats_Init();

	UI_PushMenu( &uiCheats.menu );

#ifdef _XBOX
	UI_SetCursorToItem( &uiCheats.menu, &uiCheats.mapList );	// the map list has focus, not Log to
#endif
}
