/*
Xbox tests menu: only offered when the folder D:\tests exists (xbox_tests cvar). It lists the scripts in that folder; A on one runs it
(the "testrun" command, testfw.c in the engine). The scripts check things and write TEST lines to the log, see
notes/TestPlan.html. While a game is running the menu closes first, so the test sees the game and not a paused menu.
*/

#include "extdll.h"
#include "basemenu.h"
#include "utils.h"
#include "menu_btnsbmp_table.h"

#define ART_BANNER		"gfx/shell/head_tests"

#define ID_BACKGROUND	0
#define ID_BANNER		1
#define ID_DONE		2
#define ID_LIST		3
#define ID_HINT		4
#define ID_RESULT		5
#define ID_WATCH		6
#define ID_RUNALL		7
#define ID_LOGKEYS		8
#define ID_GROUP		9

#define TESTS_MAX		96
#define TESTS_NAMELEN	48
#define GROUPS_MAX		10
#define FOLDER_LEN		24

typedef struct
{
	menuFramework_s	menu;

	menuBitmap_s	background;
	menuBitmap_s	banner;

	menuPicButton_s	done;
	menuPicButton_s	runAll;
	menuAction_s	hint;
	menuAction_s	result;
	menuCheckBox_s	watch;
	menuCheckBox_s	logKeys;
	menuScrollList_s	list;
	menuSpinControl_s	group;

	char		name[TESTS_MAX][TESTS_NAMELEN];
	const char	*ptr[TESTS_MAX + 1];
	int		count;
	char		resultText[96];

	// the folders of D:\tests, as the spinner offers them: a group is one or two folders ("" is D:\tests itself)
	struct
	{
		char	label[48];
		char	folder[2][FOLDER_LEN];
		int	byHand;		// no "Run all" for it
	} groups[GROUPS_MAX];
	int		groupCount;
	int		groupCur;
	char		groupText[48];
	char		hintText[96];
} uiTests_t;

static uiTests_t	uiTests;

static int UI_Tests_Compare( const void *a, const void *b )
{
	return stricmp(( const char * )a, ( const char * )b );
}

// "folder/name" (or "name" for D:\tests itself) of the *.cfg files of one folder, appended to the list
static void UI_Tests_ScanFolder( const char *folder )
{
	WIN32_FIND_DATA	fd;
	HANDLE		h;
	char		pattern[MAX_PATH];

	if( folder[0] ) sprintf( pattern, "D:\\tests\\%s\\*.cfg", folder );
	else strcpy( pattern, "D:\\tests\\*.cfg" );

	h = FindFirstFile( pattern, &fd );
	if( h == INVALID_HANDLE_VALUE ) return;
	do
	{
		int	len = (int)strlen( fd.cFileName ) - 4;	// ".cfg"
		int	dlen = folder[0] ? (int)strlen( folder ) + 1 : 0;

		if(( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) || len <= 0 || dlen + len >= TESTS_NAMELEN )
			continue;
		if( folder[0] ) sprintf( uiTests.name[uiTests.count], "%s/", folder );
		memcpy( uiTests.name[uiTests.count] + dlen, fd.cFileName, len );
		uiTests.name[uiTests.count][dlen + len] = 0;
		uiTests.count++;
	} while( uiTests.count < TESTS_MAX && FindNextFile( h, &fd ));
	FindClose( h );
}

// the list for the chosen group, in alphabetical order
static void UI_Tests_Scan( void )
{
	int	i, rows;

	uiTests.count = 0;
	for( i = 0; i < 2; i++ )
	{
		// the second folder is only there when it was set; "" for the first one is D:\tests itself
		if( i == 1 && !uiTests.groups[uiTests.groupCur].folder[1][0] )
			break;
		UI_Tests_ScanFolder( uiTests.groups[uiTests.groupCur].folder[i] );
	}

	qsort( uiTests.name, uiTests.count, TESTS_NAMELEN, UI_Tests_Compare );

	for( i = 0; i < uiTests.count; i++ )
		uiTests.ptr[i] = uiTests.name[i];
	uiTests.ptr[uiTests.count] = NULL;
	uiTests.list.itemNames = uiTests.ptr;

	// the list has been set up already (it was built once with other items): start from the top again with the rows it has room for
	uiTests.list.numItems = uiTests.count;
	uiTests.list.curItem = 0;
	uiTests.list.topItem = 0;
	if( uiTests.list.generic.charHeight > 0 )
	{
		rows = ( uiTests.list.generic.height2 / uiTests.list.generic.charHeight ) - 2;
		if( rows > 0 )
			uiTests.list.numRows = ( rows > uiTests.count ) ? uiTests.count : rows;
	}
}

static int UI_Tests_FolderExists( const char *dirs, int ndirs, const char *name )
{
	int	i;

	for( i = 0; i < ndirs; i++ )
		if( !stricmp( dirs + i * FOLDER_LEN, name ))
			return 1;
	return 0;
}

static void UI_Tests_AddGroup( const char *label, const char *f1, const char *f2, int byHand )
{
	int	n = uiTests.groupCount;

	if( n >= GROUPS_MAX ) return;
	_snprintf( uiTests.groups[n].label, sizeof( uiTests.groups[n].label ) - 1, "%s", label );
	_snprintf( uiTests.groups[n].folder[0], FOLDER_LEN - 1, "%s", f1 );
	_snprintf( uiTests.groups[n].folder[1], FOLDER_LEN - 1, "%s", f2 );
	uiTests.groups[n].byHand = byHand;
	uiTests.groupCount++;
}

// the subfolders of D:\tests become the groups of the spinner: menu and game (each with "any"), then the rest
static void UI_Tests_ScanGroups( void )
{
	static char	dirs[GROUPS_MAX * FOLDER_LEN];
	WIN32_FIND_DATA	fd;
	HANDLE		h;
	int		i, ndirs = 0;
	char		label[48];
	const char	*any;

	memset( dirs, 0, sizeof( dirs ));
	h = FindFirstFile( "D:\\tests\\*", &fd );
	if( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if( !( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) || strlen( fd.cFileName ) >= FOLDER_LEN || fd.cFileName[0] == '.' )
				continue;
			strcpy( dirs + ndirs * FOLDER_LEN, fd.cFileName );
			ndirs++;
		} while( ndirs < GROUPS_MAX && FindNextFile( h, &fd ));
		FindClose( h );
	}
	qsort( dirs, ndirs, FOLDER_LEN, UI_Tests_Compare );

	any = UI_Tests_FolderExists( dirs, ndirs, "any" ) ? "any" : "";

	if( UI_Tests_FolderExists( dirs, ndirs, "menu" ))
	{
		sprintf( label, "menu%s", any[0] ? " + any" : "" );
		UI_Tests_AddGroup( label, "menu", any, 0 );
	}
	if( UI_Tests_FolderExists( dirs, ndirs, "game" ))
	{
		sprintf( label, "game%s", any[0] ? " + any" : "" );
		UI_Tests_AddGroup( label, "game", any, 0 );
	}
	for( i = 0; i < ndirs; i++ )
	{
		const char	*d = dirs + i * FOLDER_LEN;

		if( !stricmp( d, "menu" ) || !stricmp( d, "game" ))
			continue;
		if( !stricmp( d, "any" ) && uiTests.groupCount )	// already inside menu and game
			continue;
		if( !stricmp( d, "prompts" ))
			UI_Tests_AddGroup( "prompts (with you)", d, "", 0 );
		else if( !stricmp( d, "manual" ))
			UI_Tests_AddGroup( "manual (by hand)", d, "", 1 );
		else UI_Tests_AddGroup( d, d, "", 0 );
	}

	// scripts that lie loose in D:\tests (or all of them, when it has no folders yet)
	if( !uiTests.groupCount )
		UI_Tests_AddGroup( "all", "", "", 0 );

	// the one that fits what is running now
	uiTests.groupCur = 0;
	for( i = 0; i < uiTests.groupCount; i++ )
		if( !strnicmp( uiTests.groups[i].label, CL_IsActive() ? "game" : "menu", 4 ))
			uiTests.groupCur = i;

	strcpy( uiTests.groupText, uiTests.groups[uiTests.groupCur].label );
}

// the spinner is drawn like the buttons around it, with the focus border
static void UI_Tests_GroupDraw( void *self )
{
	UI_XboxSpinAsButton(( menuSpinControl_s * )self );
}

static void UI_Tests_Callback( void *self, int event )
{
	menuCommon_s	*item = (menuCommon_s *)self;

	// "watch": the scripts that ask for a pause between their lines (testpace) get it, so a person can follow them
	if( item->id == ID_WATCH )
	{
		if( event == QM_CHANGED )
			CVAR_SET_FLOAT( "test_watch", uiTests.watch.enabled ? 1.0f : 0.0f );
		return;
	}

	// the folder spinner: another list, and "Run all" runs that folder
	if( item->id == ID_GROUP )
	{
		if( event == QM_CHANGED )
		{
			int	n = (int)( uiTests.group.curValue + 0.5f );

			if( n < 0 ) n = 0;
			if( n >= uiTests.groupCount ) n = uiTests.groupCount - 1;
			uiTests.groupCur = n;
			strcpy( uiTests.groupText, uiTests.groups[n].label );
			uiTests.group.generic.name = uiTests.groupText;
			if( uiTests.groups[n].byHand ) uiTests.runAll.generic.flags |= QMF_GRAYED;
			else uiTests.runAll.generic.flags &= ~QMF_GRAYED;
			UI_Tests_Scan();
		}
		return;
	}

	// "log buttons": a line in the log for every button press and the action it has (the log itself is chosen in Cheats: Log to)
	if( item->id == ID_LOGKEYS )
	{
		if( event == QM_CHANGED )
			CVAR_SET_FLOAT( "xbox_logkeys", uiTests.logKeys.enabled ? 1.0f : 0.0f );
		return;
	}

	if( event != QM_ACTIVATED )
		return;

	switch( item->id )
	{
	case ID_LIST:
		if( uiTests.ptr[uiTests.list.curItem] )
		{
			char	cmd[96];

			// without the log nothing can be checked afterwards: say so in the log's absence, but run anyway
			sprintf( cmd, "testrun %s\n", uiTests.name[uiTests.list.curItem] );
			CLIENT_COMMAND( FALSE, cmd );

			// a running game takes the test: close the menu so the game is not paused under it
			if( CL_IsActive( ))
				UI_CloseMenu();
		}
		break;
	case ID_RUNALL:
		{
			char	cmd[96];
			int	g = uiTests.groupCur;

			if( uiTests.groups[g].byHand )
				break;	// one at a time, by hand
			if( uiTests.groups[g].folder[0][0] )
				sprintf( cmd, "testrunall %s %s\n", uiTests.groups[g].folder[0], uiTests.groups[g].folder[1] );
			else strcpy( cmd, "testrunall\n" );
			CLIENT_COMMAND( FALSE, cmd );
			if( CL_IsActive( ))
				UI_CloseMenu();
		}
		break;
	case ID_DONE:
		UI_PopMenu();
		break;
	}
}

static void UI_Tests_Init( void )
{
	const char	*summary;

	memset( &uiTests, 0, sizeof( uiTests_t ));

	uiTests.menu.vidInitFunc = UI_Tests_Init;
	uiTests.menu.testName = "tests";

	uiTests.background.generic.id = ID_BACKGROUND;
	uiTests.background.generic.type = QMTYPE_BITMAP;
	uiTests.background.generic.flags = QMF_INACTIVE;
	uiTests.background.generic.x = 0;
	uiTests.background.generic.y = 0;
	uiTests.background.generic.width = 1024;
	uiTests.background.generic.height = 768;
	uiTests.background.pic = ART_BACKGROUND;

	uiTests.banner.generic.id = ID_BANNER;
	uiTests.banner.generic.type = QMTYPE_BITMAP;
	uiTests.banner.generic.flags = QMF_INACTIVE|QMF_DRAW_ADDITIVE;
	uiTests.banner.generic.x = UI_BANNER_POSX;
	uiTests.banner.generic.y = UI_BANNER_POSY;
	uiTests.banner.generic.width = UI_BANNER_WIDTH;
	uiTests.banner.generic.height = UI_BANNER_HEIGHT;
	uiTests.banner.pic = ART_BANNER;

	uiTests.done.generic.id = ID_DONE;
	uiTests.done.generic.type = QMTYPE_BM_BUTTON;
	uiTests.done.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiTests.done.generic.name = "Done";
	uiTests.done.generic.statusText = "Go back";
	uiTests.done.generic.x = 72;
	uiTests.done.generic.y = 580;
	uiTests.done.generic.callback = UI_Tests_Callback;
	UI_UtilSetupPicButton( &uiTests.done, PC_DONE );

	uiTests.runAll.generic.id = ID_RUNALL;
	uiTests.runAll.generic.type = QMTYPE_BM_BUTTON;
	uiTests.runAll.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_NOTIFY;
	uiTests.runAll.generic.name = "Run all";
	uiTests.runAll.generic.statusText = "Run every test of the folder shown";
	uiTests.runAll.generic.x = 72;
	uiTests.runAll.generic.y = 530;
	uiTests.runAll.generic.callback = UI_Tests_Callback;
	UI_UtilSetupPicButton( &uiTests.runAll, PC_QUICKSTART );

	sprintf( uiTests.hintText, "Run a test (A):" );
	uiTests.hint.generic.id = ID_HINT;
	uiTests.hint.generic.type = QMTYPE_ACTION;
	uiTests.hint.generic.flags = QMF_INACTIVE|QMF_SMALLFONT;
	uiTests.hint.generic.color = uiColorHelp;
	uiTests.hint.generic.name = uiTests.hintText;
	uiTests.hint.generic.x = 560;
	uiTests.hint.generic.y = 225;

	// what the last test said (the engine keeps it in test_summary), and whether the log is on: nothing can be checked without it
	summary = CVAR_GET_STRING( "test_summary" );
	if( summary && summary[0] )
		_snprintf( uiTests.resultText, sizeof( uiTests.resultText ) - 1, "Last: %s", summary );
	else if( CVAR_GET_FLOAT( "xbox_logdev" ) <= 0.0f )
		strcpy( uiTests.resultText, "The log is off: results go nowhere (Cheats: Log to)" );
	else strcpy( uiTests.resultText, "The log is on" );
	uiTests.result.generic.id = ID_RESULT;
	uiTests.result.generic.type = QMTYPE_ACTION;
	uiTests.result.generic.flags = QMF_INACTIVE|QMF_SMALLFONT;
	uiTests.result.generic.color = uiColorHelp;
	uiTests.result.generic.name = uiTests.resultText;
	uiTests.result.generic.x = 72;
	uiTests.result.generic.y = 660;

	uiTests.watch.generic.id = ID_WATCH;
	uiTests.watch.generic.type = QMTYPE_CHECKBOX;
	uiTests.watch.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_NOTIFY|QMF_DROPSHADOW;
	uiTests.watch.generic.x = 72;
	uiTests.watch.generic.y = 330;
	uiTests.watch.generic.name = "Watch the test";
	uiTests.watch.generic.callback = UI_Tests_Callback;
	uiTests.watch.generic.statusText = "On: slow  Off: fast";
	uiTests.watch.enabled = ( CVAR_GET_FLOAT( "test_watch" ) > 0.0f ) ? 1 : 0;

	uiTests.logKeys.generic.id = ID_LOGKEYS;
	uiTests.logKeys.generic.type = QMTYPE_CHECKBOX;
	uiTests.logKeys.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_NOTIFY|QMF_DROPSHADOW;
	uiTests.logKeys.generic.x = 72;
	uiTests.logKeys.generic.y = 380;
	uiTests.logKeys.generic.name = "Log buttons";
	uiTests.logKeys.generic.callback = UI_Tests_Callback;
	uiTests.logKeys.generic.statusText = "Write a line to the log for every button pressed and the action it has (needs the log: Cheats, Log to)";
	uiTests.logKeys.enabled = ( CVAR_GET_FLOAT( "xbox_logkeys" ) > 0.0f ) ? 1 : 0;

	uiTests.list.generic.id = ID_LIST;
	uiTests.list.generic.name = "testlist";	// the tests find the list by this (ui_select)
	uiTests.list.generic.type = QMTYPE_SCROLLLIST;
	uiTests.list.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_SMALLFONT;
	uiTests.list.generic.x = 560;
	uiTests.list.generic.y = 255;
	uiTests.list.generic.width = 440;
	uiTests.list.generic.height = 360;
	uiTests.list.generic.callback = UI_Tests_Callback;
	UI_Tests_ScanGroups();

	uiTests.group.generic.id = ID_GROUP;
	uiTests.group.generic.type = QMTYPE_SPINCONTROL;
	uiTests.group.generic.flags = QMF_CENTER_JUSTIFY|QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW;
	uiTests.group.generic.x = 111;	// the spinner moves itself 39 to the left for its arrow: 72 is where the buttons start (one column)
	uiTests.group.generic.y = 450;
	uiTests.group.generic.width = 380;	// room for the longest name; the drawing (UI_XboxSpinAsButton) sizes the focus border to the text
	uiTests.group.generic.height = 26;
	uiTests.group.generic.name = uiTests.groupText;
	uiTests.group.generic.callback = UI_Tests_Callback;
	uiTests.group.generic.ownerdraw = UI_Tests_GroupDraw;
	uiTests.group.generic.statusText = "Left and right: the tests of another folder";
	uiTests.group.minValue = 0;
	uiTests.group.maxValue = (float)( uiTests.groupCount - 1 );
	uiTests.group.range = 1;
	uiTests.group.curValue = (float)uiTests.groupCur;
	if( uiTests.groups[uiTests.groupCur].byHand ) uiTests.runAll.generic.flags |= QMF_GRAYED;

	UI_Tests_Scan();

	UI_AddItem( &uiTests.menu, (void *)&uiTests.background );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.banner );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.runAll );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.done );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.hint );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.result );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.watch );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.logKeys );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.group );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.list );
}

void UI_Tests_Precache( void )
{
	PIC_Load( ART_BACKGROUND );
	PIC_Load( ART_BANNER );
}

void UI_Tests_Menu( void )
{
	UI_Tests_Precache();
	UI_Tests_Init();

	UI_PushMenu( &uiTests.menu );

#ifdef _XBOX
	UI_SetCursorToItem( &uiTests.menu, &uiTests.list );	// the list has focus, not Done
#endif
}
