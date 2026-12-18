/*
cl_cmds.c - client console commnds
Copyright (C) 2007 Uncle Mike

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
#include "client.h"
#include "gl_local.h"
#include "testfw.h"

/*
====================
CL_PlayVideo_f

movie <moviename>
====================
*/
void CL_PlayVideo_f( void )
{
#ifdef _AVIPLAYBACK // MARTY - Intro Valve logo video playback, disabled
                    //         as we don't have a decoder on Xbox atm
	string	path;

	if( Cmd_Argc() != 2 && Cmd_Argc() != 3 )
	{
		Con_Printf( S_USAGE "movie <moviename> [full]\n" );
		return;
	}

	if( cls.state == ca_active )
	{
		Con_Printf( "Can't play movie while connected to a server.\nPlease disconnect first.\n" );
		return;
	}

	switch( Cmd_Argc( ))
	{
	case 2:	// simple user version
		Q_snprintf( path, sizeof( path ), "media/%s.avi", Cmd_Argv( 1 ));
		SCR_PlayCinematic( path );
		break;
	case 3:	// sequenced cinematics used this
		SCR_PlayCinematic( Cmd_Argv( 1 ));
		break;
	}
#endif
}

/*
===============
CL_PlayCDTrack_f

Emulate audio-cd system
===============
*/
void CL_PlayCDTrack_f( void )
{
	const char	*command;
	const char	*pszTrack;
	static int	track = 0;
	static qboolean	paused = false;
	static qboolean	looped = false;
	static qboolean	enabled = true;

	if( Cmd_Argc() < 2 ) return;
	command = Cmd_Argv( 1 );
	pszTrack = Cmd_Argv( 2 );

	if( !enabled && Q_stricmp( command, "on" ))
		return; // CD-player is disabled

	if( !Q_stricmp( command, "play" ))
	{
		if( Q_isdigit( pszTrack ))
		{
			track = bound( 1, Q_atoi( Cmd_Argv( 2 )), MAX_CDTRACKS );
			S_StartBackgroundTrack( clgame.cdtracks[track-1], NULL, 0, false );
		}
		else S_StartBackgroundTrack( pszTrack, NULL, 0, true );
		paused = false;
		looped = false;
	}
	else if( !Q_stricmp( command, "loop" ))
	{
		if( Q_isdigit( pszTrack ))
		{
			track = bound( 1, Q_atoi( Cmd_Argv( 2 )), MAX_CDTRACKS );
			S_StartBackgroundTrack( clgame.cdtracks[track-1], clgame.cdtracks[track-1], 0, false );
		}
		else S_StartBackgroundTrack( pszTrack, pszTrack, 0, true );
		paused = false;
		looped = true;
	}
	else if( !Q_stricmp( command, "pause" ))
	{
		S_StreamSetPause( true );
		paused = true;
	}
	else if( !Q_stricmp( command, "resume" ))
	{
		S_StreamSetPause( false );
		paused = false;
	}
	else if( !Q_stricmp( command, "stop" ))
	{
		S_StopBackgroundTrack();
		paused = false;
		looped = false;
		track = 0;
	}
	else if( !Q_stricmp( command, "on" ))
	{
		enabled = true;
	}
	else if( !Q_stricmp( command, "off" ))
	{
		enabled = false;
	}
	else if( !Q_stricmp( command, "info" ))
	{
		int	i, maxTrack;

		for( maxTrack = i = 0; i < MAX_CDTRACKS; i++ )
			if( Q_strlen( clgame.cdtracks[i] )) maxTrack++;
			
		Con_Printf( "%u tracks\n", maxTrack );
		if( track )
		{
			if( paused ) Con_Printf( "Paused %s track %u\n", looped ? "looping" : "playing", track );
			else Con_Printf( "Currently %s track %u\n", looped ? "looping" : "playing", track );
		}
		Con_Printf( "Volume is %f\n", Cvar_VariableValue( "MP3Volume" ));
		return;
	}
	else Con_Printf( "%s: unknown command %s\n", Cmd_Argv( 0 ), command );
}

/* 
================== 
CL_ScreenshotGetName
================== 
*/  
qboolean CL_ScreenshotGetName( int lastnum, char *filename )
{
	int	a, b, c, d;

	if( lastnum < 0 || lastnum > 9999 )
	{
		Con_Printf( S_ERROR "unable to write screenshot\n" );
		return false;
	}

	a = lastnum / 1000;
	lastnum -= a * 1000;
	b = lastnum / 100;
	lastnum -= b * 100;
	c = lastnum / 10;
	lastnum -= c * 10;
	d = lastnum;

	Q_sprintf( filename, "scrshots\\%s\\shot%i%i%i%i.bmp", clgame.mapname, a, b, c, d );

	return true;
}

/* 
================== 
CL_SnapshotGetName
================== 
*/  
qboolean CL_SnapshotGetName( int lastnum, char *filename )
{
	int	a, b, c, d;

	if( lastnum < 0 || lastnum > 9999 )
	{
		Con_Printf( S_ERROR "unable to write snapshot\n" );
		FS_AllowDirectPaths( false );
		return false;
	}

	a = lastnum / 1000;
	lastnum -= a * 1000;
	b = lastnum / 100;
	lastnum -= b * 100;
	c = lastnum / 10;
	lastnum -= c * 10;
	d = lastnum;

#ifdef _XBOX
	// the write folder is the drive root here, where ".." leads nowhere: use D:\Screenshots\ (next to the XBE)
	Q_sprintf( filename, "./Screenshots/%s_%i%i%i%i.bmp", clgame.mapname, a, b, c, d );
#else
	Q_sprintf( filename, "../%s_%i%i%i%i.bmp", clgame.mapname, a, b, c, d );
#endif

	return true;
}

/* 
============================================================================== 
 
			SCREEN SHOTS 
 
============================================================================== 
*/
/* 
================== 
CL_ScreenShot_f

normal screenshot
================== 
*/
void CL_ScreenShot_f( void ) 
{
	int	i;
	string	checkname;

	if( CL_IsDevOverviewMode() == 1 )
	{
		// special case for write overview image and script file
		Q_snprintf( cls.shotname, sizeof( cls.shotname ), "overviews/%s.bmp", clgame.mapname );
		cls.scrshot_action = scrshot_mapshot; // build new frame for mapshot
	}
	else
	{
		// scan for a free filename
		for( i = 0; i < 9999; i++ )
		{
			if( !CL_ScreenshotGetName( i, checkname ))
				return;	// no namespace

			if( !FS_FileExists( checkname, false ))
				break;
		}

		Q_strncpy( cls.shotname, checkname, sizeof( cls.shotname ));
		cls.scrshot_action = scrshot_normal; // build new frame for screenshot
	}

	cls.envshot_vieworg = NULL; // no custom view
	cls.envshot_viewsize = 0;
}

/* 
================== 
CL_SnapShot_f

save screenshots into root dir
================== 
*/
void CL_SnapShot_f( void ) 
{
	int	i;
	string	checkname;

	if( CL_IsDevOverviewMode() == 1 )
	{
		// special case for write overview image and script file
		Q_snprintf( cls.shotname, sizeof( cls.shotname ), "overviews/%s.bmp", clgame.mapname );
		cls.scrshot_action = scrshot_mapshot; // build new frame for mapshot
	}
	else
	{
		FS_AllowDirectPaths( true );

		// scan for a free filename
		for( i = 0; i < 9999; i++ )
		{
			if( !CL_SnapshotGetName( i, checkname ))
				return;	// no namespace

#ifdef _XBOX
			{
				// the picture is written straight to D:, where the game's file system can't see it: ask the drive
				char	drivepath[MAX_SYSPATH];
				char	*s;

				Q_snprintf( drivepath, sizeof( drivepath ), "D:\\%s", checkname + 2 );

				for( s = drivepath; *s; s++ )
					if( *s == '/' ) *s = '\\';

				if( GetFileAttributes( drivepath ) == 0xFFFFFFFF )
					break;
			}
#else
			if( !FS_FileExists( checkname, false ))
				break;
#endif
		}

		FS_AllowDirectPaths( false );
		Q_strncpy( cls.shotname, checkname, sizeof( cls.shotname ));
		cls.scrshot_action = scrshot_snapshot; // build new frame for screenshot
		Con_Printf( "Snapshot: requested, will write %s\n", cls.shotname );
	}

	cls.envshot_vieworg = NULL; // no custom view
	cls.envshot_viewsize = 0;
}

/* 
================== 
CL_EnvShot_f

cubemap view
================== 
*/
void CL_EnvShot_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( S_USAGE "envshot <shotname>\n" );
		return;
	}

	Q_sprintf( cls.shotname, "gfx/env/%s", Cmd_Argv( 1 ));
	cls.scrshot_action = scrshot_envshot;	// build new frame for envshot
	cls.envshot_vieworg = NULL; // no custom view
	cls.envshot_viewsize = 0;
}

/* 
================== 
CL_SkyShot_f

skybox view
================== 
*/
void CL_SkyShot_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( S_USAGE "skyshot <shotname>\n" );
		return;
	}

	Q_sprintf( cls.shotname, "gfx/env/%s", Cmd_Argv( 1 ));
	cls.scrshot_action = scrshot_skyshot;	// build new frame for skyshot
	cls.envshot_vieworg = NULL; // no custom view
	cls.envshot_viewsize = 0;
}

/* 
================== 
CL_LevelShot_f

splash logo while map is loading
================== 
*/ 
void CL_LevelShot_f( void )
{
	size_t	ft1, ft2;
	string	filename;

	if( cls.scrshot_request != scrshot_plaque ) return;
	cls.scrshot_request = scrshot_inactive;

	// check for exist
	if( cls.demoplayback && ( cls.demonum != -1 ))
	{
		Q_sprintf( cls.shotname, "levelshots/%s_%s.bmp", cls.demoname, glState.wideScreen ? "16x9" : "4x3" );
		Q_snprintf( filename, sizeof( filename ), "%s.dem", cls.demoname );

		// make sure what levelshot is newer than demo
		ft1 = FS_FileTime( filename, false );
		ft2 = FS_FileTime( cls.shotname, true );
	}
	else
	{
		Q_sprintf( cls.shotname, "levelshots/%s_%s.bmp", clgame.mapname, glState.wideScreen ? "16x9" : "4x3" );

		// make sure what levelshot is newer than bsp
		ft1 = FS_FileTime( cl.worldmodel->name, false );
		ft2 = FS_FileTime( cls.shotname, true );
	}

	// missing levelshot or level never than levelshot
	if( ft2 == -1 || ft1 > ft2 )
		cls.scrshot_action = scrshot_plaque;	// build new frame for levelshot
	else cls.scrshot_action = scrshot_inactive;	// disable - not needs
}

/* 
================== 
CL_SaveShot_f

mini-pic in loadgame menu
================== 
*/ 
void CL_SaveShot_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( S_USAGE "saveshot <savename>\n" );
		return;
	}

	Q_sprintf( cls.shotname, "save\\%s.bmp", Cmd_Argv( 1 ));  // MARTY - Fixed slashes
	cls.scrshot_action = scrshot_savegame;	// build new frame for saveshot
}

/*
==============
CL_DeleteDemo_f

==============
*/
void CL_DeleteDemo_f( void )
{
	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "killdemo <name>\n" );
		return;
	}

	if( cls.demorecording && !Q_stricmp( cls.demoname, Cmd_Argv( 1 )))
	{
		Con_Printf( "Can't delete %s - recording\n", Cmd_Argv( 1 ));
		return;
	}

	// delete demo
	FS_Delete( va( "demos\\%s.dem", Cmd_Argv( 1 ))); // MARTY - Fixed slashes
}

/*
=================
CL_SetSky_f

Set a specified skybox (only for local clients)
=================
*/
void CL_SetSky_f( void )
{
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( S_USAGE "skyname <skybox>\n" );
		return;
	}

	R_SetupSky( Cmd_Argv( 1 ));
}

/*
================
SCR_TimeRefresh_f

timerefresh [noflip]
================
*/
void SCR_TimeRefresh_f( void )
{
	int	i;
	double	start, stop;
	double	time;

	if( cls.state != ca_active )
		return;

	start = Sys_DoubleTime();

	// run without page flipping like GoldSrc
	if( Cmd_Argc() == 1 )
	{	
		/*p*/glDrawBuffer( GL_FRONT );
		for( i = 0; i < 128; i++ )
		{
			RI.viewangles[1] = i / 128.0 * 360.0f;
			R_RenderScene();
		}
		/*p*/glFinish();
		R_EndFrame();
	}
	else
	{
		for( i = 0; i < 128; i++ )
		{
			R_BeginFrame( true );
			RI.viewangles[1] = i / 128.0 * 360.0f;
			R_RenderScene();
			R_EndFrame();
		}
	}

	stop = Sys_DoubleTime ();
	time = (stop - start);
	Con_Printf( "%f seconds (%f fps)\n", time, 128 / time );
}

/*
=============
SCR_Viewpos_f

viewpos (level-designer helper)
=============
*/
void SCR_Viewpos_f( void )
{
	Con_Printf( "org ( %g %g %g )\n", RI.vieworg[0], RI.vieworg[1], RI.vieworg[2] );
	Con_Printf( "ang ( %g %g %g )\n", RI.viewangles[0], RI.viewangles[1], RI.viewangles[2] );
}


#ifdef _XBOX
/*
=================
CL_TestGet

The client's part of "testget" (testfw.c): what the view and the keys are doing.
=================
*/
#ifdef _XBOX
extern int glReadPixelRect( int x, int y, int w, int h, unsigned char *pixels );	// xbox/fakeglx01.cpp
#endif

qboolean CL_TestGet( const char *name, int argc, const char **argv, testval_t *o )
{
#ifdef _XBOX
	// kbm: which USB devices are open: 1 a keyboard, 2 a mouse, 3 both (testneeds device)
	if( !Q_stricmp( name, "kbm" ))
	{
		float	v[8];

		if( !CL_TestOp( 5, v ))
		{
			o->err = TEST_E_NOT_READY;
			return true;
		}
		o->v = v[0];
		return true;
	}

	// pixel <x> <y> [w h]: the average color of a block of the screen (up to 16 x 16, 1 x 1 unless given): x = red, y = green,
	// z = blue, 0..255. Screen pixels from the top left. This is the picture of the last frames, not the one being drawn: wait a
	// few frames after the screen changes. The test banner is in the top left corner while a test runs: don't look there.
	if( !Q_stricmp( name, "pixel" ))
	{
		unsigned char	buf[16 * 16 * 3];
		int		x, y, w = 1, h = 1, i, n, sum[3] = { 0, 0, 0 };

		if( argc != 3 && argc != 5 )
		{
			o->err = TEST_E_BAD_ARGS;
			Q_strncpy( o->s, "usage: testget pixel <x> <y> [w h]", sizeof( o->s ));
			return true;
		}
		x = Q_atoi( argv[1] );
		y = Q_atoi( argv[2] );
		if( argc == 5 )
		{
			w = Q_atoi( argv[3] );
			h = Q_atoi( argv[4] );
		}
		if( w < 1 || h < 1 || w > 16 || h > 16 )
		{
			o->err = TEST_E_BAD_ARGS;
			Q_strncpy( o->s, "pixel: the block is 1 to 16 pixels each way", sizeof( o->s ));
			return true;
		}
		if( !glReadPixelRect( x, y, w, h, buf ))
		{
			o->err = TEST_E_OUT_OF_RANGE;
			Q_strncpy( o->s, "pixel: the block is outside the screen, or there was no memory to read it", sizeof( o->s ));
			return true;
		}
		n = w * h;
		for( i = 0; i < n; i++ )
		{
			sum[0] += buf[i * 3 + 0];
			sum[1] += buf[i * 3 + 1];
			sum[2] += buf[i * 3 + 2];
		}
		o->isVec = true;
		o->x = (float)sum[0] / n;
		o->y = (float)sum[1] / n;
		o->z = (float)sum[2] / n;
		return true;
	}
#endif

	if( !Q_stricmp( name, "menuup" ))
	{
		o->v = ( cls.key_dest == key_menu ) ? 1.0f : 0.0f;
		return true;
	}
	if( !Q_stricmp( name, "angles" ))
	{
		o->isVec = true;
		o->x = RI.viewangles[0];
		o->y = RI.viewangles[1];
		o->z = RI.viewangles[2];
		return true;
	}

	// what the last usercmd held (Client input.cpp). fwd / side are in the units the engine sends (+-32767 for full speed),
	// _raw is what the server receives after the engine rescales (about 400 for full speed), _peak the largest since testmark
	if( !Q_stricmp( name, "fwd" ) || !Q_stricmp( name, "side" ) || !Q_stricmp( name, "fwd_raw" ) || !Q_stricmp( name, "side_raw" )
	|| !Q_stricmp( name, "fwd_peak" ) || !Q_stricmp( name, "fwd_raw_peak" ) || !Q_stricmp( name, "side_peak" )
	|| !Q_stricmp( name, "buttons" ) || !Q_stricmp( name, "attack" ) || !Q_stricmp( name, "jump" )
	|| !Q_stricmp( name, "duck" ) || !Q_stricmp( name, "use" ))
	{
		float	v[8];
		int	b;

		if( !CL_TestOp( 3, v ))
		{
			o->err = TEST_E_NOT_READY;
			return true;
		}
		b = (int)v[4];
		if( !Q_stricmp( name, "fwd" )) o->v = v[0];
		else if( !Q_stricmp( name, "side" )) o->v = v[1];
		else if( !Q_stricmp( name, "fwd_raw" )) o->v = v[0] * 400.0f / 32767.0f;
		else if( !Q_stricmp( name, "side_raw" )) o->v = v[1] * 400.0f / 32767.0f;
		else if( !Q_stricmp( name, "fwd_peak" )) o->v = v[2];
		else if( !Q_stricmp( name, "fwd_raw_peak" )) o->v = v[2] * 400.0f / 32767.0f;
		else if( !Q_stricmp( name, "side_peak" )) o->v = v[3];
		else if( !Q_stricmp( name, "buttons" )) o->v = (float)b;
		else if( !Q_stricmp( name, "attack" )) o->v = ( b & 1 ) ? 1.0f : 0.0f;
		else if( !Q_stricmp( name, "jump" )) o->v = ( b & 2 ) ? 1.0f : 0.0f;
		else if( !Q_stricmp( name, "duck" )) o->v = ( b & 4 ) ? 1.0f : 0.0f;
		else o->v = ( b & 32 ) ? 1.0f : 0.0f;	// use
		return true;
	}
	return false;
}

// the commands of the test framework that reach into the client DLL (see StaticIN_XBoxTest in Client/client/input.cpp)
qboolean CL_TestOp( int op, float *v )
{
	if( !clgame.dllFuncs.IN_XBoxTest )
		return false;
	return clgame.dllFuncs.IN_XBoxTest( op, v ) != 0;
}
#endif
