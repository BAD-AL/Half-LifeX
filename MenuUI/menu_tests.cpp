/*
Xbox tests menu: only offered when the folder D:\tests exists (xbox_tests cvar). It lists the scripts in that folder; A on one runs it
(the "testrun" command, testfw.c in the engine). The scripts check things and write TEST lines to the log, see
notes/TestPlan.html. While a game is running the menu closes first, so the test sees the game and not a paused menu.
*/

#include "extdll.h"
#include "basemenu.h"
#include "utils.h"
#include "menu_btnsbmp_table.h"

#define ART_BANNER		"gfx/shell/head_cheats"

#define ID_BACKGROUND	0
#define ID_BANNER		1
#define ID_DONE		2
#define ID_LIST		3
#define ID_HINT		4
#define ID_RESULT		5
#define ID_WATCH		6
#define ID_RUNALL		7

#define TESTS_MAX		96
#define TESTS_NAMELEN	48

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
	menuScrollList_s	list;

	char		name[TESTS_MAX][TESTS_NAMELEN];
	const char	*ptr[TESTS_MAX + 1];
	int		count;
	char		resultText[96];
	char		hintText[96];
} uiTests_t;

static uiTests_t	uiTests;

static int UI_Tests_Compare( const void *a, const void *b )
{
	return stricmp(( const char * )a, ( const char * )b );
}

// the *.cfg files of D:\tests, without the extension, in alphabetical order
static void UI_Tests_Scan( void )
{
	WIN32_FIND_DATA	fd;
	HANDLE		h;
	int		i;

	uiTests.count = 0;
	h = FindFirstFile( "D:\\tests\\*.cfg", &fd );
	if( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			int	len = (int)strlen( fd.cFileName ) - 4;	// ".cfg"

			if(( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) || len <= 0 || len >= TESTS_NAMELEN )
				continue;
			memcpy( uiTests.name[uiTests.count], fd.cFileName, len );
			uiTests.name[uiTests.count][len] = 0;
			uiTests.count++;
		} while( uiTests.count < TESTS_MAX && FindNextFile( h, &fd ));
		FindClose( h );
	}

	qsort( uiTests.name, uiTests.count, TESTS_NAMELEN, UI_Tests_Compare );

	for( i = 0; i < uiTests.count; i++ )
		uiTests.ptr[i] = uiTests.name[i];
	uiTests.ptr[uiTests.count] = NULL;
	uiTests.list.itemNames = uiTests.ptr;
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
		CLIENT_COMMAND( FALSE, "testrunall\n" );
		if( CL_IsActive( ))
			UI_CloseMenu();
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
	uiTests.runAll.generic.statusText = "Run what fits here";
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
	uiTests.watch.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_NOTIFY|QMF_ACT_ONRELEASE|QMF_MOUSEONLY|QMF_DROPSHADOW;
	uiTests.watch.generic.x = 72;
	uiTests.watch.generic.y = 330;
	uiTests.watch.generic.name = "Watch the test";
	uiTests.watch.generic.callback = UI_Tests_Callback;
	uiTests.watch.generic.statusText = "On: slow  Off: fast";
	uiTests.watch.enabled = ( CVAR_GET_FLOAT( "test_watch" ) > 0.0f ) ? 1 : 0;

	uiTests.list.generic.id = ID_LIST;
	uiTests.list.generic.type = QMTYPE_SCROLLLIST;
	uiTests.list.generic.flags = QMF_HIGHLIGHTIFFOCUS|QMF_DROPSHADOW|QMF_SMALLFONT;
	uiTests.list.generic.x = 560;
	uiTests.list.generic.y = 255;
	uiTests.list.generic.width = 440;
	uiTests.list.generic.height = 360;
	uiTests.list.generic.callback = UI_Tests_Callback;
	UI_Tests_Scan();

	UI_AddItem( &uiTests.menu, (void *)&uiTests.background );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.banner );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.runAll );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.done );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.hint );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.result );
	UI_AddItem( &uiTests.menu, (void *)&uiTests.watch );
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
