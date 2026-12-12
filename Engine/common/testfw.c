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

	int		frames;			// frame rate over the last second
	double		fpsStart;
	float		fps;
} t;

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

static void Test_Finish( void )
{
	char	summary[96];
	int	i;

	if( !t.active ) return;

	t.waitKind = WAIT_NONE;
	for( i = 0; i < t.numSaved; i++ )
		Cvar_Set( t.savedName[i], t.savedValue[i] );
	t.numSaved = 0;

	Host_SettingsLocked = false;

	Con_Printf( "TEST %s END pass=%d fail=%d skip=%d ms=%d\n", t.name, t.pass, t.fail, t.skip, (int)(( Sys_DoubleTime() - t.start ) * 1000.0 ));

	Q_snprintf( summary, sizeof( summary ), "%s: %d pass, %d fail, %d skip", t.name, t.pass, t.fail, t.skip );
	Cvar_Set( "test_summary", summary );
	Cvar_SetValue( "test_result", (float)t.firstFail );
	Cvar_SetValue( "test_serial", (float)++t.serial );
	t.active = false;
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

// fills the result cvars; returns false when the name is not a getter
static qboolean Test_Get( const char *name, int argc, const char **argv, testval_t *o )
{
	char	text[128];

	memset( o, 0, sizeof( *o ));

	if( !SV_TestGet( name, argc, argv, o ) && !CL_TestGet( name, argc, argv, o ) && !Test_EngineGet( name, argc, argv, o ))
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
	for( p = buf; *p && *argc < 4; )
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
	char		buf[128];
	const char	*argv[4];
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
		!Q_strcmp( s, "<=" ) || !Q_strcmp( s, ">=" ) || !Q_strcmp( s, "&" );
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
	t.waitKind = WAIT_NONE;
	t.start = Sys_DoubleTime();
	t.limit = TEST_DEFAULT_LIMIT / 1000.0;
	t.active = true;
	Host_SettingsLocked = true;	// the user's settings files are not touched while a test changes cvars

	Cvar_Set( "test_name", t.name );
	Con_Printf( "TEST %s BEGIN\n", t.name );
}

static void Test_End_f( void )
{
	Test_Finish();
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
	char		text[160], spec[96];
	const char	*argv[4];
	int		i, argc = 0;

	if( Cmd_Argc() < 2 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testget <name> [args]" );
		return;
	}
	spec[0] = 0;
	for( i = 1; i < Cmd_Argc() && argc < 4; i++ )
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
	const char	*op = "=", *want, *tolStr = NULL;
	char		text[160];
	int		a = 2, got, err;
	float		tol = 0.001f;
	qboolean	ok;

	if( Cmd_Argc() < 3 )
	{
		Test_Log( "FAIL", TEST_E_BAD_ARGS, "usage: testexpect <name> [op] <value> [tolerance]" );
		return;
	}
	if( Test_IsOp( Cmd_Argv( a )) && Cmd_Argc() > 3 )
		op = Cmd_Argv( a++ );
	want = Cmd_Argv( a++ );
	if( a < Cmd_Argc()) tolStr = Cmd_Argv( a );
	if( tolStr && Test_IsNumber( tolStr )) tol = Q_atof( tolStr );

	got = Test_Value( Cmd_Argv( 1 ), &o, &err );
	if( got == 0 )
	{
		Test_Log( "FAIL", TEST_E_UNKNOWN_GET, "no getter or cvar %s", Cmd_Argv( 1 ));
		return;
	}
	if( got < 0 )
	{
		Test_Log( "FAIL", err, "%s is not available now", Cmd_Argv( 1 ));
		return;
	}

	ok = Test_Compare( &o, op, want, tol );
	Test_FormatVal( &o, text, sizeof( text ));
	if( ok ) Test_Log( "PASS", TEST_OK, "%s %s %s (got %s)", Cmd_Argv( 1 ), op, want, text );
	else Test_Log( "FAIL", TEST_E_WRONG_VALUE, "%s expected %s %s, got %s", Cmd_Argv( 1 ), op, want, text );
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
	else Test_Log( "FAIL", TEST_E_BAD_ARGS, "testneeds menu | game [name|any] | device keyboard|mouse" );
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
		if(!(( *p >= 'a' && *p <= 'z' ) || ( *p >= 'A' && *p <= 'Z' ) || ( *p >= '0' && *p <= '9' ) || *p == '_' || *p == '-' || *p == '.' ))
		{
			Con_Printf( "TEST run: bad file name %s\n", Cmd_Argv( 1 ));
			return;
		}
	}
	Q_strncpy( name, Cmd_Argv( 1 ), sizeof( name ));
	if( !Q_stristr( name, ".cfg" )) Q_strncat( name, ".cfg", sizeof( name ));
	Q_snprintf( path, sizeof( path ), "D:\\tests\\%s", name );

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

	if( t.waitKind == WAIT_NONE ) return false;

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
Test_Frame

Once a frame, from Host_Frame: the frame rate, and the watchdog of the running test.
================
*/
void Test_Frame( void )
{
	double	now;

	if( !s_on ) return;

	now = Sys_DoubleTime();
	t.frames++;
	if( now - t.fpsStart >= 1.0 )
	{
		t.fps = (float)( t.frames / ( now - t.fpsStart ));
		t.frames = 0;
		t.fpsStart = now;
	}

	if( t.active && now - t.start > t.limit )
		Test_Abort( "FAIL", TEST_E_TIMEOUT, va( "test limit of %d s reached", (int)t.limit ));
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

	Cmd_AddCommand( "testbegin", Test_Begin_f, "start a test (the script's first line)" );
	Cmd_AddCommand( "testend", Test_End_f, "finish the test: restore cvars, write the summary" );
	Cmd_AddCommand( "testabort", Test_AbortCmd_f, "stop the test now" );
	Cmd_AddCommand( "testlimit", Test_Limit_f, "stop the test after this many ms" );
	Cmd_AddCommand( "testsave", Test_Save_f, "cvars to put back when the test ends" );
	Cmd_AddCommand( "testlog", Test_LogCmd_f, "testlog <PASS|FAIL|SKIP|INFO> <code> \"<text>\"" );
	Cmd_AddCommand( "testget", Test_Get_f, "read a value into test_val, test_x/y/z, test_str" );
	Cmd_AddCommand( "testexpect", Test_Expect_f, "compare a getter or cvar: testexpect <name> [op] <value> [tolerance]" );
	Cmd_AddCommand( "testset", Test_Set_f, "set a cvar (made if missing): testset <cvar> <value>" );
	Cmd_AddCommand( "testwait", Test_Wait_f, "hold the script back for this many ms" );
	Cmd_AddCommand( "testwaitfor", Test_WaitFor_f, "hold the script back until a condition holds: <name> [op] <value> <timeout ms>" );
	Cmd_AddCommand( "testneeds", Test_Needs_f, "skip the test unless: menu | game [name|any] | device keyboard|mouse" );
	Cmd_AddCommand( "testrun", Test_Run_f, "run D:\\tests\\<name>.cfg" );
}

#endif // _XBOX
