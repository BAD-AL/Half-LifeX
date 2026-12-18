/*
pe_loader.h - loads a retail Windows game DLL (hl.dll, opfor.dll) into the Xbox XBE at run time

The engine is linked with the game code (hl.lib), but the retail DLLs of Half-Life, Blue Shift and Opposing Force
are plain x86 code. This loader maps one into memory, relocates it, gives it replacements for the few Windows
functions it imports and calls its entry point. See pe_loader.c.
*/
#ifndef PE_LOADER_H
#define PE_LOADER_H

#ifdef _XBOX

qboolean PE_GameDllRequested( void );	// the game folder is not valve
void *PE_LoadLibrary( const char *path, const char *tag );	// path inside the game file system; NULL on failure
void *PE_GetProcAddress( void *module, const char *name );	// exported name, case insensitive
dword PE_FunctionFromName( void *module, const char *name );	// save games: C++ name without the decoration
const char *PE_NameForFunction( void *module, dword function );
void PE_FreeLibrary( void *module );
void PE_Report( const char *when );	// log what the DLL has used so far
int PE_SelfCheck( const char *what );	// checks of the replacement functions for the test scripts: 1 holds, 0 does not
void PE_Init( void );		// "pereport" console command

// protected calls into the DLL: an exception is logged (with the place inside the DLL) instead of ending the game
// silently; the result is 0 and *failed is set when one happened
int PE_CallGiveFnptrs( void *fn, void *engfuncs, void *globals );
int PE_CallGetAPI( void *fn, void *table, int version, int *failed );
int PE_CallGetAPI2( void *fn, void *table, int *version, int *failed );

#endif

#endif//PE_LOADER_H
