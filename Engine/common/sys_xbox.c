/*
sys_xbox.c - platform dependent code
Copyright (C) 2011 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "common.h"
#include "mathlib.h"

#ifdef _XBOX // Needed for gamepad call
#include "keydefs.h"
#include "client.h"
#include "gl_local.h"	// glState: the screen size for the mouse cursor
#endif

qboolean	error_on_exit = false;	// arg for exit();

/*
================
Sys_DoubleTime
================
*/
double Sys_DoubleTime( void )
{
#if 1 // MARTY - Better for a 1.4ghz modded Xbox, no need to patch the xbe
	static int starttime = 0;

	if ( !starttime )
		starttime = clock();

	return (clock()-starttime)*1.0/1024;
#else
	static LARGE_INTEGER	g_PerformanceFrequency;
	static LARGE_INTEGER	g_ClockStart;
	LARGE_INTEGER		CurrentTime;

	if( !g_PerformanceFrequency.QuadPart )
	{
		QueryPerformanceFrequency( &g_PerformanceFrequency );
		QueryPerformanceCounter( &g_ClockStart );
	}
	QueryPerformanceCounter( &CurrentTime );

	return (double)( CurrentTime.QuadPart - g_ClockStart.QuadPart ) / (double)( g_PerformanceFrequency.QuadPart );
#endif
}

/*
================
Sys_GetClipboardData

create buffer, that contain clipboard
================
*/
char *Sys_GetClipboardData( void )
{
	static char	*data = NULL;
#ifndef _XBOX // We can't copy/paste on Xbox obviously
	char		*cliptext;

	if( data )
	{
		// release previous cbd
		Z_Free( data );
		data = NULL;
	}

	if( OpenClipboard( NULL ) != 0 )
	{
		HANDLE	hClipboardData;

		if(( hClipboardData = GetClipboardData( CF_TEXT )) != 0 )
		{
			if(( cliptext = GlobalLock( hClipboardData )) != 0 ) 
			{
				data = Z_Malloc( GlobalSize( hClipboardData ) + 1 );
				Q_strcpy( data, cliptext );
				GlobalUnlock( hClipboardData );
			}
		}
		CloseClipboard();
	}
#endif
	return data;
}

/*
================
Sys_SetClipboardData

write screenshot into clipboard
================
*/
#ifndef _XBOX // We can't copy/paste on Xbox obviously
void Sys_SetClipboardData( const byte *buffer, size_t size )
{
	EmptyClipboard();

	if( OpenClipboard( NULL ) != 0 )
	{
		HGLOBAL hResult = GlobalAlloc( GMEM_MOVEABLE, size ); 
		byte *bufferCopy = (byte *)GlobalLock( hResult ); 

		memcpy( bufferCopy, buffer, size ); 
		GlobalUnlock( hResult ); 

		if( SetClipboardData( CF_DIB, hResult ) == NULL )
		{
			Con_Printf( S_ERROR "unable to write screenshot\n" );
			GlobalFree( hResult );
		}
		CloseClipboard();
	}
}
#endif

/*
================
Sys_Sleep

freeze application for some time
================
*/
void Sys_Sleep( int msec )
{
	msec = bound( 0, msec, 1000 );
	Sleep( msec );
}

/*
================
Sys_CreateDirectory
================
*/
#ifdef _XBOX
qboolean Sys_CreateDirectory(const char* strPath, LPSECURITY_ATTRIBUTES Attributes)
{
	return CreateDirectory(strPath, Attributes);
}
#endif

/*
================
Sys_GetCurrentUser

returns username for current profile
================
*/
char *Sys_GetCurrentUser( void )
{
	static string	sys_user_name;
	dword		size = sizeof( sys_user_name );

#ifndef _XBOX // MARTY - Let's just use default "player" on Xbox
	if( !sys_user_name[0] )
	{
		HINSTANCE	advapi32_dll = LoadLibrary( "advapi32.dll" );
		BOOL (_stdcall *pGetUserNameA)( LPSTR lpBuffer, LPDWORD nSize ) = NULL;
		if( advapi32_dll ) pGetUserNameA = (void *)GetProcAddress( advapi32_dll, "GetUserNameA" );
		if( pGetUserNameA) pGetUserNameA( sys_user_name, &size );
		if( advapi32_dll ) FreeLibrary( advapi32_dll ); // no need anymore...
		if( !sys_user_name[0] ) Q_strcpy( sys_user_name, "player" );
	}
#else
	Q_strcpy( sys_user_name, "player" );
#endif

	return sys_user_name;
}

/*
=================
Sys_GetMachineKey
=================
*/
#ifndef _XBOX
const char *Sys_GetMachineKey( int *nLength )
{
	HINSTANCE		rpcrt4_dll = LoadLibrary( "rpcrt4.dll" );
	RPC_STATUS	(_stdcall *pUuidCreateSequential)( UUID __RPC_FAR *Uuid ) = NULL;
	static byte	key[32];
	byte		mac[8];
	UUID		uuid;
	int		i;

	if( rpcrt4_dll ) pUuidCreateSequential = (void *)GetProcAddress( rpcrt4_dll, "UuidCreateSequential" );
	if( pUuidCreateSequential ) pUuidCreateSequential( &uuid );	// ask OS to create UUID
	if( rpcrt4_dll ) FreeLibrary( rpcrt4_dll ); // no need anymore...

	for( i = 2; i < 8; i++ ) // bytes 2 through 7 inclusive are MAC address
		mac[i-2] = uuid.Data4[i];

	Q_snprintf( key, sizeof( key ), "%02X-%02X-%02X-%02X-%02X-%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5] );

	if( nLength ) *nLength = Q_strlen( key );
	return key;
}
#endif

/*
=================
Sys_ShellExecute
=================
*/
void Sys_ShellExecute( const char *path, const char *parms, qboolean exit )
{
#ifndef _XBOX
	HINSTANCE	shell32_dll = LoadLibrary( "shell32.dll" );
	HINSTANCE (_stdcall *pShellExecuteA)( HWND hwnd, LPCSTR lpOp, LPCSTR lpFile, LPCSTR lpParam, LPCSTR lpDir, INT nShowCmd ) = NULL;
	if( shell32_dll ) pShellExecuteA = (void *)GetProcAddress( shell32_dll, "ShellExecuteA" );
	if( pShellExecuteA ) pShellExecuteA( NULL, "open", path, parms, NULL, SW_SHOW );
	if( shell32_dll ) FreeLibrary( shell32_dll ); // no need anymore...
#endif

	if( exit ) Sys_Quit();
}

/*
==================
Sys_ParseCommandLine

==================
*/
void Sys_ParseCommandLine( LPSTR lpCmdLine, qboolean uncensored )
{
	const char	*blank = "censored";
	static char	commandline[MAX_SYSPATH];
	int		i;

	host.argc = 1;
	host.argv[0] = "exe";

	Q_strncpy( commandline, lpCmdLine, Q_strlen( lpCmdLine ) + 1 );
	lpCmdLine = commandline; // to prevent modify original commandline

	while( *lpCmdLine && ( host.argc < MAX_NUM_ARGVS ))
	{
		while( *lpCmdLine && *lpCmdLine <= ' ' )
			lpCmdLine++;
		if( !*lpCmdLine ) break;

		if( *lpCmdLine == '\"' )
		{
			// quoted string
			lpCmdLine++;
			host.argv[host.argc] = lpCmdLine;
			host.argc++;
			while( *lpCmdLine && ( *lpCmdLine != '\"' ))
				lpCmdLine++;
		}
		else
		{
			// unquoted word
			host.argv[host.argc] = lpCmdLine;
			host.argc++;
			while( *lpCmdLine && *lpCmdLine > ' ')
				lpCmdLine++;
		}

		if( *lpCmdLine )
		{
			*lpCmdLine = 0;
			lpCmdLine++;
		}
	}

	if( uncensored || !host.change_game )
		return;

	for( i = 0; i < host.argc; i++ )
	{
		// we wan't return to first game
		if( !Q_stricmp( "-game", host.argv[i] )) host.argv[i] = (char *)blank;
		// probably it's timewaster, because engine rejected second change
		if( !Q_stricmp( "+game", host.argv[i] )) host.argv[i] = (char *)blank;
		// you sure what is map exists in new game?
		if( !Q_stricmp( "+map", host.argv[i] )) host.argv[i] = (char *)blank;
		// just stupid action
		if( !Q_stricmp( "+load", host.argv[i] )) host.argv[i] = (char *)blank;
		// changelevel beetwen games? wow it's great idea!
		if( !Q_stricmp( "+changelevel", host.argv[i] )) host.argv[i] = (char *)blank;
	}
}

/*
==================
Sys_MergeCommandLine

==================
*/
#ifndef _XBOX
void Sys_MergeCommandLine( LPSTR lpCmdLine )
{
	static char	commandline[MAX_SYSPATH];

	if( !host.change_game ) return;

	Q_strncpy( commandline, lpCmdLine, Q_strlen( lpCmdLine ) + 1 );
	lpCmdLine = commandline; // to prevent modify original commandline

	while( *lpCmdLine && ( host.argc < MAX_NUM_ARGVS ))
	{
		while( *lpCmdLine && *lpCmdLine <= ' ' )
			lpCmdLine++;
		if( !*lpCmdLine ) break;

		if( *lpCmdLine == '\"' )
		{
			// quoted string
			lpCmdLine++;
			host.argv[host.argc] = lpCmdLine;
			host.argc++;
			while( *lpCmdLine && ( *lpCmdLine != '\"' ))
				lpCmdLine++;
		}
		else
		{
			// unquoted word
			host.argv[host.argc] = lpCmdLine;
			host.argc++;
			while( *lpCmdLine && *lpCmdLine > ' ')
				lpCmdLine++;
		}

		if( *lpCmdLine )
		{
			*lpCmdLine = 0;
			lpCmdLine++;
		}
	}
}
#endif

/*
================
Sys_CheckParm

Returns the position (1 to argc-1) in the program's argument list
where the given parameter apears, or 0 if not present
================
*/
int Sys_CheckParm( const char *parm )
{
	int	i;

	for( i = 1; i < host.argc; i++ )
	{
		if( !host.argv[i] )
			continue;

		if( !Q_stricmp( parm, host.argv[i] ))
			return i;
	}
	return 0;
}

/*
================
Sys_GetParmFromCmdLine

Returns the argument for specified parm
================
*/
qboolean _Sys_GetParmFromCmdLine( char *parm, char *out, size_t size )
{
	int	argc = Sys_CheckParm( parm );

	if( !argc || !out || !host.argv[argc + 1] )
		return false;

	Q_strncpy( out, host.argv[argc+1], size );

	return true;
}

#ifdef _XBOX
// "quitgame" (the main menu's Quit game): the command only asks, and the input loop below does the full shutdown (Sys_Quit),
// not the command buffer: a shutdown from inside a command frees the menu that is still running it
static qboolean sys_quitAsked;

static void Sys_QuitGame_f( void )
{
	sys_quitAsked = true;
}
#endif

void Sys_SendKeyEvents( void )
{
#ifdef _XBOX
	XBGamepadButtons_t XBGamepadButton;

	int i;

	if( sys_quitAsked )
	{
		Con_Printf( "quit: asked for by the Quit game menu entry\n" );
		Sys_Quit();
	}
	for(i = 0; i <= 15; i++) //check all the buttons
	{
		if(clgame.dllFuncs.IN_XBoxGamepadButtons(&XBGamepadButton, i))
		{
			Key_Event(XBGamepadButton.iKey, XBGamepadButton.iButtonDown);
		}
	}

	{
		// USB keyboard (Client/client/xbox/xbkbm.cpp): the key, then the typed character, as on the PC
		int key, down, ch;

		while( clgame.dllFuncs.IN_XBoxKeyboardEvent( &key, &down, &ch ))
		{
			if( key ) Key_Event( key, down );
			if( ch ) CL_CharEvent( ch );
		}
	}

	{
		// USB mouse in a menu: it moves the menu cursor (in the game the view takes the movement, see inputw32.cpp)
		static int mx = -1, my;
		int dx, dy;

		if( cls.key_dest == key_menu )
		{
			clgame.dllFuncs.IN_XBoxMouseDelta( &dx, &dy );

			if( dx || dy )
			{
				if( mx < 0 )
				{
					mx = glState.width >> 1;
					my = glState.height >> 1;
				}

				mx = bound( 0, mx + dx * 2, glState.width - 1 );
				my = bound( 0, my + dy * 2, glState.height - 1 );
				UI_MouseMove( mx, my );
			}
		}
	}
#else // Win32
	MSG	msg;

	while( PeekMessage( &msg, NULL, 0, 0, PM_NOREMOVE ))
	{
		if( !GetMessage( &msg, NULL, 0, 0 ))
			Sys_Quit ();

      		TranslateMessage( &msg );
      		DispatchMessage( &msg );
	}
#endif
}

//=======================================================================
//			DLL'S MANAGER SYSTEM
//=======================================================================
#ifndef _HARDLINKED
qboolean Sys_LoadLibrary( dll_info_t *dll )
{
	const dllfunc_t	*func;
	string		errorstring;

	// check errors
	if( !dll ) return false;	// invalid desc
	if( dll->link ) return true;	// already loaded

	if( !dll->name || !*dll->name )
		return false; // nothing to load

	Con_Reportf( "Sys_LoadLibrary: Loading %s", dll->name );

	if( dll->fcts ) 
	{
		// lookup export table
		for( func = dll->fcts; func && func->name != NULL; func++ )
			*func->func = NULL;
	}

	if( !dll->link ) dll->link = LoadLibrary ( dll->name ); // environment pathes

	// no DLL found
	if( !dll->link ) 
	{
		Q_snprintf( errorstring, sizeof( errorstring ), "Sys_LoadLibrary: couldn't load %s\n", dll->name );
		goto error;
	}

	// Get the function adresses
	for( func = dll->fcts; func && func->name != NULL; func++ )
	{
		if( !( *func->func = Sys_GetProcAddress( dll, func->name )))
		{
			Q_snprintf( errorstring, sizeof( errorstring ), "Sys_LoadLibrary: %s missing or invalid function (%s)\n", dll->name, func->name );
			goto error;
		}
	}
          Con_Reportf( " - ok\n" );

	return true;
error:
	Con_Reportf( " - failed\n" );
	Sys_FreeLibrary( dll ); // trying to free 
	if( dll->crash ) Sys_Error( errorstring );
	else Con_DPrintf( "%s%s", S_ERROR, errorstring );			

	return false;
}

void* Sys_GetProcAddress( dll_info_t *dll, const char* name )
{
	if( !dll || !dll->link ) // invalid desc
		return NULL;

	return (void *)GetProcAddress( dll->link, name );
}
#endif

qboolean Sys_FreeLibrary( dll_info_t *dll )
{
#ifndef _HARDLINKED
	// invalid desc or alredy freed
	if( !dll || !dll->link )
		return false;

	if( host.status == HOST_CRASHED )
	{
		// we need to hold down all modules, while MSVC can find error
		Con_Reportf( "Sys_FreeLibrary: hold %s for debugging\n", dll->name );
		return false;
	}
	else Con_Reportf( "Sys_FreeLibrary: Unloading %s\n", dll->name );

	FreeLibrary( dll->link );
#endif
	dll->link = NULL;

	return true;
}

/*
================
Sys_WaitForQuit

wait for 'Esc' key will be hit
================
*/
#ifndef _XBOX
void Sys_WaitForQuit( void )
{
	MSG	msg;

	Con_RegisterHotkeys();		

	msg.message = 0;

	// wait for the user to quit
	while( msg.message != WM_QUIT )
	{
		if( PeekMessage( &msg, 0, 0, 0, PM_REMOVE ))
		{
			TranslateMessage( &msg );
			DispatchMessage( &msg );
		} 
		else Sys_Sleep( 20 );
	}
}
#endif

#ifndef _XBOX
long _stdcall Sys_Crash( PEXCEPTION_POINTERS pInfo )
{
	// save config
	if( host.status != HOST_CRASHED )
	{
		// check to avoid recursive call
		error_on_exit = true;
		host.crashed = true;

		if( host.type == HOST_NORMAL )
			CL_Crashed(); // tell client about crash
		else host.status = HOST_CRASHED;

		Con_Printf( "unhandled exception: %p at address %p\n", pInfo->ExceptionRecord->ExceptionAddress, pInfo->ExceptionRecord->ExceptionCode );

		if( !host_developer.value )
		{
			// for non-development mode
			Sys_Quit();
			return EXCEPTION_CONTINUE_EXECUTION;
		}

		// all other states keep unchanged to let debugger find bug
		Con_DestroyConsole();
	}

	if( host.oldFilter )
		return host.oldFilter( pInfo );
	return EXCEPTION_CONTINUE_EXECUTION;
}
#endif

/*
================
Sys_Error

NOTE: we must prepare engine to shutdown
before call this
================
*/
void Sys_Error( const char *error, ... )
{
	va_list	argptr;
	char	text[MAX_SYSPATH];

	if( host.status == HOST_ERR_FATAL )
		return; // don't multiple executes

	// make sure what console received last message
	if( host.change_game ) Sys_Sleep( 200 );

	error_on_exit = true;
	host.status = HOST_ERR_FATAL;
	va_start( argptr, error );
	Q_vsprintf( text, error, argptr );
	va_end( argptr );

#ifdef _XBOX
	OutputDebugString( text );
	Sys_PrintLog( "\nFATAL ERROR: " );
	Sys_PrintLog( text );
	Sys_PrintLog( "\n" );
	if( Sys_LogEnabled( ))
		Sys_MemReport( "fatal error" ); // what was using the memory when we ran out
#else
	SV_SysError( text );

	if( host.type == HOST_NORMAL )
	{
		if( host.hWnd ) ShowWindow( host.hWnd, SW_HIDE );
	}

	if( host_developer.value )
	{
		Con_ShowConsole( true );
		Con_DisableInput();	// disable input line for dedicated server
		Sys_Print( text );	// print error message
		Sys_WaitForQuit();
	}
	else
	{
		Con_ShowConsole( false );
		MSGBOX( text );
	}
#endif

	Sys_Quit();
}

/*
================
Sys_Quit
================
*/
void Sys_Quit( void )
{
#ifdef _XBOX
	LD_LAUNCH_DASHBOARD LaunchData = { XLD_LAUNCH_DASHBOARD_MAIN_MENU };

	Con_Printf( "Sys_Quit: leaving for the dashboard\n" );
	Sys_LogFlushAlways();
	Host_Shutdown();	
	Sys_CloseLog();
	XLaunchNewImage( NULL, (LAUNCH_DATA*)&LaunchData );
#else
	Host_Shutdown();
	exit( error_on_exit );
#endif
}

#ifdef _XBOX
/*
================
The game selector

The Xbox has no command line, and the engine can not be restarted inside the running XBE, so choosing another game
starts the XBE again: the game folder travels as launch data and is also kept in T:\lastgame.txt, so the next
power on starts the same game. The launch data wins, then the saved name, then valve.
================
*/
#define XBOX_GAME_MAGIC	0x58484C47	// "GLHX"

typedef struct
{
	DWORD	magic;
	char	game[64];
} xbox_gamelaunch_t;

static qboolean Sys_XboxGameNameOk( const char *s )
{
	int	i, len = Q_strlen( s );

	if( len < 1 || len > 40 ) return false;
	for( i = 0; i < len; i++ )
		if( !( isalnum(( unsigned char )s[i] ) || s[i] == '_' || s[i] == '-' || s[i] == ' ' || s[i] == '.' ))
			return false;
	return true;
}

static void Sys_XboxSaveLastGame( const char *game )
{
	FILE	*f = fopen( "T:\\lastgame.txt", "wb" );

	if( !f ) { Con_Printf( "game selector: can't write T:\\lastgame.txt\n" ); return; }
	fwrite( game, 1, Q_strlen( game ), f );
	fclose( f );
}

qboolean Sys_XboxChosenGame( char *out, int size )
{
	static qboolean	checked = false;
	static char	chosen[64], source[24];

	if( !checked )
	{
		LAUNCH_DATA	ld;
		DWORD		type = 0;

		checked = true;
		chosen[0] = source[0] = 0;

		if( XGetLaunchInfo( &type, &ld ) == ERROR_SUCCESS )
		{
			const xbox_gamelaunch_t	*g = (const xbox_gamelaunch_t *)&ld;

			if( g->magic == XBOX_GAME_MAGIC && memchr( g->game, 0, sizeof( g->game )) && Sys_XboxGameNameOk( g->game ))
			{
				Q_strncpy( chosen, g->game, sizeof( chosen ));
				Q_strncpy( source, "launch data", sizeof( source ));
			}
		}

		if( !chosen[0] )
		{
			FILE	*f = fopen( "T:\\lastgame.txt", "rb" );

			if( f )
			{
				char	line[64] = { 0 };
				int	n = (int)fread( line, 1, sizeof( line ) - 1, f ), j;

				fclose( f );
				for( j = 0; j < n; j++ )
					if( line[j] == 13 || line[j] == 10 ) { line[j] = 0; break; }
				if( Sys_XboxGameNameOk( line ))
				{
					Q_strncpy( chosen, line, sizeof( chosen ));
					Q_strncpy( source, "last game", sizeof( source ));
				}
			}
		}

		// a folder that is gone (removed since the game was last run) must not stop the start: use the default game
		if( chosen[0] )
		{
			char	path[96];
			DWORD	attr;

			Q_snprintf( path, sizeof( path ), "D:\\%s", chosen );
			attr = GetFileAttributes( path );

			if( attr == (DWORD)-1 || !FBitSet( attr, FILE_ATTRIBUTE_DIRECTORY ))
			{
				Con_Printf( "game selector: the folder \"%s\" (%s) does not exist, starting the default game\n", chosen, source );
				chosen[0] = source[0] = 0;
			}
		}
	}

	if( !chosen[0] ) return false;
	Q_strncpy( out, chosen, size );
	Con_Printf( "game selector: starting game folder \"%s\" (%s)\n", chosen, source );
	return true;
}

void Sys_XboxChangeGame( const char *game )
{
	LAUNCH_DATA	ld;
	xbox_gamelaunch_t	*g = (xbox_gamelaunch_t *)&ld;
	char		image[MAX_PATH];
	WIN32_FIND_DATA	fd;
	HANDLE		h;

	if( !game || !Sys_XboxGameNameOk( game ))
	{
		Con_Printf( S_ERROR "game selector: bad game folder name\n" );
		return;
	}

	memset( &ld, 0, sizeof( ld ));
	g->magic = XBOX_GAME_MAGIC;
	Q_strncpy( g->game, game, sizeof( g->game ));
	Sys_XboxSaveLastGame( game );

	// this XBE again: default.xbe, or the one XBE in the folder
	Q_strncpy( image, "D:\\default.xbe", sizeof( image ));
	if( GetFileAttributes( image ) == (DWORD)-1 )
	{
		h = FindFirstFile( "D:\\*.xbe", &fd );
		if( h != INVALID_HANDLE_VALUE )
		{
			Q_snprintf( image, sizeof( image ), "D:\\%s", fd.cFileName );
			FindClose( h );
		}
	}

	Con_Printf( "game selector: starting %s again with game folder \"%s\"\n", image, game );
	// no Host_Shutdown: this runs from inside the menu code, which a shutdown would unload while it is still running,
	// and the launch replaces the whole process anyway. The settings are written, the log is closed.
	Host_WriteConfig();
	Sys_CloseLog();
	XLaunchNewImage( image, &ld );

	// still here: the launch did not work. The choice is saved, so go to the dashboard and start again from there
	{
		LD_LAUNCH_DASHBOARD	dash = { XLD_LAUNCH_DASHBOARD_MAIN_MENU };
		XLaunchNewImage( NULL, (LAUNCH_DATA *)&dash );
	}
}
#endif

#ifdef _XBOX
/*
================
Xbox log file

Two ways to start it:
 - D:\enable_log.txt exists: logs to D:\halflifex.log from the start (D: = the folder the .xbe was started
   from; writable when run from the hard drive).
 - the Cheats menu "Log to" control (logto command): the hard drive, or a memory card in a controller slot.
   That is what an ISO needs, since D: can't be written there. The log goes in a "Half-LifeX log" save on the
   card. It starts when the menu is left and the device can't be changed afterwards.
Each line is prefixed with free physical memory in KB, and every write is forced to disk so the log survives
a freeze. The card needs 3 MB free; the log stops at 2.75 MB (a running byte count, no free space polling).
================
*/
#define XBOX_LOG_TRIGGER	"D:\\enable_log.txt"
#define XBOX_LOG_FILE	"D:\\halflifex.log"

#define LOG_DEV_NONE	0
#define LOG_DEV_HDD		1
#define LOG_DEV_CARD0	2	// a card is 2 + port * 2 + slot: 1A = 2, 1B = 3, 2A = 4 ... 4B = 9
#define LOG_DEV_COUNT	10
#define LOG_RESERVE_KB	3072	// free space a card needs to start logging
#define LOG_CAP_BYTES	( 2816 * 1024 )	// a card log stops here, so it always fits what was checked

static int	s_logDev = LOG_DEV_NONE;	// where the log goes (stays set after it stopped, the menu shows that)
static unsigned int	s_logBytes = 0;	// bytes written to a card log
static qboolean	s_logFull = false;

static HANDLE	s_hLogFile = INVALID_HANDLE_VALUE;
static qboolean	s_logAtLineStart = true;
static qboolean	s_logFlushAlways = false;	// set once a shutdown starts: see Sys_LogFlushAlways
static unsigned int	s_minFreeKB = 0xFFFFFFFF;	// lowest free memory on any line written to the log

// the loading code prints a lot, so this samples memory densely while a level loads (maptour uses it)
void Sys_MemMinReset( void )
{
	s_minFreeKB = 0xFFFFFFFF;
}

unsigned int Sys_MemMinKB( void )
{
	return s_minFreeKB;
}

// D:\enable_cheats.txt: switches the cheats menu on (and sv_cheats, so give / impulse 101 work on every level)
qboolean Sys_CheatsFileExists( void )
{
	return GetFileAttributes( "D:\\enable_cheats.txt" ) != (DWORD)-1;
}

qboolean Sys_LogEnabled( void )
{
	return ( s_hLogFile != INVALID_HANDLE_VALUE );
}

static const char *Sys_LogDevName( int dev )
{
	static char	name[4];

	if( dev == LOG_DEV_HDD ) return "HDD";
	if( dev < LOG_DEV_CARD0 || dev >= LOG_DEV_COUNT ) return "None";

	name[0] = '1' + ( dev - LOG_DEV_CARD0 ) / 2;
	name[1] = 'A' + ( dev - LOG_DEV_CARD0 ) % 2;
	name[2] = 0;
	return name;
}

// D: can be written when the game runs from the hard drive, not from a disc image
static qboolean Sys_LogHddWritable( void )
{
	HANDLE	h;

	if( s_logDev == LOG_DEV_HDD )
		return true;

	h = CreateFile( "D:\\logprobe.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;

	CloseHandle( h );
	return true;
}

// bit n set: device n can be chosen. Once logging, only the device in use.
static unsigned int Sys_LogAvailMask( void )
{
	unsigned int	mask = 1 << LOG_DEV_NONE;
	DWORD		devs;
	int		port, slot;

	if( s_logDev != LOG_DEV_NONE )
		return 1 << s_logDev;

	if( Sys_LogHddWritable( ))
		mask |= 1 << LOG_DEV_HDD;

	devs = XGetDevices( XDEVICE_TYPE_MEMORY_UNIT );

	for( port = 0; port < 4; port++ )
	{
		for( slot = 0; slot < 2; slot++ )
		{
			if( devs & ( 1 << ( port + slot * 16 )))
				mask |= 1 << ( LOG_DEV_CARD0 + port * 2 + slot );
		}
	}

	return mask;
}

// what the Cheats menu reads
static void Sys_LogPublish( void )
{
	Cvar_SetValue( "xbox_logdev", (float)s_logDev );
	Cvar_SetValue( "xbox_logfull", s_logFull ? 1.0f : 0.0f );
	Cvar_SetValue( "xbox_logavail", (float)Sys_LogAvailMask( ));
}

static void Sys_LogHeader( const char *extra )
{
	MEMORYSTATUS	stat;
	char		header[384];

	stat.dwLength = sizeof( stat );
	GlobalMemoryStatus( &stat );
	Q_snprintf( header, sizeof( header ), "==== Half-LifeX log: %u KB physical memory total, %u KB free ====\n"
		"(build " __DATE__ " " __TIME__ "; each line starts with free physical memory in KB)\n"
		"log device: %s%s\n",
		stat.dwTotalPhys / 1024, stat.dwAvailPhys / 1024, Sys_LogDevName( s_logDev ), extra );
	Sys_PrintLog( header );
}

static qboolean Sys_LogOpen( const char *path, int dev, const char *extra )
{
	s_hLogFile = CreateFile( path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH, NULL );

	if( s_hLogFile == INVALID_HANDLE_VALUE )
		return false;

	s_logDev = dev;
	s_logBytes = 0;
	s_logFull = false;
	s_logAtLineStart = true;
	Sys_LogHeader( extra );
	return true;
}

// enable_log.txt may name a memory card: "1A", "1-A", "2 b" ... (controller port 1 to 4, slot A or B). Empty or anything
// else: the log goes to D:\halflifex.log. Returns the log device of the card, or 0.
static int s_autoCardDev = LOG_DEV_NONE;	// a card named in enable_log.txt that still has to be started
static DWORD s_autoCardStart = 0;

static int Sys_LogReadCardSpec( void )
{
	char	buf[64];
	DWORD	got = 0;
	HANDLE	h = CreateFile( XBOX_LOG_TRIGGER, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	int	i;

	if( h == INVALID_HANDLE_VALUE )
		return LOG_DEV_NONE;

	if( !ReadFile( h, buf, sizeof( buf ) - 1, &got, NULL ))
		got = 0;
	CloseHandle( h );
	buf[got] = 0;

	for( i = 0; buf[i]; i++ )
	{
		int	j = i + 1, slot;

		if( buf[i] < '1' || buf[i] > '4' )
			continue;

		while( buf[j] == '-' || buf[j] == ' ' || buf[j] == '\t' )
			j++;

		if( buf[j] == 'A' || buf[j] == 'a' ) slot = 0;
		else if( buf[j] == 'B' || buf[j] == 'b' ) slot = 1;
		else continue;

		return LOG_DEV_CARD0 + ( buf[i] - '1' ) * 2 + slot;
	}

	return LOG_DEV_NONE;
}

void Sys_InitLog( void )
{
	if( s_hLogFile != INVALID_HANDLE_VALUE )
		return;

	if( GetFileAttributes( XBOX_LOG_TRIGGER ) == (DWORD)-1 )
		return; // logging not requested

	s_autoCardDev = Sys_LogReadCardSpec();

	if( s_autoCardDev != LOG_DEV_NONE )
		return; // a card: the controllers are not set up yet, Sys_LogAutoStart starts it from the frame loop

	Sys_LogOpen( XBOX_LOG_FILE, LOG_DEV_HDD, "" );
}

static DWORD Sys_LogFileSize( const char *path )
{
	WIN32_FIND_DATA	fd;
	HANDLE		h = FindFirstFile( path, &fd );

	if( h == INVALID_HANDLE_VALUE )
		return 0;

	FindClose( h );
	return fd.nFileSizeLow;
}

// Starts the log on a memory card: needs 3 MB free, counting our own old logs as free since they are
// deleted to make room. Returns false and fills err when it can't.
static qboolean s_logCardFatal = false;	// the last Sys_LogStartCard failure will not go away by trying again (no room)

static qboolean Sys_LogStartCard( int dev, char *err, int errSize )
{
	int		port = ( dev - LOG_DEV_CARD0 ) / 2, slot = ( dev - LOG_DEV_CARD0 ) % 2;
	char		drive = 0, root[8], dir[MAX_PATH], path[MAX_PATH], oldPath[MAX_PATH], extra[160];
	ULARGE_INTEGER	avail, total, totalFree;
	DWORD		t0, ms, freeKB, size, oldSize;
	int		len;
	qboolean		deleted = false;
	DWORD		mountRc, ins, rem;

	// the system learns of a card being plugged in through this call
	XGetDeviceChanges( XDEVICE_TYPE_MEMORY_UNIT, &ins, &rem );

	mountRc = XMountMU( port, slot, &drive );

	// 85 (already assigned): the card was mounted by an earlier try, the drive letter is still given
	if(( mountRc != ERROR_SUCCESS && mountRc != 85 ) || !drive )
	{
		Q_snprintf( err, errSize, "Card %s could not be opened (error %u, drive %c)", Sys_LogDevName( dev ), mountRc, drive ? drive : '-' );
		return false;
	}

	Q_snprintf( root, sizeof( root ), "%c:\\", drive );

	t0 = GetTickCount();
	if( !GetDiskFreeSpaceEx( root, &avail, &total, &totalFree ))
	{
		Q_snprintf( err, errSize, "Card %s: free space unknown", Sys_LogDevName( dev ));
		return false;
	}
	ms = GetTickCount() - t0;
	freeKB = (DWORD)( avail.QuadPart / 1024 );

	if( XCreateSaveGame( root, L"Half-LifeX log", OPEN_ALWAYS, 0, dir, sizeof( dir )) != ERROR_SUCCESS )
	{
		Q_snprintf( err, errSize, "Card %s: can't create the log folder", Sys_LogDevName( dev ));
		return false;
	}

	len = Q_strlen( dir );
	if( len > 0 && dir[len - 1] != '\\' && len < MAX_PATH - 24 )
	{
		dir[len++] = '\\';
		dir[len] = 0;
	}
	Q_snprintf( path, sizeof( path ), "%shalflifex.log", dir );
	Q_snprintf( oldPath, sizeof( oldPath ), "%shalflifex.old.log", dir );

	size = Sys_LogFileSize( path );
	oldSize = Sys_LogFileSize( oldPath );

	if( freeKB >= LOG_RESERVE_KB )
	{
		// keep the last run as halflifex.old.log
		DeleteFile( oldPath );
		MoveFile( path, oldPath );
	}
	else if( freeKB + ( size + oldSize ) / 1024 >= LOG_RESERVE_KB )
	{
		DeleteFile( oldPath );
		DeleteFile( path );
		deleted = true;
	}
	else
	{
		Q_snprintf( err, errSize, "Card %s has only %u KB free, %u KB needed", Sys_LogDevName( dev ), freeKB, LOG_RESERVE_KB );
		s_logCardFatal = true;
		return false;
	}

	Q_snprintf( extra, sizeof( extra ), " (%u KB free before, free space check took %u ms%s)", freeKB, ms,
		deleted ? ", the old log was deleted to make room" : "" );

	if( !Sys_LogOpen( path, dev, extra ))
	{
		Q_snprintf( err, errSize, "Card %s: can't create the log file", Sys_LogDevName( dev ));
		return false;
	}

	if( deleted )
		CL_CenterPrint( "Old log deleted to make room on the card", 0.25f );

	return true;
}

// the Cheats menu, "Log to": logto <device>, 2 .. 9 are the cards 1A .. 4B
static void Sys_LogTo_f( void )
{
	char	err[96];
	int	dev;

	if( Cmd_Argc() < 2 )
	{
		Con_Printf( "usage: logto <1 = hard drive, 2 .. 9 = card 1A, 1B, 2A, 2B, 3A, 3B, 4A, 4B>\n" );
		return;
	}

	dev = Q_atoi( Cmd_Argv( 1 ));

	if( dev <= LOG_DEV_NONE || dev >= LOG_DEV_COUNT )
		return;

	if( s_logDev != LOG_DEV_NONE )
		return; // already logging: the device can't change

	err[0] = 0;

	if( dev == LOG_DEV_HDD )
	{
		if( !Sys_LogHddWritable( ) || !Sys_LogOpen( XBOX_LOG_FILE, LOG_DEV_HDD, "" ))
			Q_strncpy( err, "The hard drive can't be written", sizeof( err ));
	}
	else if( !( Sys_LogAvailMask( ) & ( 1 << dev )))
		Q_snprintf( err, sizeof( err ), "No memory card in %s", Sys_LogDevName( dev ));
	else Sys_LogStartCard( dev, err, sizeof( err ));

	if( err[0] )
	{
		Con_Printf( "logto: %s\n", err );
		CL_CenterPrint( err, 0.25f );
		Cvar_Set( "xbox_logstatus", err );
	}
	else Cbuf_AddText( "memreport\n" ); // a log that starts late needs the memory state

	Sys_LogPublish();
}

// A card named in enable_log.txt: the memory units only show up some frames after the controllers start, so this
// is called every frame until the card is there (or 15 seconds have passed). What was printed before is not in the log.
// what happened, also in T:\logauto.txt (the hard drive's settings folder, always writable) so it can be read over FTP
static void Sys_LogAutoMsg( const char *msg )
{
	static qboolean	first = true;
	HANDLE		h;
	DWORD		written;
	char		line[160];
	int		len;

	Con_Printf( "enable_log.txt: %s\n", msg );
	CL_CenterPrint( msg, 0.25f );
	Cvar_Set( "xbox_logstatus", msg ); // the main menu shows it

	len = Q_snprintf( line, sizeof( line ), "%6u ms: %s\r\n", GetTickCount() - s_autoCardStart, msg );
	h = CreateFile( "T:\\logauto.txt", GENERIC_WRITE, 0, NULL, first ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h != INVALID_HANDLE_VALUE )
	{
		SetFilePointer( h, 0, NULL, FILE_END );
		WriteFile( h, line, len, &written, NULL );
		CloseHandle( h );
		first = false;
	}
}

static void Sys_LogAutoOk( void )
{
	Sys_LogAutoMsg( va( "logging to memory card %s", Sys_LogDevName( s_autoCardDev )));
	Cbuf_AddText( "memreport\n" );
}

void Sys_LogAutoStart( void )
{
	static char	lastErr[96];
	static DWORD	lastTry = 0;
	char		err[96];
	int		port, slot;
	DWORD		devs;

	if( s_autoCardDev == LOG_DEV_NONE )
		return;

	if( s_autoCardStart == 0 )
	{
		s_autoCardStart = GetTickCount();
		Sys_LogAutoMsg( va( "waiting for memory card %s", Sys_LogDevName( s_autoCardDev )));
	}

	if( GetTickCount() - lastTry < 500 )
		return; // a try twice a second is plenty

	lastTry = GetTickCount();
	port = ( s_autoCardDev - LOG_DEV_CARD0 ) / 2;
	slot = ( s_autoCardDev - LOG_DEV_CARD0 ) % 2;
	err[0] = 0;
	devs = XGetDevices( XDEVICE_TYPE_MEMORY_UNIT );

	if( devs & ( 1 << ( port + slot * 16 )))
	{
		if( Sys_LogStartCard( s_autoCardDev, err, sizeof( err )))
		{
			Sys_LogAutoOk();
			s_autoCardDev = LOG_DEV_NONE;
			Sys_LogPublish();
			return;
		}

		if( s_logCardFatal )
		{
			Sys_LogAutoMsg( err );
			s_autoCardDev = LOG_DEV_NONE;
			Sys_LogPublish();
			return;
		}

		if( Q_strcmp( err, lastErr ))
		{
			Q_strncpy( lastErr, err, sizeof( lastErr ));
			Sys_LogAutoMsg( err ); // a card that is not ready yet: tried again below
		}
	}

	if( GetTickCount() - s_autoCardStart > 15000 )
	{
		Sys_LogAutoMsg( lastErr[0] ? va( "gave up: %s", lastErr )
			: va( "gave up: no memory card in %s (devices %08X)", Sys_LogDevName( s_autoCardDev ), devs ));
		s_autoCardDev = LOG_DEV_NONE;
		Sys_LogPublish();
	}
}

static void Sys_LogScan_f( void )
{
	Sys_LogPublish();
}

void Sys_LogInit( void )
{
	Cvar_Get( "xbox_logdev", "0", 0, "where the log goes: 0 none, 1 hard drive, 2 .. 9 cards 1A .. 4B" );
	Cvar_Get( "xbox_logstatus", "", 0, "why the log is not running, shown at the bottom of the main menu" );
	Cvar_Get( "xbox_logfull", "0", 0, "1 when a card log stopped because the card is full" );
	Cvar_Get( "xbox_logavail", "1", 0, "bit mask of the log devices that can be chosen" );
	Cmd_AddCommand( "logto", Sys_LogTo_f, "start logging on a device (see the Cheats menu)" );
	Cmd_AddCommand( "quitgame", Sys_QuitGame_f, "leave the game for the dashboard (the full shutdown, from the input loop)" );
	Cmd_AddCommand( "logscan", Sys_LogScan_f, "look for memory cards (updates xbox_logavail)" );
	Sys_LogPublish();
}

void Sys_CloseLog( void )
{
	if( s_hLogFile == INVALID_HANDLE_VALUE )
		return;

	Sys_PrintLog( "==== log closed ====\n" );
	CloseHandle( s_hLogFile );
	s_hLogFile = INVALID_HANDLE_VALUE;
}

// a card log reached its limit or a write failed: say so in the log, in the game and in the menu
static void Sys_LogStopFull( const char *why )
{
	char	msg[96];
	DWORD	written;

	Q_snprintf( msg, sizeof( msg ), "==== log stopped: %s ====\r\n", why );
	WriteFile( s_hLogFile, msg, Q_strlen( msg ), &written, NULL );
	CloseHandle( s_hLogFile );
	s_hLogFile = INVALID_HANDLE_VALUE;
	s_logFull = true;

	Q_snprintf( msg, sizeof( msg ), "Log stopped: card %s is full", Sys_LogDevName( s_logDev ));
	CL_CenterPrint( msg, 0.25f );
	Cvar_SetValue( "xbox_logfull", 1.0f );
}

static DWORD s_lastLogFlush = 0;

void Sys_PrintLog( const char *pMsg )
{
	static char	out[MAX_PRINT_MSG];
	MEMORYSTATUS	stat;
	DWORD		written;
	int		len = 0;

	if( s_hLogFile == INVALID_HANDLE_VALUE || !pMsg )
		return;

	stat.dwLength = sizeof( stat );
	GlobalMemoryStatus( &stat );

	if( stat.dwAvailPhys / 1024 < s_minFreeKB )
		s_minFreeKB = stat.dwAvailPhys / 1024;

	while( *pMsg && len < (int)sizeof( out ) - 32 )
	{
		if( s_logAtLineStart )
		{
			len += Q_snprintf( out + len, sizeof( out ) - len, "[%6u] ", stat.dwAvailPhys / 1024 );
			s_logAtLineStart = false;
		}

		if( IsColorString( pMsg ))
		{
			pMsg += 2; // skip color prefix
			continue;
		}

		if( *pMsg == '\n' )
		{
			out[len++] = '\r';
			s_logAtLineStart = true;
		}

		if( *pMsg != '\r' )
			out[len++] = *pMsg;
		pMsg++;
	}

	if( len > 0 )
	{
		qboolean	card = ( s_logDev >= LOG_DEV_CARD0 );

		if( card && s_logBytes + len + 64 > LOG_CAP_BYTES )
		{
			Sys_LogStopFull( "size limit" );
			return;
		}

		if( !WriteFile( s_hLogFile, out, len, &written, NULL ) || written != (DWORD)len )
		{
			if( card ) Sys_LogStopFull( "write failed" );
			return;
		}

		s_logBytes += len;

		// A flush after every line made the game stutter: the hard drive was waited for hundreds of times a second
		// (a level with flickering lights wrote a line per frame). Flush about once a second, and at once for the
		// lines that explain a crash: the tour, the loader's exception report, fatal errors and the PERF line.
		out[len] = 0;
		{
			DWORD	now = GetTickCount();
			static DWORD	firstLog = 0;

			if( !firstLog ) firstLog = now;

			// every line for the first 30 seconds: a crash while the game starts must leave its last lines in the file
			if( s_logFlushAlways || now - firstLog < 30000 || now - s_lastLogFlush >= 1000 || Q_strstr( out, "TOUR" ) || Q_strstr( out, "PE:" ) || Q_strstr( out, "TEST " ) ||
				Q_strstr( out, "fatal error" ) || Q_strstr( out, "PERF" ))
			{
				FlushFileBuffers( s_hLogFile );
				s_lastLogFlush = now;
			}
		}
	}
}

// from the start of a shutdown: every line goes to the disk at once (the lines that matter come within milliseconds of each other,
// and the once-a-second flush left the last ones in the buffer when the shutdown crashed)
void Sys_LogFlushAlways( void )
{
	s_logFlushAlways = true;
}

void Sys_LogCheckpoint( const char *name )
{
	char	line[256];

	if( s_hLogFile == INVALID_HANDLE_VALUE )
		return;

	Q_snprintf( line, sizeof( line ), "---- %s\n", name );
	Sys_PrintLog( line );
}

/*
================
Sys_MemReport

Engine memory pools (with every allocation >= 256 KB and where it was made) and
texture totals. Prints through the console, so it also lands in the log file.
Memory used by D3D, the client/server game code (new/malloc) and the kernel isn't
in the pools: compare with the free-memory prefix on each log line.
================
*/
void Sys_MemReport( const char *reason )
{
	MEMORYSTATUS	stat;
	static qboolean	inReport = false;

	if( inReport )
		return; // e.g. a fatal error while reporting
	inReport = true;

	stat.dwLength = sizeof( stat );
	GlobalMemoryStatus( &stat );

	Con_Printf( "==== memory report (%s): %u KB free of %u KB ====\n", reason,
		stat.dwAvailPhys / 1024, stat.dwTotalPhys / 1024 );
	Mem_PrintList( 256 * 1024 );
	Mem_PrintStats();
	R_TextureMemReport();
	Con_Printf( "==== end of memory report ====\n" );

	inReport = false;
}

void Sys_MemReport_f( void )
{
	Sys_MemReport( "memreport command" );
}
#endif // _XBOX

/*
================
Sys_Print

print into window console
================
*/
void Sys_Print( const char *pMsg )
{
#ifndef _XBOX
	const char	*msg;
	static char	buffer[MAX_PRINT_MSG];
	static char	logbuf[MAX_PRINT_MSG];
	char		*b = buffer;
	char		*c = logbuf;	
	int		i = 0;
#endif

#if defined(_XBOX) && defined(_DEBUG)
	OutputDebugString( pMsg );
#endif

	if( host.type == HOST_NORMAL )
		Con_Print( pMsg );

#ifdef _XBOX
	Sys_PrintLog( pMsg );
#else
	// if the message is REALLY long, use just the last portion of it
	if( Q_strlen( pMsg ) > sizeof( buffer ) - 1 )
		msg = pMsg + Q_strlen( pMsg ) - sizeof( buffer ) + 1;
	else msg = pMsg;

	// copy into an intermediate buffer
	while( msg[i] && (( b - buffer ) < sizeof( buffer ) - 1 ))
	{
		if( msg[i] == '\n' && msg[i+1] == '\r' )
		{
			b[0] = '\r';
			b[1] = c[0] = '\n';
			b += 2, c++;
			i++;
		}
		else if( msg[i] == '\r' )
		{
			b[0] = c[0] = '\r';
			b[1] = '\n';
			b += 2, c++;
		}
		else if( msg[i] == '\n' )
		{
			b[0] = '\r';
			b[1] = c[0] = '\n';
			b += 2, c++;
		}
		else if( msg[i] == '\35' || msg[i] == '\36' || msg[i] == '\37' )
		{
			i++; // skip console pseudo graph
		}
		else if( IsColorString( &msg[i] ))
		{
			i++; // skip color prefix
		}
		else
		{
			if( msg[i] == '\1' || msg[i] == '\2' )
				i++;
			*b = *c = msg[i];
			b++, c++;
		}
		i++;
	}

	*b = *c = 0; // terminator

	Sys_PrintLog( logbuf );
	Con_WinPrint( buffer );
#endif //_XBOX
}