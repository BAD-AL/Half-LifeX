/*
testfw.c - the test framework (Xbox)

A script in D:\tests (started from the Tests menu, or by "testrun <name>") is an ordinary command script. These
commands add what a script needs to check things and to say what it found:

	testbegin <name> / testend / testabort [why]	the bracket of a test
	testneeds menu | game [name|any] | device keyboard|mouse
	testsave <cvar> ...				cvars put back by testend
	testlimit <ms>					watchdog for the whole test
	testlog <PASS|FAIL|SKIP|INFO> <code> "<text>"	one line in the log
	testget <name> [args]				read a value (see Test_Get) into test_val, test_x/y/z, test_str
	testexpect <name> [op] <value> [tolerance]	compare a getter or a cvar
	testwait <ms> / testwaitfor <name> [op] <value> <timeout ms>
	testrun <name>					run D:\tests\<name>.cfg

Everything is registered only when the folder D:\tests exists, so a normal start pays nothing. The log lines:

	TEST <name> BEGIN
	TEST <name> step=<n> <PASS|FAIL|SKIP|INFO> code=<n> "<text>"
	TEST <name> END pass=<n> fail=<n> skip=<n> ms=<n>

The log is flushed at once for lines with "TEST " in them (sys_xbox.c). tools/check_test_log.js reads them.
*/

#include "common.h"
#include "testfw.h"
#include "pe_loader.h"
#include "mathlib.h"
#include <math.h>
#include <stdlib.h>
#include <stdarg.h>

#ifdef _XBOX

#define TEST_MAXSAVED	24
#define TEST_DEFAULT_LIMIT	300000	// ms: a test that has not ended by then is stopped
#define TEST_MAXFILE	32768

#define WAIT_NONE		0
#define WAIT_TIME		1
#define WAIT_COND		2

static struct
{
	qboolean	active;			// between testbegin and testend
	char		name[48];
	int		step;
	int		pass, fail, skip, info;
	int		firstFail;
	double		start;
	double		limit;			// seconds
	int		serial;

	int		waitKind;
	double		waitUntil;		// WAIT_TIME: when; WAIT_COND: the deadline
	char		waitSpec[96];
	char		waitOp[4];
	char		waitValue[64];
	float		waitTol;

	char		savedName[TEST_MAXSAVED][40];
	char		savedValue[TEST_MAXSAVED][64];
	int		numSaved;
	int		pace;			// ms before every line (testpace), 0 for none
	char		say[96];			// testsay: what the person at the console is asked to do, shown under the banner

	qboolean	snapPending;		// testsnap asked for a picture, the frame has not been read yet
	double		snapDeadline;

	double		endAt;			// when the last test ended, and what it said (shown for a while)
	char		endText[96];
	qboolean	endFail;

	int		frames;			// frame rate over the last second
	double		fpsStart;
	float		fps;
} t;

// run all (testrunall): the scripts that fit the state, one after the other
#define RUNALL_MAX	64
static struct
{
	qboolean	active;
	int		count, next, step;
	int		pass, fail, skip;		// tests, not steps
	char		name[RUNALL_MAX][48];
	char		cur[48];			// the one that was started, until it has ended
	int		serialBefore;
	qboolean	began;
	double		startedAt, nextAt, start;
	char		failed[96];			// names of the failed ones, for the banner
} ra;

static qboolean	s_on;		// Test_Init has run: the folder D:\tests exists
static convar_t	*test_val, *test_x, *test_y, *test_z, *test_str, *test_msg, *test_result, *test_name, *test_step;
static convar_t	*test_summary, *test_serial;

/*
================
helpers
================
*/
// text that goes into a log line or a cvar: no quote, semicolon or line break, so it can't split a command or a line
static void Test_Clean( char *s )
{
	for( ; *s; s++ )
	{
		if( *s == '"' ) *s = '\'';
		else if( *s == ';' || *s == '\n' || *s == '\r' || *s == '\t' ) *s = ' ';
	}
}

static qboolean Test_IsNumber( const char *s )
{
	char	*end;

	if( !s || !s[0] ) return false;
	strtod( s, &end );
	return *end == 0 && end != s;
}

static const char *Test_Name( void )
{
	return t.active ? t.name : "(none)";
}

static void Test_FormatVal( const testval_t *o, char *out, int size )
{
	if( o->isStr ) Q_snprintf( out, size, "%s", o->s );
	else if( o->isVec ) Q_snprintf( out, size, "%g %g %g", o->x, o->y, o->z );
	else Q_snprintf( out, size, "%g", o->v );
}

// one line in the log, counted for the END line
static void Test_Log( const char *level, int code, const char *fmt, ... )
{
	char	text[256];
	va_list	args;

	va_start( args, fmt );
	Q_vsnprintf( text, sizeof( text ), fmt, args );
	va_end( args );
	Test_Clean( text );

	t.step++;
	if( !Q_strcmp( level, "PASS" )) t.pass++;
	else if( !Q_strcmp( level, "FAIL" ))
	{
		t.fail++;
		if( !t.firstFail ) t.firstFail = code;
	}
	else if( !Q_strcmp( level, "SKIP" )) t.skip++;
	else t.info++;

	Con_Printf( "TEST %s step=%d %s code=%d \"%s\"\n", Test_Name(), t.step, level, code, text );
	Cvar_Set( "test_msg", text );
	Cvar_SetValue( "test_result", (float)code );
	Cvar_SetValue( "test_step", (float)t.step );
}

static void Test_ReleaseAll( void );

static void Test_Finish( void )
{
	char	summary[96];
	int	i;

	if( !t.active ) return;

	t.waitKind = WAIT_NONE;
	Test_ReleaseAll();
	for( i = 0; i < t.numSaved; i++ )
		Cvar_Set( t.savedName[i], t.savedValue[i] );
	t.numSaved = 0;

	Key_RestoreBindings();
	Host_SettingsLocked = false;

	Con_Printf( "TEST %s END pass=%d fail=%d skip=%d ms=%d\n", t.name, t.pass, t.fail, t.skip, (int)(( Sys_DoubleTime() - t.start ) * 1000.0 ));

	Q_snprintf( summary, sizeof( summary ), "%s: %d pass, %d fail, %d skip", t.name, t.pass, t.fail, t.skip );
	Cvar_Set( "test_summary", summary );
	Cvar_SetValue( "test_result", (float)t.firstFail );
	Cvar_SetValue( "test_serial", (float)++t.serial );
	t.active = false;
	t.endAt = Sys_DoubleTime();
	Q_strncpy( t.endText, summary, sizeof( t.endText ));
	t.endFail = t.fail > 0 || t.firstFail > 0;
}

// stop the test now: what is left of the script is dropped
static void Test_Abort( const char *level, int code, const char *what )
{
	Test_Log( level, code, "%s", what );
	Cbuf_Clear();
	Test_Finish();
}

/*
================
getters

testget <name> [args]: the engine ones are here; the game and the client have theirs (SV_TestGet, CL_TestGet).
	map, game, mapready, paused, menuup		level and game state
	origin, velocity, speed, health, armor, flags	the player
	onground, ducking
	time, freemem, minmem, fps			the machine
	key <name>, bind <name>				input state
	cvar <name>					any cvar
================
*/
static qboolean Test_UiGet( const char *name, int argc, const char **argv, testval_t *o );

static qboolean Test_EngineGet( const char *name, int argc, const char **argv, testval_t *o )
{
	if( !Q_stricmp( name, "time" ))
	{
		o->v = (float)Sys_DoubleTime();
		return true;
	}
	if( !Q_stricmp( name, "game" ))
	{
		o->isStr = true;
		Q_strncpy( o->s, GI->gamefolder, sizeof( o->s ));
		return true;
	}
	if( !Q_stricmp( name, "freemem" ))
	{
		MEMORYSTATUS	st;

		st.dwLength = sizeof( st );
		GlobalMemoryStatus( &st );
		o->v = (float)( st.dwAvailPhys / 1024 );
		return true;
	}
	if( !Q_stricmp( name, "minmem" ))
	{
		o->v = (float)Sys_MemMinKB();
		return true;
	}
	if( !Q_stricmp( name, "fps" ))
	{
		o->v = t.fps;
		return true;
	}
	if( !Q_stricmp( name, "savefile" ))
	{
		// testexpect "savefile <name>" 1: the saved game save\<name>.sav exists
		if( argc < 2 )
			o->err = TEST_E_BAD_ARGS;
		else
			o->v = FS_FileExists( va( "save\\%s.sav", argv[1] ), true ) ? 1.0f : 0.0f;
		return true;
	}
	if( !Q_stricmp( name, "pecheck" ))
	{
		// testexpect "pecheck <table|interlocked|findstruct|find|files>" 1: the loader's replacement functions
		if( argc < 2 )
			o->err = TEST_E_BAD_ARGS;
		else
			o->v = (float)PE_SelfCheck( argv[1] );
		return true;
	}
	if( !Q_stricmp( name, "key" ) || !Q_stricmp( name, "bind" ))
	{
		int	k = ( argc > 1 ) ? Key_StringToKeynum( argv[1] ) : -1;

		if( k < 0 )
		{
			o->err = TEST_E_BAD_ARGS;
			return true;
		}
		if( !Q_stricmp( name, "key" ))
		{
			o->v = Key_IsDown( k ) ? 1.0f : 0.0f;
		}
		else
		{
			const char *b = Key_GetBinding( k );

			o->isStr = true;
			Q_strncpy( o->s, b ? b : "", sizeof( o->s ));
		}
		return true;
	}
	if( !Q_stricmp( name, "cvar" ))
	{
		const char *s;

		if( argc < 2 || !Cvar_Exists( argv[1] ))
		{
			o->err = TEST_E_BAD_ARGS;
			return true;
		}
		s = Cvar_VariableString( argv[1] );
		if( Test_IsNumber( s )) o->v = Q_atof( s );
		else
		{
			o->isStr = true;
			Q_strncpy( o->s, s, sizeof( o->s ));
		}
		return true;
	}
	return false;
}

// the menu's getters (screen, depth, focus, cursor, item <label> <attribute>, has <list> <start of a row>): the "ui_get" command of the menu DLL answers in
// test_val / test_str and says which in test_ui
static qboolean Test_UiGet( const char *name, int argc, const char **argv, testval_t *o )
{
	char	cmd[200];
	const char *kind;
	int	i;

	if( Q_stricmp( name, "screen" ) && Q_stricmp( name, "depth" ) && Q_stricmp( name, "focus" )
	&& Q_stricmp( name, "cursor" ) && Q_stricmp( name, "item" ) && Q_stricmp( name, "has" ))
		return false;
	if( !Cmd_Exists( "ui_get" ))
	{
		o->err = TEST_E_NOT_READY;
		return true;
	}

	Q_strncpy( cmd, "ui_get", sizeof( cmd ));
	for( i = 0; i < argc; i++ )
	{
		Q_strncat( cmd, " ", sizeof( cmd ));
		Q_strncat( cmd, argv[i], sizeof( cmd ));
	}
	Cvar_Set( "test_ui", "" );
	Cmd_ExecuteString( cmd );
	kind = Cvar_VariableString( "test_ui" );

	if( !Q_strcmp( kind, "num" )) o->v = Cvar_VariableValue( "test_val" );
	else if( !Q_strcmp( kind, "str" ))
	{
		o->isStr = true;
		Q_strncpy( o->s, Cvar_VariableString( "test_str" ), sizeof( o->s ));
	}
	else if( !Q_strcmp( kind, "noitem" )) o->err = TEST_E_NO_ITEM;
	else if( !Q_strcmp( kind, "badargs" )) o->err = TEST_E_BAD_ARGS;
	else o->err = TEST_E_NOT_READY;	// "nomenu", or no answer
	return true;
}

// fills the result cvars; returns false when the name is not a getter
static qboolean Test_Get( const char *name, int argc, const char **argv, testval_t *o )
{
	char	text[128];

	memset( o, 0, sizeof( *o ));

	if( !SV_TestGet( name, argc, argv, o ) && !CL_TestGet( name, argc, argv, o ) && !Test_EngineGet( name, argc, argv, o )
	&& !Test_UiGet( name, argc, argv, o ))
		return false;

	if( o->err ) return true;

	if( o->isVec )
	{
		o->v = o->x;
		Cvar_SetValue( "test_x", o->x );
		Cvar_SetValue( "test_y", o->y );
		Cvar_SetValue( "test_z", o->z );
	}
	if( o->isStr )
	{
		Q_strncpy( text, o->s, sizeof( text ));
		Test_Clean( text );
		Cvar_Set( "test_str", text );
	}
	else Cvar_SetValue( "test_val", o->v );
	return true;
}

// "angles.x", "key w": a getter name (and arguments), maybe with a vector component. Returns the component, or -1.
static int Test_SplitSpec( const char *spec, char *buf, int bufsize, const char **argv, int *argc )
{
	char	*p, *dot;
	int	comp = -1;

	Q_strncpy( buf, spec, bufsize );
	*argc = 0;
	for( p = buf; *p && *argc < 8; )
	{
		while( *p == ' ' ) p++;
		if( !*p ) break;
		argv[( *argc )++] = p;
		while( *p && *p != ' ' ) p++;
		if( *p ) *p++ = 0;
	}

	if( *argc > 0 )
	{
		dot = Q_strrchr( argv[0], '.' );
		if( dot && dot[1] >= 'x' && dot[1] <= 'z' && !dot[2] )
		{
			comp = dot[1] - 'x';
			*dot = 0;
		}
	}
	return comp;
}

// a getter or a cvar, as one number or string. Returns 1 when it has a value, 0 when the name is unknown, -1 when it is
// known but not available now (no game running)
static int Test_Value( const char *spec, testval_t *o, int *err )
{
	char		buf[160];
	const char	*argv[8];
	int		argc, comp;

	comp = Test_SplitSpec( spec, buf, sizeof( buf ), argv, &argc );
	*err = 0;
	if( argc < 1 ) return 0;

	if( Test_Get( argv[0], argc, argv, o ))
	{
		if( o->err )
		{
			*err = o->err;
			return -1;
		}
		if( comp >= 0 )
		{
			if( !o->isVec )
			{
				*err = TEST_E_BAD_ARGS;
				return -1;
			}
			o->v = ( comp == 0 ) ? o->x : ( comp == 1 ) ? o->y : o->z;
			o->isVec = false;
		}
		return 1;
	}

	if( Cvar_Exists( argv[0] ))
	{
		const char *s = Cvar_VariableString( argv[0] );

		memset( o, 0, sizeof( *o ));
		if( Test_IsNumber( s )) o->v = Q_atof( s );
		else
		{
			o->isStr = true;
			Q_strncpy( o->s, s, sizeof( o->s ));
		}
		return 1;
	}
	return 0;
}

static qboolean Test_IsOp( const char *s )
{
	return !Q_strcmp( s, "=" ) || !Q_strcmp( s, "==" ) || !Q_strcmp( s, "!=" ) || !Q_strcmp( s, "<" ) || !Q_strcmp( s, ">" ) ||
		!Q_strcmp( s, "<=" ) || !Q_strcmp( s, ">=" ) || !Q_strcmp( s, "&" ) || !Q_strcmp( s, "!&" );
}

static qboolean Test_Compare( const testval_t *o, const char *op, const char *want, float tol )
{
	if( o->isStr || !Test_IsNumber( want ))
	{
		const char *got = o->isStr ? o->s : "";
		char	num[32];

		if( !o->isStr )
		{
			Q_snprintf( num, sizeof( num ), "%g", o->v );
			got = num;
		}
		if( !Q_strcmp( op, "!=" )) return Q_stricmp( got, want ) != 0;
		return Q_stricmp( got, want ) == 0;
	}
	else
	{
		float	w = Q_atof( want ), g = o->v;

		if( !Q_strcmp( op, "<" )) return g < w;
		if( !Q_strcmp( op, ">" )) return g > w;
		if( !Q_strcmp( op, "<=" )) return g <= w;
		if( !Q_strcmp( op, ">=" )) return g >= w;
		if( !Q_strcmp( op, "&" )) return (( (int)g & (int)w ) == (int)w );
		if( !Q_strcmp( op, "!&" )) return (( (int)g & (int)w ) == 0 );	// none of these bits
		if( !Q_strcmp( op, "!=" )) return fabs( g - w ) > tol;
		return fabs( g - w ) <= tol;
	}
}

/*
================
commands
================
*/
static void Test_Begin_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( "usage: testbegin <name>\n" );
		return;
	}
	if( t.active )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testbegin %s while %s is running: ended it", Cmd_Argv( 1 ), t.name );
		Test_Finish();
	}

	memset( &t.name, 0, sizeof( t.name ));
	Q_strncpy( t.name, Cmd_Argv( 1 ), sizeof( t.name ));
	Test_Clean( t.name );
	t.step = t.pass = t.fail = t.skip = t.info = t.firstFail = 0;
	t.numSaved = 0;
	t.pace = 0;
	t.say[0] = 0;
	t.snapPending = false;
	t.waitKind = WAIT_NONE;
	t.start = Sys_DoubleTime();
	t.limit = TEST_DEFAULT_LIMIT / 1000.0;
	t.active = true;
	Host_SettingsLocked = true;	// the user's settings files are not touched while a test changes cvars
	Key_SnapshotBindings();	// ... nor the bindings: they come back at the end

	Cvar_Set( "test_name", t.name );
	Con_Printf( "TEST %s BEGIN\n", t.name );
}

// testend [home]: with "home", a test that did not fail goes back to the main menu (a failed one stays where it stopped, to look at)
static void Test_End_f( void )
{
	qboolean	home = Cmd_Argc() > 1 && !Q_stricmp( Cmd_Argv( 1 ), "home" );
	qboolean	failed = t.fail > 0 || t.firstFail > 0;

	Test_Finish();
	if( home && !failed && Cmd_Exists( "menu_main" ))
		Cbuf_InsertText( "menu_main\n" );
}

static void Test_AbortCmd_f( void )
{
	Test_Abort( "FAIL", TEST_ABORTED, Cmd_Argc() > 1 ? Cmd_Argv( 1 ) : "aborted" );
}

static void Test_Limit_f( void )
{
	if( Cmd_Argc() < 2 || Q_atof( Cmd_Argv( 1 )) <= 0.0f )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testlimit <ms>" );
		return;
	}
	t.limit = Q_atof( Cmd_Argv( 1 )) / 1000.0;
}

static void Test_Save_f( void )
{
	int	i;

	for( i = 1; i < Cmd_Argc() && t.numSaved < TEST_MAXSAVED; i++ )
	{
		if( !Cvar_Exists( Cmd_Argv( i )))
		{
			Test_Log( "INFO", TEST_INFO, "testsave: no cvar %s", Cmd_Argv( i ));
			continue;
		}
		Q_strncpy( t.savedName[t.numSaved], Cmd_Argv( i ), sizeof( t.savedName[0] ));
		Q_strncpy( t.savedValue[t.numSaved], Cvar_VariableString( Cmd_Argv( i )), sizeof( t.savedValue[0] ));
		t.numSaved++;
	}
}

static void Test_LogCmd_f( void )
{
	const char	*level = Cmd_Argv( 1 );

	if( Cmd_Argc() < 3 || ( Q_strcmp( level, "PASS" ) && Q_strcmp( level, "FAIL" ) && Q_strcmp( level, "SKIP" ) && Q_strcmp( level, "INFO" )))
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testlog <PASS|FAIL|SKIP|INFO> <code> \"<text>\"" );
		return;
	}
	Test_Log( level, Q_atoi( Cmd_Argv( 2 )), "%s", Cmd_Argc() > 3 ? Cmd_Argv( 3 ) : "" );
}

static void Test_Get_f( void )
{
	testval_t	o;
	char		text[160], spec[160];
	const char	*argv[8];
	int		i, argc = 0;

	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testget <name> [args]" );
		return;
	}
	spec[0] = 0;
	for( i = 1; i < Cmd_Argc() && argc < 8; i++ )
	{
		argv[argc++] = Cmd_Argv( i );
		Q_strncat( spec, i > 1 ? " " : "", sizeof( spec ));
		Q_strncat( spec, Cmd_Argv( i ), sizeof( spec ));
	}

	if( !Test_Get( argv[0], argc, argv, &o ))
	{
		Test_Log( "FAIL", TEST_E_UNKNOWN_GET, "no getter %s", argv[0] );
		return;
	}
	if( o.err )
	{
		Test_Log( "FAIL", o.err, "%s is not available now", argv[0] );
		return;
	}
	Test_FormatVal( &o, text, sizeof( text ));
	Test_Log( "INFO", TEST_INFO, "%s = %s", spec, text );
}

static void Test_Expect_f( void )
{
	testval_t	o;
	const char	*op = "=", *tolStr = NULL;
	char		text[160], spec[160], want[96], opBuf[8];
	int		a = 2, got, err;
	float		tol = 0.001f;
	qboolean	ok;

	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testexpect <name> [op] <value> [tolerance]" );
		return;
	}
	// copied first: a getter can run another command (the menu's ui_get), which replaces what Cmd_Argv gives
	Q_strncpy( spec, Cmd_Argv( 1 ), sizeof( spec ));
	if( Test_IsOp( Cmd_Argv( a )) && Cmd_Argc() > 3 )
	{
		Q_strncpy( opBuf, Cmd_Argv( a++ ), sizeof( opBuf ));
		op = opBuf;
	}
	Q_strncpy( want, Cmd_Argv( a++ ), sizeof( want ));
	if( a < Cmd_Argc()) tolStr = Cmd_Argv( a );
	if( tolStr && Test_IsNumber( tolStr )) tol = Q_atof( tolStr );

	got = Test_Value( spec, &o, &err );
	if( got == 0 )
	{
		Test_Log( "FAIL", TEST_E_UNKNOWN_GET, "no getter or cvar %s", spec );
		return;
	}
	if( got < 0 )
	{
		Test_Log( "FAIL", err, "%s is not available now", spec );
		return;
	}

	ok = Test_Compare( &o, op, want, tol );
	Test_FormatVal( &o, text, sizeof( text ));
	if( ok ) Test_Log( "PASS", TEST_OK, "%s %s %s (got %s)", spec, op, want, text );
	else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "%s expected %s %s, got %s", spec, op, want, text );
}

// testset <cvar> <value>: sets a cvar, and makes it when it is not there (this engine has no "set" command)
static void Test_Set_f( void )
{
	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testset <cvar> <value>" );
		return;
	}
	if( !Cvar_Exists( Cmd_Argv( 1 )))
		Cvar_Get( Cmd_Argv( 1 ), "0", 0, "made by testset" );
	Cvar_Set( Cmd_Argv( 1 ), Cmd_Argv( 2 ));
}

// a command nobody knows in a running test: a typo or a command that is not built yet. Only called outside a game, where
// "unknown" is certain (in a game the line goes to the game DLL, which has commands of its own: god, give, impulse).
void Test_UnknownCommand( const char *text )
{
	char	cmd[48];
	int	i;

	if( !t.active ) return;
	for( i = 0; text[i] && text[i] != ' ' && i < (int)sizeof( cmd ) - 1; i++ )
		cmd[i] = text[i];
	cmd[i] = 0;
	Test_Log( "FAIL", TEST_E_BAD_ARGS, "unknown command: %s", cmd );
}

/*
================
input injection

kbm_inject <key> down|up|tap [ms]	a key event, the same call the keyboard and the pad make (Sys_SendKeyEvents -> Key_Event)
padinject <button> 0|1			a pad button (A B X Y BLACK WHITE LTRIG RTRIG START BACK LSTICK RSTICK DPAD_UP ...)
padstick <lx> <ly> <rx> <ry>		the sticks, -32768..32767 as the pad gives them (the client reads them in place of the pad)
kbm_mouse <dx> <dy>			mouse movement, as the USB mouse adds it

What a test holds down is let go when it ends or aborts, so no key stays down afterwards.
================
*/
void Key_Event( int key, qboolean down );

#define TEST_MAXHELD	24

static int	held[TEST_MAXHELD];		// keys the test has down
static int	numHeld;
static struct { int key; double at; } taps[TEST_MAXHELD];
static int	numTaps;
static qboolean	stickOn;

static void Test_KeyDown( int key )
{
	int	i;

	int	mark = Cbuf_Size();

	for( i = 0; i < numHeld; i++ )
		if( held[i] == key ) break;
	if( i == numHeld && numHeld < TEST_MAXHELD ) held[numHeld++] = key;
	Key_Event( key, true );
	Cbuf_MoveToFront( mark );	// the binding ("+forward 119") goes in the buffer behind the script: run it now
}

static void Test_KeyUp( int key )
{
	int	i;

	for( i = 0; i < numHeld; i++ )
	{
		if( held[i] != key ) continue;
		held[i] = held[--numHeld];
		break;
	}
	{
		int	mark = Cbuf_Size();

		Key_Event( key, false );
		Cbuf_MoveToFront( mark );
	}
}

static void Test_ReleaseAll( void )
{
	float	v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

	while( numHeld > 0 )
		Key_Event( held[--numHeld], false );
	numTaps = 0;
	if( stickOn )
	{
		CL_TestOp( 2, v );
		stickOn = false;
	}
}

static int Test_KeyNumber( const char *name, qboolean pad )
{
	int	k;

	// a pad button first: "A" and "Y" are also keyboard keys
	if( pad )
	{
		k = Key_StringToKeynum( va( "XBOX_%s", name ));
		if( k >= 0 ) return k;
	}
	return Key_StringToKeynum( name );
}

static void Test_KbmInject_f( void )
{
	const char	*act;
	int		k, ms = 60;

	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: kbm_inject <key> down|up|tap [ms]" );
		return;
	}
	k = Test_KeyNumber( Cmd_Argv( 1 ), false );
	act = Cmd_Argv( 2 );
	if( k < 0 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "kbm_inject: no key called %s", Cmd_Argv( 1 ));
		return;
	}
	if( Cmd_Argc() > 3 ) ms = Q_atoi( Cmd_Argv( 3 ));

	if( !Q_stricmp( act, "down" )) Test_KeyDown( k );
	else if( !Q_stricmp( act, "up" )) Test_KeyUp( k );
	else if( !Q_stricmp( act, "tap" ))
	{
		Test_KeyDown( k );
		// the wheel is an event, not a held key
		if( numTaps < TEST_MAXHELD )
		{
			taps[numTaps].key = k;
			taps[numTaps++].at = Sys_DoubleTime() + ms / 1000.0;
		}
	}
	else Test_Log( "FAIL", TEST_E_BAD_ARGS, "kbm_inject: %s is not down, up or tap", act );
}

static void Test_PadInject_f( void )
{
	int	k;

	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: padinject <button> 0|1" );
		return;
	}
	k = Test_KeyNumber( Cmd_Argv( 1 ), true );
	if( k < 0 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "padinject: no button called %s", Cmd_Argv( 1 ));
		return;
	}
	if( Q_atoi( Cmd_Argv( 2 ))) Test_KeyDown( k );
	else Test_KeyUp( k );
}

static void Test_PadStick_f( void )
{
	float	v[8];
	int	i;

	if( Cmd_Argc() < 5 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: padstick <lx> <ly> <rx> <ry>" );
		return;
	}
	for( i = 0; i < 4; i++ )
		{
		v[i] = Q_atof( Cmd_Argv( i + 1 ));
		if( v[i] < -32768.0f ) v[i] = -32768.0f;
		if( v[i] > 32767.0f ) v[i] = 32767.0f;
	}
	v[4] = 1.0f;
	if( !CL_TestOp( 2, v ))
	{
		Test_Log( "FAIL", TEST_E_NOT_READY, "padstick: the client is not loaded" );
		return;
	}
	stickOn = ( v[0] != 0.0f || v[1] != 0.0f || v[2] != 0.0f || v[3] != 0.0f );
	if( !stickOn )
	{
		v[4] = 0.0f;	// all zero: hand the sticks back to the pad
		CL_TestOp( 2, v );
	}
}

// ui_key <key> [n]: n presses (down and up at once) of a key in the menu: up down left right (the D-pad), a b x y (the buttons), esc,
// or any key name. Menus read the keys at once, so unlike kbm_inject this does not wait for a frame.
static int Test_UiKeyNumber( const char *name )
{
	static const struct { const char *name, *key; } map[] =
	{
		{ "up", "XBOX_DPAD_UP" }, { "down", "XBOX_DPAD_DOWN" }, { "left", "XBOX_DPAD_LEFT" }, { "right", "XBOX_DPAD_RIGHT" },
		{ "a", "XBOX_A" }, { "b", "XBOX_B" }, { "x", "XBOX_X" }, { "y", "XBOX_Y" }, { "start", "XBOX_START" }, { "back", "XBOX_BACK" },
		{ "esc", "ESCAPE" },
	};
	int	i;

	for( i = 0; i < (int)( sizeof( map ) / sizeof( map[0] )); i++ )
		if( !Q_stricmp( name, map[i].name )) return Key_StringToKeynum( map[i].key );
	return Key_StringToKeynum( name );
}

static void Test_UiKey_f( void )
{
	int	k, n = 1, mark;

	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: ui_key <key> [n]" );
		return;
	}
	k = Test_UiKeyNumber( Cmd_Argv( 1 ));
	if( k < 0 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "ui_key: no key called %s", Cmd_Argv( 1 ));
		return;
	}
	if( Cmd_Argc() > 2 ) n = Q_atoi( Cmd_Argv( 2 ));
	if( Cmd_Exists( "ui_keyreset" )) Cmd_ExecuteString( "ui_keyreset" );
	while( n-- > 0 )
	{
		mark = Cbuf_Size();
		Key_Event( k, true );
		Key_Event( k, false );
		Cbuf_MoveToFront( mark );
	}
}

static void Test_KbmMouse_f( void )
{
	float	v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: kbm_mouse <dx> <dy>" );
		return;
	}
	v[0] = Q_atof( Cmd_Argv( 1 ));
	v[1] = Q_atof( Cmd_Argv( 2 ));
	if( !CL_TestOp( 1, v ))
		Test_Log( "FAIL", TEST_E_NOT_READY, "kbm_mouse: the client is not loaded" );
}

/*
================
marks and comparisons

testmark <name>			remembers where the player is and where the view points; also restarts the _peak getters
testmoved <mark> <dir> <min> <max>	the distance moved since the mark along forward|back|right|left (as the view pointed at the mark,
				level) or any (all three axes) must be within [min, max]
testangles_delta <mark> yaw|pitch <expected> [tol]	how far the view has turned since the mark (-180..180) must be expected +- tol
testbind <key> "<command>"		the key's binding must be exactly this (testbind <key> "" for none)
================
*/
#define TEST_MAXMARKS	6

static struct { char name[16]; qboolean used; float org[3]; float ang[3]; } marks[TEST_MAXMARKS];

static qboolean Test_GetVec( const char *name, float *out )
{
	testval_t	o;
	const char	*argv[1];

	argv[0] = name;
	if( !Test_Get( name, 1, argv, &o ) || o.err || !o.isVec )
		return false;
	out[0] = o.x; out[1] = o.y; out[2] = o.z;
	return true;
}

static void Test_Mark_f( void )
{
	const char	*name = ( Cmd_Argc() > 1 ) ? Cmd_Argv( 1 ) : "start";
	float		v[8];
	int		i, slot = -1;

	for( i = 0; i < TEST_MAXMARKS; i++ )
	{
		if( marks[i].used && !Q_stricmp( marks[i].name, name )) { slot = i; break; }
		if( !marks[i].used && slot < 0 ) slot = i;
	}
	if( slot < 0 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testmark: all %d marks are in use", TEST_MAXMARKS );
		return;
	}
	memset( &marks[slot], 0, sizeof( marks[slot] ));
	Q_strncpy( marks[slot].name, name, sizeof( marks[slot].name ));
	marks[slot].used = true;
	// no player (the menu): the origin stays zero, which testmoved then reports as not ready
	Test_GetVec( "origin", marks[slot].org );
	Test_GetVec( "angles", marks[slot].ang );
	CL_TestOp( 4, v );
}

static int Test_FindMark( const char *name )
{
	int	i;

	for( i = 0; i < TEST_MAXMARKS; i++ )
		if( marks[i].used && !Q_stricmp( marks[i].name, name )) return i;
	Test_Log( "FAIL", TEST_E_BAD_ARGS, "no mark called %s (testmark first)", name );
	return -1;
}

static void Test_Moved_f( void )
{
	float	now[3], d[3], dist, yaw, fx, fy;
	const char	*dir;
	float	min, max;
	int	m;

	if( Cmd_Argc() < 5 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testmoved <mark> forward|back|right|left|any <min> <max>" );
		return;
	}
	if(( m = Test_FindMark( Cmd_Argv( 1 ))) < 0 ) return;
	dir = Cmd_Argv( 2 );
	min = Q_atof( Cmd_Argv( 3 ));
	max = Q_atof( Cmd_Argv( 4 ));
	if( !Test_GetVec( "origin", now ))
	{
		Test_Log( "FAIL", TEST_E_NOT_READY, "testmoved: no player" );
		return;
	}
	d[0] = now[0] - marks[m].org[0];
	d[1] = now[1] - marks[m].org[1];
	d[2] = now[2] - marks[m].org[2];

	yaw = marks[m].ang[1] * ( 3.14159265f / 180.0f );
	fx = (float)cos( yaw ); fy = (float)sin( yaw );
	if( !Q_stricmp( dir, "forward" )) dist = d[0] * fx + d[1] * fy;
	else if( !Q_stricmp( dir, "back" )) dist = -( d[0] * fx + d[1] * fy );
	else if( !Q_stricmp( dir, "right" )) dist = d[0] * fy - d[1] * fx;
	else if( !Q_stricmp( dir, "left" )) dist = -( d[0] * fy - d[1] * fx );
	else if( !Q_stricmp( dir, "any" )) dist = (float)sqrt( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
	else
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testmoved: %s is not forward, back, right, left or any", dir );
		return;
	}

	if( dist >= min && dist <= max ) Test_Log( "PASS", TEST_OK, "moved %s %g, wanted %g to %g", dir, dist, min, max );
	else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "moved %s %g, wanted %g to %g", dir, dist, min, max );
}

static void Test_AnglesDelta_f( void )
{
	float	now[3], delta, want, tol = 0.5f;
	int	m, axis;

	if( Cmd_Argc() < 4 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testangles_delta <mark> yaw|pitch <expected> [tol]" );
		return;
	}
	if(( m = Test_FindMark( Cmd_Argv( 1 ))) < 0 ) return;
	if( !Q_stricmp( Cmd_Argv( 2 ), "yaw" )) axis = 1;
	else if( !Q_stricmp( Cmd_Argv( 2 ), "pitch" )) axis = 0;
	else if( !Q_stricmp( Cmd_Argv( 2 ), "view" )) axis = 2;	// either of the two, for "any"
	else
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testangles_delta: %s is not yaw or pitch", Cmd_Argv( 2 ));
		return;
	}
	if( Cmd_Argc() > 4 ) tol = Q_atof( Cmd_Argv( 4 ));
	if( !Q_stricmp( Cmd_Argv( 3 ), "any" ))
	{
		// testangles_delta <mark> yaw|pitch any <least>: turned at least that many degrees, either way (a person moves the mouse)
		float	least = ( Cmd_Argc() > 4 ) ? tol : 1.0f;

		if( !Test_GetVec( "angles", now ))
		{
			Test_Log( "FAIL", TEST_E_NOT_READY, "testangles_delta: no view" );
			return;
		}
		if( axis == 2 )
		{
			// view: the larger of the two turns (a person can not move a mouse along one axis only)
			float	dy = now[1] - marks[m].ang[1], dp = now[0] - marks[m].ang[0];

			while( dy > 180.0f ) dy -= 360.0f;
			while( dy < -180.0f ) dy += 360.0f;
			delta = ( fabs( dy ) >= fabs( dp )) ? dy : dp;
		}
		else
		{
			delta = now[axis] - marks[m].ang[axis];
			while( delta > 180.0f ) delta -= 360.0f;
			while( delta < -180.0f ) delta += 360.0f;
		}
		if( fabs( delta ) >= least ) Test_Log( "PASS", TEST_OK, "%s turned %g, wanted at least %g either way", Cmd_Argv( 2 ), delta, least );
		else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "%s turned %g, wanted at least %g either way", Cmd_Argv( 2 ), delta, least );
		return;
	}
	if( axis == 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testangles_delta: view goes with any: testangles_delta <mark> view any <least>" );
		return;
	}
	want = Q_atof( Cmd_Argv( 3 ));
	if( !Test_GetVec( "angles", now ))
	{
		Test_Log( "FAIL", TEST_E_NOT_READY, "testangles_delta: no view" );
		return;
	}
	delta = now[axis] - marks[m].ang[axis];
	while( delta > 180.0f ) delta -= 360.0f;
	while( delta < -180.0f ) delta += 360.0f;

	if( fabs( delta - want ) <= tol ) Test_Log( "PASS", TEST_OK, "%s turned %g, wanted %g +- %g", Cmd_Argv( 2 ), delta, want, tol );
	else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "%s turned %g, wanted %g +- %g", Cmd_Argv( 2 ), delta, want, tol );
}

// testkeyfile <name>: write the bindings the way config.cfg does, into <name> (then "unbindall" and "exec <name>" is a restart)
static void Test_KeyFile_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testkeyfile <name>" );
		return;
	}
	if( Key_SaveBindingsTo( Cmd_Argv( 1 )))
		Test_Log( "PASS", TEST_OK, "the bindings are written to %s", Cmd_Argv( 1 ));
	else
		Test_Log( "FAIL", TEST_E_WRONG_VALUE, "could not write %s", Cmd_Argv( 1 ));
}

static void Test_Bind_f( void )
{
	int		k;
	const char	*b, *want;

	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testbind <key> \"<command>\"" );
		return;
	}
	k = Key_StringToKeynum( Cmd_Argv( 1 ));
	if( k < 0 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testbind: no key called %s", Cmd_Argv( 1 ));
		return;
	}
	want = ( Cmd_Argc() > 2 ) ? Cmd_Argv( 2 ) : "";
	b = Key_GetBinding( k );
	if( !b ) b = "";
	if( !Q_strcmp( b, want )) Test_Log( "PASS", TEST_OK, "%s is bound to \"%s\"", Cmd_Argv( 1 ), b );
	else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "%s is bound to \"%s\", wanted \"%s\"", Cmd_Argv( 1 ), b, want );
}

// testsay "<text>": ask the person at the console for something (a key to hold): the text is shown under the banner and written to
// the log. testsay with no text clears it. The only place a test talks to a human, for the tests that need a real USB device.
static void Test_Say_f( void )
{
	const char	*text = ( Cmd_Argc() > 1 ) ? Cmd_Argv( 1 ) : "";

	Q_strncpy( t.say, text, sizeof( t.say ));
	Test_Clean( t.say );
	if( t.say[0] ) Test_Log( "INFO", TEST_INFO, "say: %s", t.say );
}

// testsnap <name> [width height]: a picture of the screen as D:\shots\<name>.bmp, the size of the screen unless a size is given
// (rounded to a multiple of 4, at most the screen). Without the memory for it the step is a SKIP (code 203) and the script goes on:
// a full picture needs about 3.5 MB, a game running leaves about 1 MB, so there give a size (320 240 needs 1.3 MB).
static void Test_Snap_f( void )
{
	char		msg[160];
	const char	*name = Cmd_Argv( 1 );
	const char	*c;
	int		w = 0, h = 0, rc;		// 0: the size of the screen (CL_TestSnapshot)

	if( Cmd_Argc() != 2 && Cmd_Argc() != 4 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testsnap <name> [width height]" );
		return;
	}
	for( c = name; *c; c++ )
	{
		if(!(( *c >= 'a' && *c <= 'z' ) || ( *c >= 'A' && *c <= 'Z' ) || ( *c >= '0' && *c <= '9' ) || *c == '_' || *c == '-' ))
			break;
	}
	if( !name[0] || *c || Q_strlen( name ) > 40 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "testsnap: the name may only have letters, digits, _ and - (40 at most)" );
		return;
	}
	if( Cmd_Argc() == 4 )
	{
		w = Q_atoi( Cmd_Argv( 2 ));
		h = Q_atoi( Cmd_Argv( 3 ));
	}

	rc = CL_TestSnapshot( name, &w, &h, msg, sizeof( msg ));
	if( rc == TEST_SKIP_MEMORY )
	{
		Test_Log( "SKIP", rc, "%s", msg );
		return;
	}
	if( rc )
	{
		Test_Log( "FAIL", rc, "%s", msg );
		return;
	}
	t.snapPending = true;
	t.snapDeadline = Sys_DoubleTime() + 10.0;
}

// from SCR_MakeScreenShot: the picture was written (or not)
void Test_SnapDone( int ok, const char *file, int w, int h )
{
	t.snapPending = false;
	if( ok ) Test_Log( "PASS", TEST_OK, "snapshot %s %dx%d", file, w, h );
	else Test_Log( "FAIL", TEST_E_WRONG_STATE, "snapshot %s could not be written", file );
}

// testpace <ms>: wait this long before every line of the script after this one, so a person can watch it (0: off).
// The time counts against testlimit.
static void Test_Pace_f( void )
{
	t.pace = ( Cmd_Argc() > 1 ) ? Q_atoi( Cmd_Argv( 1 )) : 0;
	if( t.pace < 0 ) t.pace = 0;
	if( t.pace > 5000 ) t.pace = 5000;
}

static void Test_Wait_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testwait <ms>" );
		return;
	}
	t.waitKind = WAIT_TIME;
	t.waitUntil = Sys_DoubleTime() + Q_atof( Cmd_Argv( 1 )) / 1000.0;
}

// testwaitfor <name> [op] <value> <timeout ms>: the script goes on when the condition holds
static void Test_WaitFor_f( void )
{
	int	a = 2;

	if( Cmd_Argc() < 4 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testwaitfor <name> [op] <value> <timeout ms>" );
		return;
	}
	Q_strncpy( t.waitSpec, Cmd_Argv( 1 ), sizeof( t.waitSpec ));
	Q_strcpy( t.waitOp, "=" );
	if( Test_IsOp( Cmd_Argv( a )) && Cmd_Argc() > 4 )
		Q_strncpy( t.waitOp, Cmd_Argv( a++ ), sizeof( t.waitOp ));
	Q_strncpy( t.waitValue, Cmd_Argv( a++ ), sizeof( t.waitValue ));
	t.waitTol = 0.001f;
	t.waitUntil = Sys_DoubleTime() + Q_atof( Cmd_Argv( a )) / 1000.0;
	t.waitKind = WAIT_COND;
}

// testneeds menu | game [name|any] | device keyboard|mouse
static void Test_Needs_f( void )
{
	testval_t	o;
	const char	*what = Cmd_Argv( 1 );
	int		err;

	if( !Q_stricmp( what, "menu" ))
	{
		if( Test_Value( "mapready", &o, &err ) == 1 && o.v > 0.0f )
			Test_Abort( "SKIP", TEST_SKIP_MODE, "needs the menu, a game is running" );
		else if( Cmd_Argc() > 2 && Q_stricmp( Cmd_Argv( 2 ), "any" ) && Q_stricmp( Cmd_Argv( 2 ), GI->gamefolder ))
			Test_Abort( "SKIP", TEST_SKIP_GAME, va( "needs game %s, this is %s", Cmd_Argv( 2 ), GI->gamefolder ));
	}
	else if( !Q_stricmp( what, "save" ))
	{
		// testneeds save <name>: the saved game (in the save container) must be there
		if( Cmd_Argc() < 3 || !FS_FileExists( va( "save\\%s.sav", Cmd_Argv( 2 )), true ))	// a backslash: the console file system does not match a slash here
			Test_Abort( "SKIP", TEST_SKIP_MODE, va( "needs the saved game %s", Cmd_Argc() > 2 ? Cmd_Argv( 2 ) : "?" ));
	}
	else if( !Q_stricmp( what, "game" ))
	{
		const char *name = Cmd_Argc() > 2 ? Cmd_Argv( 2 ) : "any";

		if( !( Test_Value( "mapready", &o, &err ) == 1 && o.v > 0.0f ))
			Test_Abort( "SKIP", TEST_SKIP_MODE, "needs a running game" );
		else if( Q_stricmp( name, "any" ) && Q_stricmp( name, GI->gamefolder ))
			Test_Abort( "SKIP", TEST_SKIP_GAME, va( "needs game %s, this is %s", name, GI->gamefolder ));
	}
	else if( !Q_stricmp( what, "device" ))
	{
		int	bit = ( Cmd_Argc() > 2 && !Q_stricmp( Cmd_Argv( 2 ), "mouse" )) ? 2 : 1;

		if( Test_Value( "kbm", &o, &err ) != 1 || !((int)o.v & bit ))
			Test_Abort( "SKIP", TEST_SKIP_DEVICE, va( "needs a USB %s", bit == 2 ? "mouse" : "keyboard" ));
	}
	else Test_Log( "FAIL", TEST_E_BAD_ARGS, "testneeds menu [game] | game [name|any] | save <name> | device keyboard|mouse" );
}

// D:\tests\<name>, for a name that may have a folder in front of it (game/game_save_load.cfg)
static void Test_ScriptPath( char *path, int size, const char *name )
{
	char	*p;

	Q_snprintf( path, size, "D:\\tests\\%s", name );
	for( p = path; *p; p++ )
		if( *p == '/' ) *p = '\\';
}

// testrun <name>: D:\tests\<name>.cfg goes to the front of the command buffer, as exec does
static void Test_Run_f( void )
{
	char		path[MAX_PATH], name[64];
	static char	buf[TEST_MAXFILE + 1];
	HANDLE		h;
	DWORD		got = 0;
	const char	*p;

	if( Cmd_Argc() < 2 )
	{
		Con_Printf( "usage: testrun <name>\n" );
		return;
	}
	for( p = Cmd_Argv( 1 ); *p; p++ )
	{
		// a folder is written with a slash: game/game_save_load
		if(!(( *p >= 'a' && *p <= 'z' ) || ( *p >= 'A' && *p <= 'Z' ) || ( *p >= '0' && *p <= '9' ) || *p == '_' || *p == '-' || *p == '.' || *p == '/' ))
		{
			Con_Printf( "TEST run: bad file name %s\n", Cmd_Argv( 1 ));
			return;
		}
	}
	if( Q_strstr( Cmd_Argv( 1 ), ".." ))
	{
		Con_Printf( "TEST run: bad file name %s\n", Cmd_Argv( 1 ));
		return;
	}
	Q_strncpy( name, Cmd_Argv( 1 ), sizeof( name ));
	if( !Q_stristr( name, ".cfg" )) Q_strncat( name, ".cfg", sizeof( name ));
	Test_ScriptPath( path, sizeof( path ), name );

	h = CreateFile( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
	{
		Con_Printf( "TEST run: can't open %s\n", path );
		return;
	}
	if( !ReadFile( h, buf, TEST_MAXFILE, &got, NULL )) got = 0;
	CloseHandle( h );
	buf[got] = 0;

	Con_Printf( "TEST run %s (%d bytes)\n", name, (int)got );
	Cbuf_InsertText( "\n" );
	Cbuf_InsertText( buf );
}

qboolean Test_IsActive( void )
{
	return t.active;
}

/*
================
Test_Waiting

Called by Cbuf_Execute before every line: true while a testwait / testwaitfor holds the script back.
================
*/
qboolean Test_Waiting( void )
{
	double		now;
	testval_t	o;
	int		got, err;

	// testsnap: the script holds until the picture has been read from the frame
	if( t.snapPending )
	{
		if( Sys_DoubleTime() > t.snapDeadline )
		{
			t.snapPending = false;
			Test_Abort( "FAIL", TEST_E_TIMEOUT, "testsnap: no picture after 10 seconds" );
			return false;
		}
		return true;
	}

	if( t.waitKind == WAIT_NONE )
	{
		// testpace: a pause before every line, so the screens can be seen. The pause that just ended returns false below, so
		// the line runs; the call after that line comes here again and starts the next pause.
		if( t.active && t.pace > 0 && Cvar_VariableInteger( "test_watch" ))
		{
			t.waitKind = WAIT_TIME;
			t.waitUntil = Sys_DoubleTime() + t.pace / 1000.0;
			return true;
		}
		return false;
	}

	now = Sys_DoubleTime();
	if( t.waitKind == WAIT_TIME )
	{
		if( now < t.waitUntil ) return true;
		t.waitKind = WAIT_NONE;
		return false;
	}

	got = Test_Value( t.waitSpec, &o, &err );
	if( got == 0 )
	{
		t.waitKind = WAIT_NONE;
		Test_Abort( "FAIL", TEST_E_UNKNOWN_GET, va( "testwaitfor: no getter or cvar %s", t.waitSpec ));
		return false;
	}
	if( got == 1 && Test_Compare( &o, t.waitOp, t.waitValue, t.waitTol ))
	{
		t.waitKind = WAIT_NONE;
		return false;
	}
	if( now > t.waitUntil )
	{
		t.waitKind = WAIT_NONE;
		Test_Abort( "FAIL", TEST_E_TIMEOUT, va( "testwaitfor %s %s %s timed out", t.waitSpec, t.waitOp, t.waitValue ));
		return false;
	}
	return true;
}

/*
================
testrunall

The scripts that fit the state now, in alphabetical order: from the folders named (testrunall game any), or with no name from
D:\tests\any, the folder for the state (game or menu) and loose files in D:\tests. The folder "manual" is never run this way.
A script says what it needs with its first
"testneeds menu" or "testneeds game" line (none: it runs anywhere), and keeps itself out with a line "// runall: skip <why>"
in its first 2 KB (scripts that fail on purpose, leave the game, or only make sense in a pair). The next one starts a second
after the last has ended, whatever it said; a failed menu script stays where it stopped, and the next one begins with menu_main.
================
*/
static int Test_RunAllCmp( const void *a, const void *b )
{
	return Q_stricmp(( const char * )a, ( const char * )b );
}

// 0 runs anywhere, 1 menu only, 2 game only, -1 not in run-all (or unreadable)
static int Test_RunAllKind( const char *name )
{
	char		path[MAX_PATH];
	static char	buf[2049];
	HANDLE		h;
	DWORD		got = 0;
	char		*line, *next;
	int		kind = 0;

	Test_ScriptPath( path, sizeof( path ), va( "%s.cfg", name ));
	h = CreateFile( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE ) return -1;
	if( !ReadFile( h, buf, 2048, &got, NULL )) got = 0;
	CloseHandle( h );
	buf[got] = 0;

	for( line = buf; *line; line = next )
	{
		next = line;
		while( *next && *next != '\n' && *next != '\r' ) next++;
		while( *next == '\n' || *next == '\r' ) *next++ = 0;
		while( *line == ' ' || *line == '\t' ) line++;

		if( !Q_strnicmp( line, "// runall:", 10 ) && Q_stristr( line + 10, "skip" )) return -1;
		if( kind == 0 && !Q_strnicmp( line, "testneeds ", 10 ))
		{
			const char *w = line + 10;

			while( *w == ' ' ) w++;
			if( !Q_strnicmp( w, "menu", 4 )) kind = 1;
			else if( !Q_strnicmp( w, "game", 4 )) kind = 2;
		}
	}
	return kind;
}

static void Test_RunAllLog( const char *level, int code, const char *fmt, ... )
{
	char	text[200];
	va_list	args;

	va_start( args, fmt );
	Q_vsnprintf( text, sizeof( text ), fmt, args );
	va_end( args );
	Test_Clean( text );
	Con_Printf( "TEST runall step=%d %s code=%d \"%s\"\n", ++ra.step, level, code, text );
}

static void Test_RunAllEnd( const char *why )
{
	char	summary[96];

	ra.active = false;
	Con_Printf( "TEST runall END pass=%d fail=%d skip=%d ms=%d\n", ra.pass, ra.fail, ra.skip, (int)(( Sys_DoubleTime() - ra.start ) * 1000.0 ));

	if( ra.fail > 0 )
		Q_snprintf( summary, sizeof( summary ), "run all%s: %d tests, %d failed: %s", why, ra.count, ra.fail, ra.failed );
	else Q_snprintf( summary, sizeof( summary ), "run all%s: %d tests, %d passed, %d skipped", why, ra.count, ra.pass, ra.skip );
	Cvar_Set( "test_summary", summary );
	Q_strncpy( t.endText, summary, sizeof( t.endText ));
	t.endAt = Sys_DoubleTime();
	t.endFail = ra.fail > 0;
}

static void Test_RunAll_f( void )
{
	WIN32_FIND_DATA	fd;
	HANDLE		h;
	testval_t	o;
	int		err, i, f, kind, inGame, all = 0, nfold = 0;
	const char	*folders[4];
	char		found[RUNALL_MAX][48];
	char		list[160];

	if( Cmd_Argc() > 1 && !Q_stricmp( Cmd_Argv( 1 ), "stop" ))
	{
		if( ra.active )
		{
			Test_RunAllLog( "INFO", TEST_INFO, "stopped by testrunall stop" );
			ra.cur[0] = 0;
			Test_RunAllEnd( " (stopped)" );
		}
		if( t.active ) Test_Abort( "FAIL", TEST_ABORTED, "stopped by testrunall stop" );
		return;
	}

	if( ra.active || t.active )
	{
		Con_Printf( "testrunall: a test is running already\n" );
		return;
	}

	inGame = ( Test_Value( "mapready", &o, &err ) == 1 && o.v > 0.0f );

	// the folders to take the scripts from: the ones named, else "any" and the one for the state, plus loose files in D:\tests
	if( Cmd_Argc() > 1 )
	{
		for( i = 1; i < Cmd_Argc() && nfold < 4; i++ )
		{
			if( !Q_stricmp( Cmd_Argv( i ), "manual" ))
			{
				Con_Printf( "testrunall: the folder manual is run by hand, one test at a time\n" );
				return;
			}
			folders[nfold++] = Cmd_Argv( i );
		}
	}
	else
	{
		folders[nfold++] = "";
		folders[nfold++] = "any";
		folders[nfold++] = inGame ? "game" : "menu";
	}

	for( f = 0; f < nfold; f++ )
	{
		const char	*dir = folders[f];
		char		pattern[MAX_PATH];

		if( !dir[0] ) Q_strncpy( pattern, "D:\\tests\\*.cfg", sizeof( pattern ));
		else Q_snprintf( pattern, sizeof( pattern ), "D:\\tests\\%s\\*.cfg", dir );

		h = FindFirstFile( pattern, &fd );
		if( h == INVALID_HANDLE_VALUE )
		{
			if( dir[0] ) Con_Printf( "TEST runall: no folder %s\n", dir );
			continue;
		}
		do
		{
			int	len = (int)strlen( fd.cFileName ) - 4;
			int	dlen = dir[0] ? (int)strlen( dir ) + 1 : 0;

			if(( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) || len <= 0 || dlen + len >= 48 ) continue;
			if( dir[0] ) Q_snprintf( found[all], 48, "%s/", dir );
			memcpy( found[all] + dlen, fd.cFileName, len );
			found[all][dlen + len] = 0;
			all++;
		} while( all < RUNALL_MAX && FindNextFile( h, &fd ));
		FindClose( h );
	}
	qsort( found, all, 48, Test_RunAllCmp );

	memset( &ra, 0, sizeof( ra ));
	for( i = 0; i < all; i++ )
	{
		kind = Test_RunAllKind( found[i] );
		if( kind < 0 || ( kind == 1 && inGame ) || ( kind == 2 && !inGame )) continue;
		Q_strncpy( ra.name[ra.count++], found[i], 48 );
	}

	ra.start = Sys_DoubleTime();
	Con_Printf( "TEST runall BEGIN\n" );
	if( !ra.count )
	{
		Test_RunAllLog( "SKIP", TEST_SKIP_MODE, "no test fits (%s)", inGame ? "a game is running" : "no game running" );
		Con_Printf( "TEST runall END pass=0 fail=0 skip=1 ms=0\n" );
		return;
	}

	list[0] = 0;
	for( i = 0; i < ra.count && Q_strlen( list ) < 120; i++ )
	{
		if( i ) Q_strncat( list, " ", sizeof( list ));
		Q_strncat( list, ra.name[i], sizeof( list ));
	}
	Test_RunAllLog( "INFO", TEST_INFO, "%d tests (%s): %s", ra.count, inGame ? "game running" : "no game", list );
	ra.active = true;
	ra.nextAt = Sys_DoubleTime() + 0.5;
}

// once a frame: start the next script when the last one has ended
static void Test_RunAllFrame( void )
{
	double	now;

	if( !ra.active ) return;
	now = Sys_DoubleTime();

	if( t.active )
	{
		ra.began = true;
		return;
	}

	if( ra.cur[0] )
	{
		if( t.serial != ra.serialBefore )
		{
			// it has ended: t still holds its counts
			qboolean	failed = ( t.fail > 0 || t.firstFail > 0 );
			qboolean	skipped = !failed && t.skip > 0 && t.pass == 0;

			if( failed )
			{
				ra.fail++;
				if( Q_strlen( ra.failed ) + Q_strlen( ra.cur ) + 2 < (int)sizeof( ra.failed ))
				{
					if( ra.failed[0] ) Q_strncat( ra.failed, " ", sizeof( ra.failed ));
					Q_strncat( ra.failed, ra.cur, sizeof( ra.failed ));
				}
			}
			else if( skipped ) ra.skip++;
			else ra.pass++;
			Test_RunAllLog( failed ? "FAIL" : ( skipped ? "SKIP" : "PASS" ), failed ? ( t.firstFail ? t.firstFail : TEST_E_WRONG_VALUE ) : ( skipped ? TEST_SKIP_MODE : TEST_OK ),
				"%s: %d pass, %d fail, %d skip", ra.cur, t.pass, t.fail, t.skip );
			ra.cur[0] = 0;
			ra.nextAt = now + 1.0;
		}
		else if( !ra.began && now - ra.startedAt > 5.0 )
		{
			ra.fail++;
			Test_RunAllLog( "FAIL", TEST_E_NOT_READY, "%s: did not start (no testbegin in 5 seconds)", ra.cur );
			ra.cur[0] = 0;
			ra.nextAt = now + 1.0;
		}
		return;
	}

	if( now < ra.nextAt ) return;

	if( ra.next >= ra.count )
	{
		Test_RunAllEnd( "" );
		return;
	}

	Q_strncpy( ra.cur, ra.name[ra.next++], sizeof( ra.cur ));
	ra.serialBefore = t.serial;
	ra.began = false;
	ra.startedAt = now;
	Cbuf_AddText( va( "testrun %s\n", ra.cur ));
}

/*
================
Test_Frame

Once a frame, from Host_Frame: the frame rate, and the watchdog of the running test.
================
*/
/*
================
Test_StallReport

A running test whose script has not moved for 4 seconds (no new step, nothing taken from the command buffer) says why, once a second,
at most 8 times: the wait it is in, the depth of Cbuf_Execute and the line it would run next. Nothing else is touched: a test that
is only waiting (testwait, testwaitfor, testpace) is also reported, with its wait, so a long wait is not mistaken for a stall.
================
*/
static void Test_StallReport( double now )
{
	static int	lastStep = -1, lastSize = -1, lastSerial = -1, reports;
	static double	changedAt, nextAt;
	char		next[72];
	int		size = Cbuf_Size();
	const char	*p = Cbuf_Peek();
	int		i;

	if( !t.active )
	{
		lastSerial = -1;
		return;
	}
	if( t.step != lastStep || size != lastSize || t.serial != lastSerial )
	{
		lastStep = t.step;
		lastSize = size;
		lastSerial = t.serial;
		changedAt = now;
		nextAt = now + 4.0;
		reports = 0;
		return;
	}
	if( now - changedAt < 4.0 || now < nextAt || reports >= 8 ) return;

	nextAt = now + 1.0;
	reports++;
	for( i = 0; i < (int)sizeof( next ) - 1 && p[i] && p[i] != '\n' && p[i] != '\r'; i++ )
		next[i] = p[i];
	next[i] = 0;
	Test_Clean( next );
	Test_Log( "INFO", TEST_INFO, "stall? %d s without progress: wait kind %d (%s %s %s), buffer %d bytes, Cbuf depth %d, snap %d, next \"%s\"",
		(int)( now - changedAt ), t.waitKind, t.waitSpec, t.waitOp, t.waitValue, size, Cbuf_Depth(), t.snapPending ? 1 : 0, next );
	lastStep = t.step;	// the report is a step too: it is not progress
}

void Test_Frame( void )
{
	double	now;
	int	i;

	if( !s_on ) return;

	now = Sys_DoubleTime();
	t.frames++;
	if( now - t.fpsStart >= 1.0 )
	{
		t.fps = (float)( t.frames / ( now - t.fpsStart ));
		t.frames = 0;
		t.fpsStart = now;
	}

	for( i = 0; i < numTaps; )
	{
		if( now >= taps[i].at )
		{
			int k = taps[i].key;

			taps[i] = taps[--numTaps];
			Test_KeyUp( k );
		}
		else i++;
	}

	if( t.active && now - t.start > t.limit )
		Test_Abort( "FAIL", TEST_E_TIMEOUT, va( "test limit of %d s reached", (int)t.limit ));

	Test_StallReport( now );

	Test_RunAllFrame();
}

// a step reported by the menu's test commands
void Test_Report( const char *level, int code, const char *text )
{
	Test_Log( level, code, "%s", text );
}

/*
================
Test_Draw

Top left of the screen: which test is running and its step, and for ten seconds after it, how it ended.
================
*/
void Test_Draw( void )
{
	rgba_t	color;
	char	line[128];

	if( !s_on ) return;

	if( t.active )
	{
		MakeRGBA( color, 255, 220, 0, 255 );
		if( ra.active )
			Q_snprintf( line, sizeof( line ), "TEST %s (%d of %d): step %d, %d pass %d fail%s", t.name, ra.next, ra.count, t.step, t.pass, t.fail, t.waitKind ? " (waiting)" : "" );
		else Q_snprintf( line, sizeof( line ), "TEST %s: step %d, %d pass %d fail%s", t.name, t.step, t.pass, t.fail, t.waitKind ? " (waiting)" : "" );
	}
	else if( ra.active )
	{
		MakeRGBA( color, 255, 220, 0, 255 );
		Q_snprintf( line, sizeof( line ), "RUN ALL: %d of %d done, %d failed", ra.next - ( ra.cur[0] ? 1 : 0 ), ra.count, ra.fail );
	}
	else if( t.endText[0] && Sys_DoubleTime() - t.endAt < 10.0 )
	{
		if( t.endFail ) MakeRGBA( color, 255, 80, 80, 255 );
		else MakeRGBA( color, 80, 255, 80, 255 );
		Q_snprintf( line, sizeof( line ), "TEST ended - %s", t.endText );
	}
	else return;

	Con_DrawString( 6, 6, line, color );

	// what the person is asked to do (testsay), in white under the banner
	if( t.active && t.say[0] )
	{
		rgba_t	white;

		MakeRGBA( white, 255, 255, 255, 255 );
		Q_snprintf( line, sizeof( line ), "DO: %s", t.say );
		Con_DrawString( 6, 24, line, white );
	}
}

qboolean Sys_TestsFolderExists( void )
{
	DWORD	attr = GetFileAttributes( "D:\\tests" );

	return attr != (DWORD)-1 && ( attr & FILE_ATTRIBUTE_DIRECTORY );
}

void Test_Init( void )
{
	memset( &t, 0, sizeof( t ));
	t.fpsStart = Sys_DoubleTime();
	s_on = true;

	// result cvars: not archived, not sent to the server
	test_name = Cvar_Get( "test_name", "", 0, "the running test" );
	test_step = Cvar_Get( "test_step", "0", 0, "step of the running test" );
	test_val = Cvar_Get( "test_val", "0", 0, "the last number testget gave" );
	test_x = Cvar_Get( "test_x", "0", 0, "x of the last vector testget gave" );
	test_y = Cvar_Get( "test_y", "0", 0, "y of the last vector testget gave" );
	test_z = Cvar_Get( "test_z", "0", 0, "z of the last vector testget gave" );
	test_str = Cvar_Get( "test_str", "", 0, "the last string testget gave" );
	test_msg = Cvar_Get( "test_msg", "", 0, "the last message of a test step" );
	test_result = Cvar_Get( "test_result", "0", 0, "code of the last step; after testend the first failure" );
	test_summary = Cvar_Get( "test_summary", "", 0, "the summary line of the last test" );
	test_serial = Cvar_Get( "test_serial", "0", 0, "counts finished tests" );
	Cvar_Get( "test_watch", "1", 0, "show the tests slowly (the Tests screen): scripts with testpace wait between their lines" );
	Cvar_Get( "test_ui", "", 0, "what the menu answered to ui_get: num, str, noitem, badargs, nomenu" );

	Cmd_AddCommand( "testbegin", Test_Begin_f, "start a test (the script's first line)" );
	Cmd_AddCommand( "testend", Test_End_f, "finish the test: restore cvars, write the summary" );
	Cmd_AddCommand( "testabort", Test_AbortCmd_f, "stop the test now" );
	Cmd_AddCommand( "testlimit", Test_Limit_f, "stop the test after this many ms" );
	Cmd_AddCommand( "testsave", Test_Save_f, "cvars to put back when the test ends" );
	Cmd_AddCommand( "testlog", Test_LogCmd_f, "testlog <PASS|FAIL|SKIP|INFO> <code> \"<text>\"" );
	Cmd_AddCommand( "testget", Test_Get_f, "read a value into test_val, test_x/y/z, test_str" );
	Cmd_AddCommand( "testexpect", Test_Expect_f, "compare a getter or cvar: testexpect <name> [op] <value> [tolerance]" );
	Cmd_AddCommand( "testset", Test_Set_f, "set a cvar (made if missing): testset <cvar> <value>" );
	Cmd_AddCommand( "ui_key", Test_UiKey_f, "n presses of a menu key: ui_key up|down|left|right|a|b|esc|<key> [n]" );
	Cmd_AddCommand( "kbm_inject", Test_KbmInject_f, "key event: kbm_inject <key> down|up|tap [ms]" );
	Cmd_AddCommand( "padinject", Test_PadInject_f, "pad button: padinject <button> 0|1" );
	Cmd_AddCommand( "padstick", Test_PadStick_f, "pad sticks: padstick <lx> <ly> <rx> <ry>" );
	Cmd_AddCommand( "kbm_mouse", Test_KbmMouse_f, "mouse movement: kbm_mouse <dx> <dy>" );
	Cmd_AddCommand( "testmark", Test_Mark_f, "remember position and view: testmark [name]" );
	Cmd_AddCommand( "testmoved", Test_Moved_f, "testmoved <mark> forward|back|right|left|any <min> <max>" );
	Cmd_AddCommand( "testangles_delta", Test_AnglesDelta_f, "testangles_delta <mark> yaw|pitch <expected> [tol]" );
	Cmd_AddCommand( "testkeyfile", Test_KeyFile_f, "write the bindings as config.cfg does: testkeyfile <name>" );
	Cmd_AddCommand( "testbind", Test_Bind_f, "the key's binding is this: testbind <key> \"<command>\"" );
	Cmd_AddCommand( "testrunall", Test_RunAll_f, "run every test that fits the state: testrunall [stop]" );
	Cmd_AddCommand( "testsay", Test_Say_f, "ask the person at the console to do something: testsay <text> (no text clears it)" );
	Cmd_AddCommand( "testsnap", Test_Snap_f, "save a picture of the screen: testsnap <name> [width height]" );
	Cmd_AddCommand( "testpace", Test_Pace_f, "wait this many ms before every line, to watch a test: testpace <ms>" );
	Cmd_AddCommand( "testwait", Test_Wait_f, "hold the script back for this many ms" );
	Cmd_AddCommand( "testwaitfor", Test_WaitFor_f, "hold the script back until a condition holds: <name> [op] <value> <timeout ms>" );
	Cmd_AddCommand( "testneeds", Test_Needs_f, "skip the test unless: menu | game [name|any] | device keyboard|mouse" );
	Cmd_AddCommand( "testrun", Test_Run_f, "run D:\\tests\\<name>.cfg" );
}

#endif // _XBOX
