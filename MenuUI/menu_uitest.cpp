/*
Xbox menu test commands: registered only when the folder D:\tests exists (the xbox_tests cvar), see UI_Test_Init in basemenu.cpp.
They work on the screen that is up and go through the same code as a player does (focus, the A button, the callbacks), and write
their results to the test log through the engine (pfnTestLog). Labels are the texts of the items, compared without case.

	ui_press "<label>"				focus the item and press A on it
	ui_focus "<label>"				move the focus to the item
	ui_set "<label>" <value>			slider, spin control, check box (0 / 1) or field (text): set it and call its callback
	ui_expect "<label>" <what> [value] [tol]	what: exists, active, hidden, inactive, grayed, checked, unchecked, value, text
	ui_expect_screen <name>			which screen is up (the name of its banner: "audio" for head_audio; "main" for the main menu)
	ui_dump					the whole screen into the log
	ui_get <what> ...				used by testget: screen, depth, focus, cursor, item <label> <attribute>

Result codes as in Engine/common/testfw.h.
*/

#include "extdll.h"
#include "basemenu.h"
#include "utils.h"
#include ".\common\keydefs.h"
#include <stdarg.h>

#ifdef _XBOX

#define T_PASS		0
#define T_INFO		1
#define T_NO_ITEM		101
#define T_WRONG_VALUE	103
#define T_WRONG_SCREEN	104
#define T_WRONG_STATE	105
#define T_NOT_READY		106
#define T_BAD_ARGS		108

bool UI_IsMainMenu( menuFramework_s *menu );	// menu_main.cpp

static void UI_Test_Report( const char *level, int code, const char *fmt, ... )
{
	char	text[200];
	va_list	args;

	va_start( args, fmt );
	_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	text[sizeof( text ) - 1] = 0;

	if( g_engfuncs.pfnTestLog )
		g_engfuncs.pfnTestLog( level, code, text );
}

// the name of a screen: its banner picture without "head_" (gfx/shell/head_audio -> audio); the main menu has none
static const char *UI_Test_ScreenName( menuFramework_s *menu )
{
	static char	name[32];

	if( !menu ) return "";
	if( menu->testName ) return menu->testName;
	if( UI_IsMainMenu( menu )) return "main";

	for( int i = 0; i < menu->numItems; i++ )
	{
		menuCommon_s *item = (menuCommon_s *)menu->items[i];
		const char *p;

		if( item->type != QMTYPE_BITMAP ) continue;
		p = ((menuBitmap_s *)item )->pic;
		if( !p || !( p = strstr( p, "head_" ))) continue;

		strncpy( name, p + 5, sizeof( name ) - 1 );
		name[sizeof( name ) - 1] = 0;
		return name;
	}
	return "screen";
}

static menuCommon_s *UI_Test_Find( menuFramework_s *menu, const char *label )
{
	for( int i = 0; menu && i < menu->numItems; i++ )
	{
		menuCommon_s *item = (menuCommon_s *)menu->items[i];

		if( item->name && !stricmp( item->name, label ))
			return item;
	}
	return NULL;
}

// all the arguments from n on, as one label ("Game sound volume" without the quotes)
static const char *UI_Test_Label( int from, int to )
{
	static char	label[96];

	label[0] = 0;
	for( int i = from; i <= to; i++ )
	{
		if( i > from ) strncat( label, " ", sizeof( label ) - strlen( label ) - 1 );
		strncat( label, CMD_ARGV( i ), sizeof( label ) - strlen( label ) - 1 );
	}
	return label;
}

static bool UI_Test_HasValue( menuCommon_s *item, float *value )
{
	switch( item->type )
	{
	case QMTYPE_SLIDER: *value = ((menuSlider_s *)item )->curValue; return true;
	case QMTYPE_SPINCONTROL: *value = ((menuSpinControl_s *)item )->curValue; return true;
	case QMTYPE_CHECKBOX: *value = (float)((menuCheckBox_s *)item )->enabled; return true;
	case QMTYPE_SCROLLLIST: *value = (float)((menuScrollList_s *)item )->curItem; return true;
	}
	return false;
}

static const char *UI_Test_Text( menuCommon_s *item )
{
	if( item->type == QMTYPE_FIELD ) return ((menuField_s *)item )->buffer;
	if( item->type == QMTYPE_SCROLLLIST )
	{
		menuScrollList_s *sl = (menuScrollList_s *)item;

		if( sl->itemNames && sl->curItem >= 0 && sl->curItem < sl->numItems && sl->itemNames[sl->curItem] )
			return sl->itemNames[sl->curItem];
		return "";
	}
	return item->name ? item->name : "";
}

static bool UI_Test_Active( menuCommon_s *item )
{
	return !( item->flags & ( QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED ));
}

static menuFramework_s *UI_Test_Menu( const char *who )
{
	if( !uiStatic.initialized || !uiStatic.visible || !uiStatic.menuActive )
	{
		UI_Test_Report( "FAIL", T_NOT_READY, "%s: no menu is up", who );
		return NULL;
	}
	return uiStatic.menuActive;
}

static menuCommon_s *UI_Test_Item( menuFramework_s *menu, const char *who, const char *label )
{
	menuCommon_s *item = UI_Test_Find( menu, label );

	if( !item )
		UI_Test_Report( "FAIL", T_NO_ITEM, "%s: no item \"%s\" on the %s screen", who, label, UI_Test_ScreenName( menu ));
	return item;
}

static void UI_Test_Focus( menuFramework_s *menu, menuCommon_s *item )
{
	UI_SetCursorToItem( menu, item );
}

static void UI_Test_Press_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_press" );
	menuCommon_s	*item;
	const char	*label = UI_Test_Label( 1, CMD_ARGC() - 1 );

	if( !menu ) return;
	if( CMD_ARGC() < 2 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_press \"<label>\"" );
		return;
	}
	if(( item = UI_Test_Item( menu, "ui_press", label )) == NULL ) return;

	if( !UI_Test_Active( item ))
	{
		UI_Test_Report( "FAIL", T_WRONG_STATE, "ui_press: \"%s\" is %s", label, ( item->flags & QMF_HIDDEN ) ? "hidden" : ( item->flags & QMF_INACTIVE ) ? "inactive" : "grayed" );
		return;
	}

	UI_Test_Focus( menu, item );
	UI_Test_ResetKeys();
	UI_KeyEvent( K_XBOX_A, 1 );
	UI_KeyEvent( K_XBOX_A, 0 );
}

// a row of a list begins with a text: the colour codes (^6 ... ^7) are not counted, case does not matter
static bool UI_Test_RowStarts( const char *row, const char *start )
{
	int	n = (int)strlen( start );

	while( *row )
	{
		if( row[0] == '^' && row[1] >= '0' && row[1] <= '9' )
		{
			row += 2;
			continue;
		}
		break;
	}
	return !strnicmp( row, start, n );
}

// the row of a list that begins with a text, or -1
static int UI_Test_FindRow( menuScrollList_s *sl, const char *start )
{
	for( int i = 0; sl->itemNames && i < sl->numItems; i++ )
		if( sl->itemNames[i] && UI_Test_RowStarts( sl->itemNames[i], start ))
			return i;
	return -1;
}

// ui_select <list> "<start of a row>": the row becomes the current one of that list (the lists have a one-word name: keylist, testlist)
static void UI_Test_Select_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_select" );
	menuCommon_s	*item;
	menuScrollList_s	*sl;
	const char	*start = UI_Test_Label( 2, CMD_ARGC() - 1 );
	int		row;

	if( !menu ) return;
	if( CMD_ARGC() < 3 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_select <list> \"<start of a row>\"" );
		return;
	}
	if(( item = UI_Test_Item( menu, "ui_select", CMD_ARGV( 1 ))) == NULL ) return;
	if( item->type != QMTYPE_SCROLLLIST )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "ui_select: \"%s\" is not a list", CMD_ARGV( 1 ));
		return;
	}
	sl = (menuScrollList_s *)item;
	row = UI_Test_FindRow( sl, start );
	if( row < 0 )
	{
		UI_Test_Report( "FAIL", T_NO_ITEM, "ui_select: no row \"%s\" in %s", start, CMD_ARGV( 1 ));
		return;
	}
	sl->curItem = row;
	if( sl->curItem < sl->topItem ) sl->topItem = sl->curItem;
	if( sl->numRows > 0 && sl->curItem >= sl->topItem + sl->numRows ) sl->topItem = sl->curItem - sl->numRows + 1;
	UI_Test_Report( "PASS", T_PASS, "%s: row %d is \"%s\"", CMD_ARGV( 1 ), row, start );
}

static void UI_Test_KeyReset_f( void )
{
	UI_Test_ResetKeys();
}

static void UI_Test_FocusCmd_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_focus" );
	menuCommon_s	*item;
	const char	*label = UI_Test_Label( 1, CMD_ARGC() - 1 );

	if( !menu ) return;
	if( CMD_ARGC() < 2 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_focus \"<label>\"" );
		return;
	}
	if(( item = UI_Test_Item( menu, "ui_focus", label )) == NULL ) return;
	if( !UI_Test_Active( item ))
	{
		UI_Test_Report( "FAIL", T_WRONG_STATE, "ui_focus: \"%s\" cannot take the focus now", label );
		return;
	}
	UI_Test_Focus( menu, item );
}

// sets the control the way a drag or a key would, then tells its screen (QM_CHANGED), as the real controls do
static void UI_Test_Set_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_set" );
	menuCommon_s	*item;
	float		v;

	if( !menu ) return;
	if( CMD_ARGC() < 3 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_set \"<label>\" <value>" );
		return;
	}
	if(( item = UI_Test_Item( menu, "ui_set", CMD_ARGV( 1 ))) == NULL ) return;
	if( !UI_Test_Active( item ))
	{
		UI_Test_Report( "FAIL", T_WRONG_STATE, "ui_set: \"%s\" is not active", CMD_ARGV( 1 ));
		return;
	}

	v = (float)atof( CMD_ARGV( 2 ));
	switch( item->type )
	{
	case QMTYPE_SLIDER:
		{
			menuSlider_s *s = (menuSlider_s *)item;

			if( v < s->minValue ) v = s->minValue;
			if( v > s->maxValue ) v = s->maxValue;
			s->curValue = v;
		}
		break;
	case QMTYPE_SPINCONTROL:
		{
			menuSpinControl_s *s = (menuSpinControl_s *)item;

			if( v < s->minValue ) v = s->minValue;
			if( v > s->maxValue ) v = s->maxValue;
			s->curValue = v;
		}
		break;
	case QMTYPE_CHECKBOX:
		((menuCheckBox_s *)item )->enabled = ( v != 0.0f ) ? 1 : 0;
		break;
	case QMTYPE_FIELD:
		{
			menuField_s *f = (menuField_s *)item;

			strncpy( f->buffer, CMD_ARGV( 2 ), sizeof( f->buffer ) - 1 );
			f->buffer[sizeof( f->buffer ) - 1] = 0;
			f->cursor = (int)strlen( f->buffer );
		}
		break;
	default:
		UI_Test_Report( "FAIL", T_WRONG_STATE, "ui_set: \"%s\" is not a slider, spin control, check box or field", CMD_ARGV( 1 ));
		return;
	}
	if( item->callback ) item->callback( item, QM_CHANGED );
}

static void UI_Test_Expect_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_expect" );
	menuCommon_s	*item;
	const char	*label = CMD_ARGV( 1 ), *what = CMD_ARGV( 2 );
	float		v, want, tol = 0.001f;

	if( !menu ) return;
	if( CMD_ARGC() < 2 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_expect \"<label>\" <what> [value] [tol]" );
		return;
	}
	if( !what[0] ) what = "exists";

	item = UI_Test_Find( menu, label );
	if( !stricmp( what, "exists" ))
	{
		if( item ) UI_Test_Report( "PASS", T_PASS, "\"%s\" is on the %s screen", label, UI_Test_ScreenName( menu ));
		else UI_Test_Report( "FAIL", T_NO_ITEM, "no item \"%s\" on the %s screen", label, UI_Test_ScreenName( menu ));
		return;
	}
	if( !item )
	{
		UI_Test_Report( "FAIL", T_NO_ITEM, "no item \"%s\" on the %s screen", label, UI_Test_ScreenName( menu ));
		return;
	}

	if( !stricmp( what, "active" ) || !stricmp( what, "hidden" ) || !stricmp( what, "inactive" ) || !stricmp( what, "grayed" ))
	{
		// the optional value: 1 (the default) is "yes it is", 0 is "no it is not"
		bool state, expected = ( CMD_ARGC() > 3 ) ? ( atoi( CMD_ARGV( 3 )) != 0 ) : true;

		if( !stricmp( what, "active" )) state = UI_Test_Active( item );
		else if( !stricmp( what, "hidden" )) state = ( item->flags & QMF_HIDDEN ) != 0;
		else if( !stricmp( what, "inactive" )) state = ( item->flags & QMF_INACTIVE ) != 0;
		else state = ( item->flags & QMF_GRAYED ) != 0;

		if( state == expected ) UI_Test_Report( "PASS", T_PASS, "\"%s\" %s = %d", label, what, (int)expected );
		else UI_Test_Report( "FAIL", T_WRONG_STATE, "\"%s\" %s is %d, wanted %d", label, what, (int)state, (int)expected );
		return;
	}
	if( !stricmp( what, "checked" ) || !stricmp( what, "unchecked" ))
	{
		bool want_on = !stricmp( what, "checked" );

		if( item->type != QMTYPE_CHECKBOX )
			UI_Test_Report( "FAIL", T_WRONG_STATE, "\"%s\" is not a check box", label );
		else if(( ((menuCheckBox_s *)item )->enabled != 0 ) == want_on ) UI_Test_Report( "PASS", T_PASS, "\"%s\" is %s", label, what );
		else UI_Test_Report( "FAIL", T_WRONG_VALUE, "\"%s\" is not %s", label, what );
		return;
	}
	if( !stricmp( what, "value" ))
	{
		if( CMD_ARGC() < 4 )
		{
			UI_Test_Report( "FAIL", T_BAD_ARGS, "ui_expect \"%s\" value needs the value", label );
			return;
		}
		if( !UI_Test_HasValue( item, &v ))
		{
			UI_Test_Report( "FAIL", T_WRONG_STATE, "\"%s\" has no number", label );
			return;
		}
		want = (float)atof( CMD_ARGV( 3 ));
		if( CMD_ARGC() > 4 ) tol = (float)atof( CMD_ARGV( 4 ));
		if( fabs( v - want ) <= tol ) UI_Test_Report( "PASS", T_PASS, "\"%s\" value = %g (got %g)", label, want, v );
		else UI_Test_Report( "FAIL", T_WRONG_VALUE, "\"%s\" value expected %g, got %g", label, want, v );
		return;
	}
	if( !stricmp( what, "text" ))
	{
		const char *got = UI_Test_Text( item ), *w = CMD_ARGV( 3 );

		if( !strcmp( got, w )) UI_Test_Report( "PASS", T_PASS, "\"%s\" text = %s", label, w );
		else UI_Test_Report( "FAIL", T_WRONG_VALUE, "\"%s\" text expected %s, got %s", label, w, got );
		return;
	}
	UI_Test_Report( "FAIL", T_BAD_ARGS, "ui_expect: %s is not exists, active, hidden, inactive, grayed, checked, unchecked, value or text", what );
}

static void UI_Test_ExpectScreen_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_expect_screen" );
	const char	*got;

	if( !menu ) return;
	if( CMD_ARGC() < 2 )
	{
		UI_Test_Report( "FAIL", T_BAD_ARGS, "usage: ui_expect_screen <name>" );
		return;
	}
	got = UI_Test_ScreenName( menu );
	if( !stricmp( got, CMD_ARGV( 1 ))) UI_Test_Report( "PASS", T_PASS, "the %s screen is up", got );
	else UI_Test_Report( "FAIL", T_WRONG_SCREEN, "the %s screen is up (depth %d), wanted %s", got, uiStatic.menuDepth, CMD_ARGV( 1 ));
}

static void UI_Test_Dump_f( void )
{
	menuFramework_s	*menu = UI_Test_Menu( "ui_dump" );

	if( !menu ) return;
	UI_Test_Report( "INFO", T_INFO, "screen %s, depth %d, %d items, focus %d", UI_Test_ScreenName( menu ), uiStatic.menuDepth, menu->numItems, menu->cursor );

	for( int i = 0; i < menu->numItems && i < 40; i++ )
	{
		menuCommon_s	*item = (menuCommon_s *)menu->items[i];
		float		v;
		char		extra[48] = "";

		if( !item->name || !item->name[0] ) continue;	// pictures and the like
		if( UI_Test_HasValue( item, &v )) _snprintf( extra, sizeof( extra ) - 1, " value=%g", v );
		UI_Test_Report( "INFO", T_INFO, "item %d \"%s\" type %d%s%s%s%s%s", i, item->name, (int)item->type, extra,
			( item->flags & QMF_HIDDEN ) ? " hidden" : "", ( item->flags & QMF_INACTIVE ) ? " inactive" : "",
			( item->flags & QMF_GRAYED ) ? " grayed" : "", ( i == menu->cursor ) ? " FOCUS" : "" );
	}
}

// ui_get: what testget asks for. The answer goes in the cvars test_val / test_str, and test_ui says which one is valid:
// "num", "str", "noitem" or "nomenu" (the engine reads it back, Engine/common/testfw.c)
static void UI_Test_Answer( const char *kind )
{
	CVAR_SET_STRING( "test_ui", kind );
}

static void UI_Test_Get_f( void )
{
	menuFramework_s	*menu = uiStatic.menuActive;
	const char	*what = CMD_ARGV( 1 );

	if( !uiStatic.initialized || !uiStatic.visible || !menu )
	{
		UI_Test_Answer( "nomenu" );
		return;
	}

	if( !stricmp( what, "screen" ))
	{
		CVAR_SET_STRING( "test_str", UI_Test_ScreenName( menu ));
		UI_Test_Answer( "str" );
	}
	else if( !stricmp( what, "depth" ))
	{
		CVAR_SET_FLOAT( "test_val", (float)uiStatic.menuDepth );
		UI_Test_Answer( "num" );
	}
	else if( !stricmp( what, "cursor" ))
	{
		CVAR_SET_FLOAT( "test_val", (float)menu->cursor );
		UI_Test_Answer( "num" );
	}
	else if( !stricmp( what, "focus" ))
	{
		menuCommon_s *item = (menuCommon_s *)UI_ItemAtCursor( menu );

		CVAR_SET_STRING( "test_str", ( item && item->name ) ? item->name : "" );
		UI_Test_Answer( "str" );
	}
	else if( !stricmp( what, "has" ) && CMD_ARGC() >= 4 )
	{
		// has <list> <start of a row>: 1 when the list has such a row, else 0 (a check that a row is there, or is not)
		menuCommon_s *item = UI_Test_Find( menu, CMD_ARGV( 2 ));

		if( !item || item->type != QMTYPE_SCROLLLIST )
		{
			UI_Test_Answer( "noitem" );
			return;
		}
		CVAR_SET_FLOAT( "test_val", UI_Test_FindRow(( menuScrollList_s * )item, UI_Test_Label( 3, CMD_ARGC() - 1 )) >= 0 ? 1.0f : 0.0f );
		UI_Test_Answer( "num" );
	}
	else if( !stricmp( what, "item" ) && CMD_ARGC() >= 4 )
	{
		// item <label words> <attribute>
		const char	*attr = CMD_ARGV( CMD_ARGC() - 1 );
		menuCommon_s	*item = UI_Test_Find( menu, UI_Test_Label( 2, CMD_ARGC() - 2 ));
		float		v;

		if( !stricmp( attr, "exists" ))
		{
			CVAR_SET_FLOAT( "test_val", item ? 1.0f : 0.0f );
			UI_Test_Answer( "num" );
			return;
		}
		if( !item )
		{
			UI_Test_Answer( "noitem" );
			return;
		}
		if( !stricmp( attr, "hidden" ) || !stricmp( attr, "inactive" ) || !stricmp( attr, "grayed" ) || !stricmp( attr, "active" ))
		{
			unsigned int f = !stricmp( attr, "hidden" ) ? QMF_HIDDEN : !stricmp( attr, "inactive" ) ? QMF_INACTIVE : QMF_GRAYED;

			if( !stricmp( attr, "active" )) CVAR_SET_FLOAT( "test_val", UI_Test_Active( item ) ? 1.0f : 0.0f );
			else CVAR_SET_FLOAT( "test_val", ( item->flags & f ) ? 1.0f : 0.0f );
			UI_Test_Answer( "num" );
		}
		else if( !stricmp( attr, "value" ) && UI_Test_HasValue( item, &v ))
		{
			CVAR_SET_FLOAT( "test_val", v );
			UI_Test_Answer( "num" );
		}
		else if( !stricmp( attr, "text" ))
		{
			CVAR_SET_STRING( "test_str", UI_Test_Text( item ));
			UI_Test_Answer( "str" );
		}
		else UI_Test_Answer( "badargs" );
	}
	else UI_Test_Answer( "badargs" );
}

void UI_Test_Init( void )
{
	if( CVAR_GET_FLOAT( "xbox_tests" ) <= 0.0f )
		return;

	Cmd_AddCommand( "ui_press", UI_Test_Press_f );
	Cmd_AddCommand( "ui_focus", UI_Test_FocusCmd_f );
	Cmd_AddCommand( "ui_set", UI_Test_Set_f );
	Cmd_AddCommand( "ui_expect", UI_Test_Expect_f );
	Cmd_AddCommand( "ui_expect_screen", UI_Test_ExpectScreen_f );
	Cmd_AddCommand( "ui_dump", UI_Test_Dump_f );
	Cmd_AddCommand( "ui_select", UI_Test_Select_f );
	Cmd_AddCommand( "ui_get", UI_Test_Get_f );
	Cmd_AddCommand( "ui_keyreset", UI_Test_KeyReset_f );

	// screens that have no command yet
	Cmd_AddCommand( "menu_cheats", UI_Cheats_Menu );
	Cmd_AddCommand( "menu_tests", UI_Tests_Menu );
}

#endif // _XBOX
