/*
sv_cmds.c - server console commands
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
#include "server.h"
#include "testfw.h"
#include <math.h>

extern convar_t	*con_gamemaps;

/*
=================
SV_ClientPrintf

Sends text across to be displayed if the level passes
=================
*/
void SV_ClientPrintf( sv_client_t *cl, char *fmt, ... )
{
	char	string[MAX_SYSPATH];
	va_list	argptr;

	if( FBitSet( cl->flags, FCL_FAKECLIENT ))
		return;
	
	va_start( argptr, fmt );
	Q_vsprintf( string, fmt, argptr );
	va_end( argptr );
	
	MSG_BeginServerCmd( &cl->netchan.message, svc_print );
	MSG_WriteString( &cl->netchan.message, string );
}

/*
=================
SV_BroadcastPrintf

Sends text to all active clients
=================
*/
void SV_BroadcastPrintf( sv_client_t *ignore, char *fmt, ... )
{
	char		string[MAX_SYSPATH];
	va_list		argptr;
	sv_client_t	*cl;
	int		i;

	va_start( argptr, fmt );
	Q_vsprintf( string, fmt, argptr );
	va_end( argptr );

	if( sv.state == ss_active )
	{
		for( i = 0, cl = svs.clients; i < svs.maxclients; i++, cl++ )
		{
			if( FBitSet( cl->flags, FCL_FAKECLIENT ))
				continue;

			if( cl == ignore || cl->state != cs_spawned )
				continue;

			MSG_BeginServerCmd( &cl->netchan.message, svc_print );
			MSG_WriteString( &cl->netchan.message, string );
		}
	}

	if( host.type == HOST_DEDICATED )
	{
		// echo to console
		Con_DPrintf( string );
	}
}

/*
=================
SV_BroadcastCommand

Sends text to all active clients
=================
*/
void SV_BroadcastCommand( const char *fmt, ... )
{
	char	string[MAX_SYSPATH];
	va_list	argptr;	

	if( sv.state == ss_dead )
		return;

	va_start( argptr, fmt );
	Q_vsprintf( string, fmt, argptr );
	va_end( argptr );

	MSG_BeginServerCmd( &sv.reliable_datagram, svc_stufftext );
	MSG_WriteString( &sv.reliable_datagram, string );
}

/*
==================
SV_SetPlayer

Sets sv_client and sv_player to the player with idnum Cmd_Argv(1)
==================
*/
static sv_client_t *SV_SetPlayer( void )
{
	char		*s;
	sv_client_t	*cl;
	int		i, idnum;

	if( !svs.clients || sv.background )
		return NULL;

	if( svs.maxclients == 1 || Cmd_Argc() < 2 )
	{
		// special case for local client
		return svs.clients;
	}

	s = Cmd_Argv( 1 );

	// numeric values are just slot numbers
	if( Q_isdigit( s ) || (s[0] == '-' && Q_isdigit( s + 1 )))
	{
		idnum = Q_atoi( s );

		if( idnum < 0 || idnum >= svs.maxclients )
		{
			Con_Printf( "Bad client slot: %i\n", idnum );
			return NULL;
		}

		cl = &svs.clients[idnum];

		if( !cl->state )
		{
			Con_Printf( "Client %i is not active\n", idnum );
			return NULL;
		}
		return cl;
	}

	// check for a name match
	for( i = 0, cl = svs.clients; i < svs.maxclients; i++, cl++ )
	{
		if( !cl->state ) continue;

		if( !Q_strcmp( cl->name, s ))
			return cl;
	}

	Con_Printf( "Userid %s is not on the server\n", s );
	return NULL;
}

/*
==================
SV_ValidateMap

check map for typically errors
==================
*/
qboolean SV_ValidateMap( const char *pMapName, qboolean check_spawn )
{
	char	*spawn_entity;
	int	flags;

	// determine spawn entity classname
	if( !check_spawn || (int)sv_maxclients->value <= 1 )
		spawn_entity = GI->sp_entity;
	else spawn_entity = GI->mp_entity;

	flags = SV_MapIsValid( pMapName, spawn_entity, NULL );

	if( FBitSet( flags, MAP_INVALID_VERSION ))
	{
		Con_Printf( S_ERROR "map %s is invalid or not supported\n", pMapName );
		return false;
	}

	if( !FBitSet( flags, MAP_IS_EXIST ))
	{
		Con_Printf( S_ERROR "map %s doesn't exist\n", pMapName );
		return false;
	}

	if( check_spawn && !FBitSet( flags, MAP_HAS_SPAWNPOINT ))
	{
		Con_Printf( S_ERROR "map %s doesn't have a valid spawnpoint\n", pMapName );
		return false;
	}

	return true;
}

/*
==================
SV_Map_f

Goes directly to a given map without any savegame archiving.
For development work
==================
*/
void SV_Map_f( void )
{
	char	mapname[MAX_QPATH];

	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "map <mapname>\n" );
		return;
	}

	// hold mapname to other place
	Q_strncpy( mapname, Cmd_Argv( 1 ), sizeof( mapname ));
	COM_StripExtension( mapname );

	if( !SV_ValidateMap( mapname, true ))
		return;

	Cvar_DirectSet( sv_hostmap, mapname );
	COM_LoadLevel( mapname, false );
}

/*
==================
SV_MapBackground_f

Set background map (enable physics in menu)
==================
*/
void SV_MapBackground_f( void )
{
	char	mapname[MAX_QPATH];

	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "map_background <mapname>\n" );
		return;
	}

	if( SV_Active() && !sv.background )
	{
		if( GameState->nextstate == STATE_RUNFRAME )
			Con_Printf( S_ERROR "can't set background map while game is active\n" );
		return;
	}

	// hold mapname to other place
	Q_strncpy( mapname, Cmd_Argv( 1 ), sizeof( mapname ));
	COM_StripExtension( mapname );

	if( !SV_ValidateMap( mapname, false ))
		return;

	// background map is always run as singleplayer
	Cvar_FullSet( "maxplayers", "1", FCVAR_LATCH );
	Cvar_FullSet( "deathmatch", "0", FCVAR_LATCH );
	Cvar_FullSet( "coop", "0", FCVAR_LATCH );

	COM_LoadLevel( mapname, true );
}

/*
==================
SV_NextMap_f

Change map for next in alpha-bethical ordering
For development work
==================
*/
void SV_NextMap_f( void )
{
	char	nextmap[MAX_QPATH];
	int	i, next;
	search_t	*t;

	t = FS_Search( "maps\\*.bsp", true, CVAR_TO_BOOL( con_gamemaps )); // only in gamedir
	if( !t ) t = FS_Search( "maps/*.bsp", true, CVAR_TO_BOOL( con_gamemaps )); // only in gamedir

	if( !t )
	{
		Con_Printf( "next map can't be found\n" );
		return;
	}

	for( i = 0; i < t->numfilenames; i++ )
	{
		const char *ext = COM_FileExtension( t->filenames[i] );

		if( Q_stricmp( ext, "bsp" ))
			continue;

		COM_FileBase( t->filenames[i], nextmap );
		if( Q_stricmp( sv_hostmap->string, nextmap ))
			continue; 

		next = ( i + 1 ) % t->numfilenames;
		COM_FileBase( t->filenames[next], nextmap );
		Cvar_DirectSet( sv_hostmap, nextmap );

		// found current point, check for valid
		if( SV_ValidateMap( nextmap, true ))
		{
			// found and valid
			COM_LoadLevel( nextmap, false );
			Mem_Free( t );
			return;
		}
		// jump to next map
	}

	Con_Printf( "failed to load next map\n" );
	Mem_Free( t );
}

/*
==============
SV_NewGame_f

==============
*/
void SV_NewGame_f( void )
{
	if( Cmd_Argc() != 1 )
	{
		Con_Printf( S_USAGE "newgame\n" );
		return;
	}

	COM_NewGame( GI->startmap );
}

/*
==============
SV_HazardCourse_f

==============
*/
void SV_HazardCourse_f( void )
{
	if( Cmd_Argc() != 1 )
	{
		Con_Printf( S_USAGE "hazardcourse\n" );
		return;
	}

	// special case for Gunman Chronicles: playing avi-file
	if( FS_FileExists( va( "media/%s.avi", GI->trainmap ), false ))
	{
		Cbuf_AddText( va( "wait; movie %s\n", GI->trainmap ));
		Host_EndGame( true, DEFAULT_ENDGAME_MESSAGE );
	}
	else COM_NewGame( GI->trainmap );
}

/*
==============
SV_Load_f

==============
*/
void SV_Load_f( void )
{
	char	path[MAX_QPATH];

	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "load <savename>\n" );
		return;
	}

	Q_snprintf( path, sizeof( path ), "%s%s.sav", DEFAULT_SAVE_DIRECTORY, Cmd_Argv( 1 ));
	SV_LoadGame( path );
}

/*
==============
SV_QuickLoad_f

==============
*/
void SV_QuickLoad_f( void )
{
	Cbuf_AddText( "echo Quick Loading...; wait; load quick" );
}

/*
==============
SV_Save_f

==============
*/
#ifdef _XBOX
static qboolean sv_quickSaveGo;	// "savequick" has shown its message and waited a frame: now the save itself
void SV_QuickSave_f( void );
#endif

void SV_Save_f( void )
{
	switch( Cmd_Argc( ))
	{
	case 1:
		SV_SaveGame( "new" );
		break;
	case 2:
#ifdef _XBOX
		// a button bound to "save quick" (that is what the controls list writes) gets the message and the pause too
		if( !Q_stricmp( Cmd_Argv( 1 ), "quick" ) && !sv_quickSaveGo )
		{
			SV_QuickSave_f();
			break;
		}
		sv_quickSaveGo = false;
#endif
		SV_SaveGame( Cmd_Argv( 1 ));
		break;
	default:
		Con_Printf( S_USAGE "save <savename>\n" );
		break;
	}
}

/*
==============
SV_QuickSave_f

==============
*/
#ifdef _XBOX
void CL_CenterPrint( const char *text, float y );
#endif

void SV_QuickSave_f( void )
{
#ifdef _XBOX
	CL_CenterPrint( "Quick saving...", 0.25f );	// the console can't be opened on Xbox
#endif
#ifdef _XBOX
	sv_quickSaveGo = true;	// the "save quick" that comes after the wait is the real one
#endif
	Cbuf_AddText( "echo Quick Saving...; wait; save quick" );
}

/*
==============
SV_DeleteSave_f

==============
*/
void SV_DeleteSave_f( void )
{
	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "killsave <name>\n" );
		return;
	}

	// delete save and saveshot
	FS_Delete( va( "%s%s.sav", DEFAULT_SAVE_DIRECTORY, Cmd_Argv( 1 )));
	FS_Delete( va( "%s%s.bmp", DEFAULT_SAVE_DIRECTORY, Cmd_Argv( 1 )));
}

/*
==============
Memory tour (Xbox, "maptour [startmap] [seconds]")

Needs D:\enable_cheats.txt and D:\enable_log.txt. Walks through the campaign maps in order: changes level, waits for
the player to spawn, stays for a number of seconds, saves ("tour"), opens and closes the pause menu with Start
(the things that ran out of memory before), and writes one line per map to halflifex.log:
TOUR map=c1a1 loadmin=..KB active=..KB playmin=..KB save=ok menu=ok
The log is flushed on every line, so after a crash the last "TOUR begin" line names the map.
==============
*/
#ifdef _XBOX
#include "keydefs.h"
extern qboolean sv_save_failed;

#define TOUR_MAXMAPS	200

typedef enum
{
	TOUR_IDLE = 0,
	TOUR_LOADING,
	TOUR_DWELL,
	TOUR_SAVING,
	TOUR_MENU_OPEN,
	TOUR_MENU_CLOSE
} tourphase_t;

static struct
{
	tourphase_t	phase;
	double		phaseStart;
	double		readySince;
	float		dwell;
	int		count;
	int		index;
	char		maps[TOUR_MAXMAPS][32];
	unsigned int	loadMinKB;
	unsigned int	activeKB;
	unsigned int	playMinKB;
	qboolean	saveOk;
	qboolean	setGod;
} tour;

static unsigned int Tour_FreeKB( void )
{
	MEMORYSTATUS	st;

	st.dwLength = sizeof( st );
	GlobalMemoryStatus( &st );
	return st.dwAvailPhys / 1024;
}

static int Tour_CompareMaps( const void *a, const void *b )
{
	return Q_stricmp(( const char * )a, ( const char * )b );
}

// the campaign (c<n>a<n>...): not the training maps, the deathmatch maps or the empty c1a4e
static qboolean Tour_IsCampaignMap( const char *n )
{
	// Half-Life: c<n>a<n> (not c1a4e); Opposing Force: of<n>a<n> (of1a4b too, not ofboot or op4); Blue Shift: ba_*
	if( n[0] == 'c' && n[1] >= '0' && n[1] <= '9' && n[2] == 'a' && n[3] >= '0' && n[3] <= '9' )
		return Q_stricmp( n, "c1a4e" ) != 0;
	if( n[0] == 'o' && n[1] == 'f' && n[2] >= '0' && n[2] <= '9' && n[3] == 'a' && n[4] >= '0' && n[4] <= '9' )
		return true;
	if( n[0] == 'b' && n[1] == 'a' && n[2] == '_' )
		return true;
	return false;
}

// maplist.txt (optional, in the game folder): one line per chapter, "Chapter name | map map map", "//" for comments.
// It gives the tour its maps in the order to visit them (the Cheats menu reads the same file for its labels).
// Without it the campaign maps c<n>a<n> of Half-Life are used, in alphabetical order.
static qboolean Tour_ReadMapFile( void )
{
	char	*buf = (char *)FS_LoadFile( "maplist.txt", NULL, false );
	char	*p;
	int	i, j;

	if( !buf ) return false;

	tour.count = 0;

	for( p = buf; *p && tour.count < TOUR_MAXMAPS; )
	{
		char	*line = p, *bar;

		while( *p && *p != '\n' ) p++;
		if( *p ) *p++ = 0;

		if( line[0] == '/' && line[1] == '/' ) continue;
		bar = Q_strchr( line, '|' );
		if( !bar ) continue;

		line = bar + 1;
		while( *line && tour.count < TOUR_MAXMAPS )
		{
			char	name[32];

			while( *line == ' ' || *line == '\t' || *line == '\r' ) line++;
			for( i = 0; *line && *line != ' ' && *line != '\t' && *line != '\r' && i < (int)sizeof( name ) - 1; line++ )
				name[i++] = *line;
			name[i] = 0;
			while( *line && *line != ' ' && *line != '\t' && *line != '\r' ) line++;	// skip the rest of a too long name
			if( !name[0] ) break;

			if( !FS_FileExists( va( "maps/%s.bsp", name ), false ))
				continue;

			for( j = 0; j < tour.count; j++ )
				if( !Q_stricmp( tour.maps[j], name ))
					break;
			if( j < tour.count ) continue;

			Q_strncpy( tour.maps[tour.count++], name, 32 );
		}
	}

	Mem_Free( buf );
	return tour.count > 0;
}

static void Tour_BuildList( void )
{
	search_t	*t;
	int		i, j;

	if( Tour_ReadMapFile( ))
		return;

	t = FS_Search( "maps/*.bsp", true, true );	// this game's own folder: not the Half-Life maps behind it
	tour.count = 0;
	if( !t ) return;

	for( i = 0; i < t->numfilenames && tour.count < TOUR_MAXMAPS; i++ )
	{
		char	name[MAX_QPATH];

		if( Q_strlen( t->filenames[i] ) >= (int)sizeof( name ))
			continue;

		COM_FileBase( t->filenames[i], name );
		if( Q_strlen( name ) >= 32 || !Tour_IsCampaignMap( name ))
			continue;

		for( j = 0; j < tour.count; j++ )
			if( !Q_stricmp( tour.maps[j], name ))
				break;
		if( j < tour.count ) continue;	// the same map in a pak and in a folder

		Q_strncpy( tour.maps[tour.count++], name, 32 );
	}

	Mem_Free( t );
	qsort( tour.maps, tour.count, 32, Tour_CompareMaps );
}

static void Tour_GoTo( int index )
{
	tour.index = index;
	tour.phase = TOUR_LOADING;
	tour.phaseStart = Sys_DoubleTime();
	tour.readySince = 0.0;

	Sys_MemMinReset();
	Con_Printf( "TOUR begin %s (%d of %d)\n", tour.maps[index], index + 1, tour.count );

	// a level that just loaded (a map that sent the player straight on, like of3a1b) can not take a changelevel:
	// the engine refuses it as an infinite changelevel, so load the map directly then
	if( sv.state == ss_active && sv.framecount >= 20 && Q_stricmp( sv.name, tour.maps[index] ))
		Cbuf_AddText( va( "changelevel %s\n", tour.maps[index] ));
	else Cbuf_AddText( va( "map %s\n", tour.maps[index] ));
}

static void Tour_Finish( const char *why )
{
	edict_t	*ent = svs.clients[0].edict;

	if( tour.setGod && ent )
	{
		ent->v.flags &= ~FL_GODMODE;
		ent->v.takedamage = DAMAGE_AIM;
	}

	FS_Delete( "save/tour.sav" );
	FS_Delete( "save/tour.bmp" );
	tour.phase = TOUR_IDLE;
	tour.setGod = false;
	Con_Printf( "TOUR %s\n", why );
}

static void Tour_Next( void )
{
	if( tour.index + 1 >= tour.count )
		Tour_Finish( "done" );
	else Tour_GoTo( tour.index + 1 );
}

void SV_MapTourFrame( void )
{
	double		now;
	unsigned int	freeKB;

	if( tour.phase == TOUR_IDLE )
		return;

	now = Sys_DoubleTime();
	freeKB = Tour_FreeKB();
	if( freeKB < tour.playMinKB )
		tour.playMinKB = freeKB;

	switch( tour.phase )
	{
	case TOUR_LOADING:
		if( sv.state == ss_active && !Q_stricmp( sv.name, tour.maps[tour.index] ) && svs.clients[0].state == cs_spawned )
		{
			edict_t	*ent = svs.clients[0].edict;

			if( tour.readySince == 0.0 )
				tour.readySince = now;

			if( now - tour.readySince >= 2.0 )
			{
				// the level is up and the client had a moment to finish its own setup
				tour.loadMinKB = Sys_MemMinKB();
				tour.activeKB = freeKB;
				tour.playMinKB = freeKB;

				if( ent && !( ent->v.flags & FL_GODMODE ))
				{
					ent->v.flags |= FL_GODMODE;
					ent->v.takedamage = DAMAGE_NO;
					tour.setGod = true;
				}

				tour.phase = TOUR_DWELL;
				tour.phaseStart = now;
			}
		}
		else if( now - tour.phaseStart > 180.0 )
		{
			Con_Printf( "TOUR map=%s TIMEOUT (the level didn't load)\n", tour.maps[tour.index] );
			Tour_Next();
		}
		break;
	case TOUR_DWELL:
		if( now - tour.phaseStart >= tour.dwell )
		{
			sv_save_failed = false;
			Cbuf_AddText( "save tour\n" );
			tour.phase = TOUR_SAVING;
			tour.phaseStart = now;
		}
		break;
	case TOUR_SAVING:
		if( now - tour.phaseStart >= 3.0 )
		{
			tour.saveOk = !sv_save_failed;

			// the save has served its purpose. Left behind, the newest save is what the game loads when the
			// player dies, so a tour that stops early (a crash) would send the player to the wrong map.
			FS_Delete( "save/tour.sav" );
			FS_Delete( "save/tour.bmp" );
			Key_Event( K_XBOX_START, true );	// open the pause menu
			Key_Event( K_XBOX_START, false );
			tour.phase = TOUR_MENU_OPEN;
			tour.phaseStart = now;
		}
		break;
	case TOUR_MENU_OPEN:
		if( now - tour.phaseStart >= 2.0 )
		{
			Key_Event( K_XBOX_START, true );	// and close it again
			Key_Event( K_XBOX_START, false );
			tour.phase = TOUR_MENU_CLOSE;
			tour.phaseStart = now;
		}
		break;
	case TOUR_MENU_CLOSE:
		if( now - tour.phaseStart >= 1.5 )
		{
			Con_Printf( "TOUR map=%s loadmin=%uKB active=%uKB playmin=%uKB save=%s menu=ok\n", tour.maps[tour.index],
				tour.loadMinKB, tour.activeKB, tour.playMinKB, tour.saveOk ? "ok" : "FAILED" );
			Tour_Next();
		}
		break;
	default:
		break;
	}
}

void CL_CenterPrint( const char *text, float y );

static void SV_MapTour_f( void )
{
	int	start = 0, i;

	if( Cmd_Argc() >= 2 && !Q_stricmp( Cmd_Argv( 1 ), "stop" ))
	{
		if( tour.phase != TOUR_IDLE )
			Tour_Finish( "stopped" );
		return;
	}

	if( !Cvar_VariableInteger( "xbox_cheats" ))
	{
		Con_Printf( "maptour: needs D:\\enable_cheats.txt\n" );
		return;
	}

	if( !Sys_LogEnabled( ))
	{
		CL_CenterPrint( "Memory tour needs the log: set Log to in this menu", 0.25f );
		return;
	}

	// a save left over from an earlier tour that did not finish
	FS_Delete( "save/tour.sav" );
	FS_Delete( "save/tour.bmp" );

	Tour_BuildList();
	if( !tour.count )
	{
		Con_Printf( "maptour: no campaign maps found\n" );
		return;
	}

	if( Cmd_Argc() >= 2 )
	{
		for( i = 0; i < tour.count; i++ )
		{
			if( !Q_stricmp( tour.maps[i], Cmd_Argv( 1 )))
			{
				start = i;
				break;
			}
		}
	}

	tour.dwell = ( Cmd_Argc() >= 3 ) ? Q_atof( Cmd_Argv( 2 )) : 15.0f;
	if( tour.dwell < 5.0f ) tour.dwell = 5.0f;
	if( tour.dwell > 120.0f ) tour.dwell = 120.0f;
	tour.setGod = false;

	Con_Printf( "TOUR start: %d maps from %s, %d s on each\n", tour.count - start, tour.maps[start], (int)tour.dwell );
	Tour_GoTo( start );
}
#endif

/*
==============
SV_AutoSave_f

==============
*/
void SV_AutoSave_f( void )
{
	if( Cmd_Argc() != 1 )
	{
		Con_Printf( S_USAGE "autosave\n" );
		return;
	}

#ifdef _XBOX
	if(!sv_autosave.value)
		return;
#endif

	SV_SaveGame( "autosave" );
}

/*
==================
SV_Restart_f

restarts current level
==================
*/
void SV_Restart_f( void )
{
	// because restart can be multiple issued
	if( sv.state != ss_active )
		return;
	COM_LoadLevel( sv.name, sv.background );
}

/*
==================
SV_Reload_f

continue from latest savedgame
==================
*/
void SV_Reload_f( void )
{
	// because reload can be multiple issued
	if( GameState->nextstate != STATE_RUNFRAME )
		return;

	if( !SV_LoadGame( SV_GetLatestSave( )))
		COM_LoadLevel( sv_hostmap->string, false );
}

/*
==================
SV_ChangeLevel_f

classic change level
==================
*/
void SV_ChangeLevel_f( void )
{
	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "changelevel <mapname>\n" );
		return;
	}

	SV_QueueChangeLevel( Cmd_Argv( 1 ), NULL );
}

/*
==================
SV_ChangeLevel2_f

smooth change level
==================
*/
void SV_ChangeLevel2_f( void )
{
	if( Cmd_Argc() != 3 )
	{
		Con_Printf( S_USAGE "changelevel2 <mapname> <landmark>\n" );
		return;
	}

	SV_QueueChangeLevel( Cmd_Argv( 1 ), Cmd_Argv( 2 ));
}

/*
==================
SV_Kick_f

Kick a user off of the server
==================
*/
void SV_Kick_f( void )
{
	sv_client_t	*cl;

	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "kick <userid> | <name>\n" );
		return;
	}

	if(( cl = SV_SetPlayer( )) == NULL )
		return;

	if( NET_IsLocalAddress( cl->netchan.remote_address ))
	{
		Con_Printf( "The local player cannot be kicked!\n" );
		return;
	}

	Log_Printf( "Kick: \"%s<%i>\" was kicked\n", cl->name, cl->userid );
	SV_BroadcastPrintf( cl, "%s was kicked\n", cl->name );
	SV_ClientPrintf( cl, "You were kicked from the game\n" );
	SV_DropClient( cl, false );
}

/*
==================
SV_EntPatch_f
==================
*/
void SV_EntPatch_f( void )
{
	const char	*mapname;

	if( Cmd_Argc() < 2 )
	{
		if( sv.state != ss_dead )
		{
			mapname = sv.name;
		}
		else
		{
			Con_Printf( S_USAGE "entpatch <mapname>\n" );
			return;
		}
	}
	else mapname = Cmd_Argv( 1 );

	SV_WriteEntityPatch( mapname );
}

/*
================
SV_Status_f
================
*/
void SV_Status_f( void )
{
	sv_client_t	*cl;
	int		i;

	if( !svs.clients || sv.background )
	{
		Con_Printf( "^3no server running.\n" );
		return;
	}

	Con_Printf( "map: %s\n", sv.name );
	Con_Printf( "num score ping    name            lastmsg address               port \n" );
	Con_Printf( "--- ----- ------- --------------- ------- --------------------- ------\n" );

	for( i = 0, cl = svs.clients; i < svs.maxclients; i++, cl++ )
	{
		int	j, l;
		char	*s;

		if( !cl->state ) continue;

		Con_Printf( "%3i ", i );
		Con_Printf( "%5i ", (int)cl->edict->v.frags );

		if( cl->state == cs_connected ) Con_Printf( "Connect" );
		else if( cl->state == cs_zombie ) Con_Printf( "Zombie " );
		else if( FBitSet( cl->flags, FCL_FAKECLIENT )) Con_Printf( "Bot   " );
		else Con_Printf( "%7i ", SV_CalcPing( cl ));

		Con_Printf( "%s", cl->name );
		l = 24 - Q_strlen( cl->name );
		for( j = 0; j < l; j++ ) Con_Printf( " " );
		Con_Printf( "%g ", ( host.realtime - cl->netchan.last_received ));
		s = NET_BaseAdrToString( cl->netchan.remote_address );
		Con_Printf( "%s", s );
		l = 22 - Q_strlen( s );
		for( j = 0; j < l; j++ ) Con_Printf( " " );
		Con_Printf( "%5i", cl->netchan.qport );
		Con_Printf( "\n" );
	}
	Con_Printf( "\n" );
}

/*
==================
SV_ConSay_f
==================
*/
void SV_ConSay_f( void )
{
	char	*p, text[MAX_SYSPATH];

	if( Cmd_Argc() < 2 ) return;

	if( !svs.clients || sv.background )
	{
		Con_Printf( "^3no server running.\n" );
		return;
	}

	Q_snprintf( text, sizeof( text ), "%s: ", Cvar_VariableString( "hostname" ));
	p = Cmd_Args();

	if( *p == '"' )
	{
		p++;
		p[Q_strlen(p) - 1] = 0;
	}

	Q_strncat( text, p, MAX_SYSPATH );
	SV_BroadcastPrintf( NULL, "%s\n", text );
	Log_Printf( "Server say: \"%s\"\n", p );
}

/*
==================
SV_Heartbeat_f
==================
*/
void SV_Heartbeat_f( void )
{
	svs.last_heartbeat = MAX_HEARTBEAT;
}

/*
===========
SV_ServerInfo_f

Examine or change the serverinfo string
===========
*/
void SV_ServerInfo_f( void )
{
	convar_t	*var;

	if( Cmd_Argc() == 1 )
	{
		Con_Printf( "Server info settings:\n" );
		Info_Print( svs.serverinfo );
		Con_Printf( "Total %i symbols\n", Q_strlen( svs.serverinfo ));
		return;
	}

	if( Cmd_Argc() != 3 )
	{
		Con_Printf( S_USAGE "serverinfo [ <key> <value> ]\n");
		return;
	}

	if( Cmd_Argv(1)[0] == '*' )
	{
		Con_Printf( "Star variables cannot be changed.\n" );
		return;
	}

	// if this is a cvar, change it too	
	var = Cvar_FindVar( Cmd_Argv( 1 ));
	if( var )
	{
		freestring( var->string ); // free the old value string	
		var->string = copystring( Cmd_Argv( 2 ));
		var->value = Q_atof( var->string );
	}

	Info_SetValueForStarKey( svs.serverinfo, Cmd_Argv( 1 ), Cmd_Argv( 2 ), MAX_SERVERINFO_STRING );
	SV_BroadcastCommand( "fullserverinfo \"%s\"\n", SV_Serverinfo( ));
}

/*
===========
SV_LocalInfo_f

Examine or change the localinfo string
===========
*/
void SV_LocalInfo_f( void )
{
	if( Cmd_Argc() == 1 )
	{
		Con_Printf( "Local info settings:\n" );
		Info_Print( svs.localinfo );
		Con_Printf( "Total %i symbols\n", Q_strlen( svs.localinfo ));
		return;
	}

	if( Cmd_Argc() != 3 )
	{
		Con_Printf( S_USAGE "localinfo [ <key> <value> ]\n");
		return;
	}

	if( Cmd_Argv(1)[0] == '*' )
	{
		Con_Printf( "Star variables cannot be changed.\n" );
		return;
	}

	Info_SetValueForStarKey( svs.localinfo, Cmd_Argv(1), Cmd_Argv(2), MAX_LOCALINFO_STRING );
}

/*
===========
SV_ClientInfo_f

Examine all a users info strings
===========
*/
void SV_ClientInfo_f( void )
{
	sv_client_t	*cl;

	if( Cmd_Argc() != 2 )
	{
		Con_Printf( S_USAGE "clientinfo <userid>\n" );
		return;
	}

	if(( cl = SV_SetPlayer( )) == NULL )
		return;

	Con_Printf( "userinfo\n" );
	Con_Printf( "--------\n" );
	Info_Print( cl->userinfo );

}

/*
===============
SV_KillServer_f

Kick everyone off, possibly in preparation for a new game
===============
*/
void SV_KillServer_f( void )
{
	Host_ShutdownServer();
}

/*
===============
SV_PlayersOnly_f

disable plhysics but players
===============
*/
void SV_PlayersOnly_f( void )
{
	if( !Cvar_VariableInteger( "sv_cheats" )) return;

	sv.playersonly ^= 1;

	SV_BroadcastPrintf( NULL, "%s game physic\n", sv.playersonly ? "Freeze" : "Resume" );
}

/*
===============
SV_EdictUsage_f

===============
*/
void SV_EdictUsage_f( void )
{
	int	active;

	if( sv.state != ss_active )
	{
		Con_Printf( "^3no server running.\n" );
		return;
	}

	active = pfnNumberOfEntities(); 
	Con_Printf( "%5i edicts is used\n", active );
	Con_Printf( "%5i edicts is free\n", GI->max_edicts - active );
	Con_Printf( "%5i total\n", GI->max_edicts );
}

/*
===============
SV_EntityInfo_f

===============
*/
void SV_EntityInfo_f( void )
{
	edict_t	*ent;
	int	i;

	if( sv.state != ss_active )
	{
		Con_Printf( "^3no server running.\n" );
		return;
	}

	for( i = 0; i < svgame.numEntities; i++ )
	{
		ent = EDICT_NUM( i );
		if( !SV_IsValidEdict( ent )) continue;

		Con_Printf( "%5i origin: %.f %.f %.f", i, ent->v.origin[0], ent->v.origin[1], ent->v.origin[2] );

		if( ent->v.classname )
			Con_Printf( ", class: %s", STRING( ent->v.classname ));

		if( ent->v.globalname )
			Con_Printf( ", global: %s", STRING( ent->v.globalname ));

		if( ent->v.targetname )
			Con_Printf( ", name: %s", STRING( ent->v.targetname ));

		if( ent->v.target )
			Con_Printf( ", target: %s", STRING( ent->v.target ));

		if( ent->v.model )
			Con_Printf( ", model: %s", STRING( ent->v.model ));

		Con_Printf( "\n" );
	}
}

/*
==================
SV_InitHostCommands

commands that create server
is available always
==================
*/
void SV_InitHostCommands( void )
{
	Cmd_AddCommand( "map", SV_Map_f, "start new level" );

	if( host.type == HOST_NORMAL )
	{
		Cmd_AddCommand( "newgame", SV_NewGame_f, "begin new game" );
		Cmd_AddCommand( "hazardcourse", SV_HazardCourse_f, "starting a Hazard Course" );
		Cmd_AddCommand( "map_background", SV_MapBackground_f, "set background map" );
		Cmd_AddCommand( "load", SV_Load_f, "load a saved game file" );
		Cmd_AddCommand( "loadquick", SV_QuickLoad_f, "load a quick-saved game file" );
		Cmd_AddCommand( "reload", SV_Reload_f, "continue from latest save or restart level" );
		Cmd_AddCommand( "killsave", SV_DeleteSave_f, "delete a saved game file and saveshot" );
		Cmd_AddCommand( "nextmap", SV_NextMap_f, "load next level" );
	}
}

/*
==================
SV_InitOperatorCommands
==================
*/
void SV_InitOperatorCommands( void )
{
	Cmd_AddCommand( "heartbeat", SV_Heartbeat_f, "send a heartbeat to the master server" );
	Cmd_AddCommand( "kick", SV_Kick_f, "kick a player off the server by number or name" );
	Cmd_AddCommand( "status", SV_Status_f, "print server status information" );
	Cmd_AddCommand( "localinfo", SV_LocalInfo_f, "examine or change the localinfo string" );
	Cmd_AddCommand( "serverinfo", SV_ServerInfo_f, "examine or change the serverinfo string" );
	Cmd_AddCommand( "clientinfo", SV_ClientInfo_f, "print user infostring (player num required)" );
	Cmd_AddCommand( "playersonly", SV_PlayersOnly_f, "freezes time, except for players" );
	Cmd_AddCommand( "restart", SV_Restart_f, "restarting current level" );
	Cmd_AddCommand( "entpatch", SV_EntPatch_f, "write entity patch to allow external editing" );
	Cmd_AddCommand( "edict_usage", SV_EdictUsage_f, "show info about edicts usage" );
	Cmd_AddCommand( "entity_info", SV_EntityInfo_f, "show more info about edicts" );
	Cmd_AddCommand( "shutdownserver", SV_KillServer_f, "shutdown current server" );
	Cmd_AddCommand( "changelevel", SV_ChangeLevel_f, "change level" );
	Cmd_AddCommand( "changelevel2", SV_ChangeLevel2_f, "smooth change level" );

	if( host.type == HOST_NORMAL )
	{
		Cmd_AddCommand( "save", SV_Save_f, "save the game to a file" );
		Cmd_AddCommand( "savequick", SV_QuickSave_f, "save the game to the quicksave" );
		Cmd_AddCommand( "autosave", SV_AutoSave_f, "save the game to 'autosave' file" );
#ifdef _XBOX
		Cmd_AddCommand( "maptour", SV_MapTour_f, "memory test: visit the campaign maps in turn and log the free memory (Xbox, cheats + log file)" );
#endif
	}
	else if( host.type == HOST_DEDICATED )
	{
		Cmd_AddCommand( "say", SV_ConSay_f, "send a chat message to everyone on the server" );
	}
}

/*
==================
SV_KillOperatorCommands
==================
*/
void SV_KillOperatorCommands( void )
{
	Cmd_RemoveCommand( "heartbeat" );
	Cmd_RemoveCommand( "kick" );
	Cmd_RemoveCommand( "status" );
	Cmd_RemoveCommand( "localinfo" );
	Cmd_RemoveCommand( "serverinfo" );
	Cmd_RemoveCommand( "clientinfo" );
	Cmd_RemoveCommand( "playersonly" );
	Cmd_RemoveCommand( "restart" );
	Cmd_RemoveCommand( "entpatch" );
	Cmd_RemoveCommand( "edict_usage" );
	Cmd_RemoveCommand( "entity_info" );
	Cmd_RemoveCommand( "shutdownserver" );
	Cmd_RemoveCommand( "changelevel" );
	Cmd_RemoveCommand( "changelevel2" );

	if( host.type == HOST_NORMAL )
	{
		Cmd_RemoveCommand( "save" );
		Cmd_RemoveCommand( "savequick" );
		Cmd_RemoveCommand( "autosave" );
	}
	else if( host.type == HOST_DEDICATED )
	{
		Cmd_RemoveCommand( "say" );
	}
}


#ifdef _XBOX
/*
=================
SV_TestGet

The server's part of "testget" (testfw.c): the level and the player.
=================
*/
qboolean SV_TestGet( const char *name, int argc, const char **argv, testval_t *o )
{
	edict_t		*ent = NULL;
	qboolean	ready = ( sv.state == ss_active && svs.clients && svs.clients[0].state == cs_spawned );

	if( ready ) ent = svs.clients[0].edict;

	if( !Q_stricmp( name, "map" ))
	{
		o->isStr = true;
		Q_strncpy( o->s, sv.state == ss_active ? sv.name : "", sizeof( o->s ));
		return true;
	}
	if( !Q_stricmp( name, "mapready" ))
	{
		o->v = ready ? 1.0f : 0.0f;
		return true;
	}
	if( !Q_stricmp( name, "paused" ))
	{
		o->v = ( sv.state == ss_active && sv.paused ) ? 1.0f : 0.0f;
		return true;
	}

	if( Q_stricmp( name, "origin" ) && Q_stricmp( name, "velocity" ) && Q_stricmp( name, "speed" ) && Q_stricmp( name, "health" ) &&
		Q_stricmp( name, "armor" ) && Q_stricmp( name, "flags" ) && Q_stricmp( name, "onground" ) && Q_stricmp( name, "ducking" ) &&
		Q_stricmp( name, "weapons" ) && Q_stricmp( name, "movetype" ) && Q_stricmp( name, "suit" ))
		return false;

	if( !ent )
	{
		o->err = TEST_E_NOT_READY;
		return true;
	}

	if( !Q_stricmp( name, "origin" ))
	{
		o->isVec = true;
		o->x = ent->v.origin[0];
		o->y = ent->v.origin[1];
		o->z = ent->v.origin[2];
	}
	else if( !Q_stricmp( name, "velocity" ))
	{
		o->isVec = true;
		o->x = ent->v.velocity[0];
		o->y = ent->v.velocity[1];
		o->z = ent->v.velocity[2];
	}
	else if( !Q_stricmp( name, "speed" ))
		o->v = (float)sqrt( ent->v.velocity[0] * ent->v.velocity[0] + ent->v.velocity[1] * ent->v.velocity[1] );
	else if( !Q_stricmp( name, "health" )) o->v = ent->v.health;
	else if( !Q_stricmp( name, "armor" )) o->v = ent->v.armorvalue;
	else if( !Q_stricmp( name, "flags" )) o->v = (float)ent->v.flags;
	else if( !Q_stricmp( name, "onground" )) o->v = ( ent->v.flags & FL_ONGROUND ) ? 1.0f : 0.0f;
	else if( !Q_stricmp( name, "ducking" )) o->v = ( ent->v.flags & FL_DUCKING ) ? 1.0f : 0.0f;
	else if( !Q_stricmp( name, "weapons" )) o->v = (float)( ent->v.weapons & 0xFFFFFF );	// bit mask: 1 << the weapon id (shotgun 7, so 128); without the suit flag (bit 31), a float cannot hold it
	else if( !Q_stricmp( name, "suit" )) o->v = ( (unsigned int)ent->v.weapons & 0x80000000U ) ? 1.0f : 0.0f;	// the HEV suit flag, bit 31
	else if( !Q_stricmp( name, "movetype" )) o->v = (float)ent->v.movetype;	// 3 walk, 8 noclip
	return true;
}
#endif
