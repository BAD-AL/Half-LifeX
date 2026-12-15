/*
pe_loader.c - loads a retail Windows game DLL into the Xbox XBE at run time

Why: the engine links the game code (hl.lib) into the XBE, so every game needs its own build. The retail DLLs
(Half-Life hl.dll, Blue Shift hl.dll, Opposing Force opfor.dll) are plain x86 code that talks to the engine through
function tables and imports only a few dozen Windows functions (almost all for their statically linked C runtime).
The Xbox has no DLL loading, so this file does what the Windows loader does:

 1. read the DLL through the engine's file system (loose file or from a pak)
 2. reserve SizeOfImage bytes (the preferred base if free), copy the headers and sections
 3. apply the base relocations when it did not get the preferred base
 4. resolve every import against the table at the end of this file (Xbox kernel functions where they exist,
    small replacements where they do not), and point imports that have no replacement at a trap that logs the name
 5. call the entry point with DLL_PROCESS_ATTACH so the C runtime starts up

Everything is logged (lines starting "PE:") because there is no debugger inside a loaded DLL: the image placement,
each import that is replaced (the first time it is called), failures with the Windows error code, and, when the DLL
crashes, the exception, the registers and the return addresses on the stack as "dll+offset".

Used for every game folder except valve (see PE_GameDllRequested); Half-Life itself runs the statically linked game code.

The loader is written for this project. The structures are the documented Portable Executable layout.
*/

#include "common.h"
#include "pe_loader.h"

#ifdef _XBOX

// types and constants the XDK headers leave out
#define PE_FILE_TYPE_DISK	1
#define PE_FILE_TYPE_CHAR	2
#define PE_DRIVE_FIXED	3

typedef struct
{
	DWORD	size, major, minor, build, platform;
	char	csd[128];
} pe_osversion_t;

typedef struct
{
	UINT	maxCharSize;
	BYTE	defaultChar[2];
	BYTE	leadByte[12];
} pe_cpinfo_t;

#define PE_STARTUPINFO_SIZE	68	// STARTUPINFOA

#define PE_MAX_MODULES	4
#define PE_MAX_EXPORTS	4096
#define PE_MAX_REGIONS	64

#define PE_DLL_PROCESS_ATTACH	1
#define PE_DLL_PROCESS_DETACH	0

typedef struct
{
	char	tag[16];		// "server", "client"
	char	path[128];
	byte	*base;		// where the image is
	dword	size;		// SizeOfImage
	dword	preferred;	// ImageBase from the file
	dword	entry;		// entry point RVA
	qboolean	attached;		// DLL_PROCESS_ATTACH succeeded

	// exports
	int	numNames;
	dword	*nameRVA;		// into the image
	word	*ordinals;
	dword	*funcRVA;
	int	numFuncs;
	char	**simple;		// per name: the name without MSVC decoration (for save games)
} pe_module_t;

static pe_module_t	pe_modules[PE_MAX_MODULES];
static int		pe_numModules = 0;
static pe_module_t	*pe_current = NULL;	// the module being loaded (GetModuleHandle( NULL ), GetModuleFileName)
static qboolean	pe_filterSet = false;

/*
---------------------------------------------------------------

		little helpers

---------------------------------------------------------------
*/

static void PE_Log( const char *fmt, ... )
{
	va_list	args;
	char	buf[512];

	va_start( args, fmt );
	Q_vsnprintf( buf, sizeof( buf ), fmt, args );
	va_end( args );
	Con_Printf( "PE: %s\n", buf );
}

static dword PE_RD32( const byte *p )
{
	return *(const dword *)p;
}

static word PE_RD16( const byte *p )
{
	return *(const word *)p;
}

// Another game than valve (Opposing Force, a mod) always uses its own DLL from its game folder: the linked library is Half-Life's.
qboolean PE_GameDllRequested( void )
{
	return Q_stricmp( GI->gamefolder, "valve" ) != 0;
}

// "dll+0x1234" for an address inside a loaded module, or an empty string
static const char *PE_Where( dword addr )
{
	static char	buf[64];
	int		i;

	for( i = 0; i < pe_numModules; i++ )
	{
		pe_module_t	*m = &pe_modules[i];

		if( m->base && addr >= (dword)m->base && addr < (dword)m->base + m->size )
		{
			Q_snprintf( buf, sizeof( buf ), "%s+0x%X", m->tag, addr - (dword)m->base );
			return buf;
		}
	}
	return "";
}

/*
---------------------------------------------------------------

		crash reporting

---------------------------------------------------------------
*/

static void PE_PrintRaw( const char *fmt, ... )
{
	va_list	args;
	char	buf[512];

	va_start( args, fmt );
	Q_vsnprintf( buf, sizeof( buf ), fmt, args );
	va_end( args );
	Sys_PrintLog( buf );
}

static void PE_LogException( EXCEPTION_POINTERS *ep )
{
	EXCEPTION_RECORD	*er = ep->ExceptionRecord;
	CONTEXT		*c = ep->ContextRecord;
	dword		*sp, addr;
	int		i, found = 0;

	PE_PrintRaw( "PE: ===== EXCEPTION code 0x%08X at 0x%08X %s (flags 0x%X)\n", er->ExceptionCode,
		(dword)er->ExceptionAddress, PE_Where( (dword)er->ExceptionAddress ), er->ExceptionFlags );

	if( er->ExceptionCode == 0xC0000005 && er->NumberParameters >= 2 )
		PE_PrintRaw( "PE: access violation: %s address 0x%08X\n", er->ExceptionInformation[0] ? "write to" : "read of",
			(dword)er->ExceptionInformation[1] );

	if( c )
	{
		PE_PrintRaw( "PE: eip=%08X %s esp=%08X ebp=%08X\n", c->Eip, PE_Where( c->Eip ), c->Esp, c->Ebp );
		PE_PrintRaw( "PE: eax=%08X ebx=%08X ecx=%08X edx=%08X esi=%08X edi=%08X\n", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi );

		// return addresses: any stack word that points into a loaded module
		sp = (dword *)c->Esp;
		if( !IsBadReadPtr( sp, 1024 ))
		{
			for( i = 0; i < 256 && found < 24; i++ )
			{
				addr = sp[i];
				if( PE_Where( addr )[0] )
				{
					PE_PrintRaw( "PE:   stack[%d] = %08X %s\n", i, addr, PE_Where( addr ));
					found++;
				}
			}
		}
	}
	// memory around the frame (the C runtime heap code keeps its list entries there) for the analysis
	if( c && er->ExceptionCode == 0xC0000005 && !IsBadReadPtr(( dword * )c->Ebp - 8, 64 ))
	{
		dword	*fp = (dword *)c->Ebp;
		dword	*entry = (dword *)fp[-2];

		PE_PrintRaw( "PE: frame: [ebp-14]=%08X [ebp-10]=%08X [ebp-C]=%08X [ebp-8]=%08X [ebp-4]=%08X [ebp+8]=%08X [ebp+C]=%08X\n",
			fp[-5], fp[-4], fp[-3], fp[-2], fp[-1], fp[2], fp[3] );
		if( !IsBadReadPtr( entry, 32 ))
			PE_PrintRaw( "PE: [ebp-8] points to %08X %08X %08X %08X %08X %08X %08X %08X\n", entry[0], entry[1], entry[2], entry[3], entry[4], entry[5], entry[6], entry[7] );
		else
			PE_PrintRaw( "PE: [ebp-8] = %08X is not readable\n", (dword)entry );
	}
	PE_Report( "at exception" );
}

static LONG WINAPI PE_UnhandledFilter( EXCEPTION_POINTERS *ep )
{
	PE_LogException( ep );
	return EXCEPTION_CONTINUE_SEARCH;	// the game ends as it did before
}

static int PE_CatchFilter( EXCEPTION_POINTERS *ep )
{
	PE_LogException( ep );
	return EXCEPTION_EXECUTE_HANDLER;
}

/*
---------------------------------------------------------------

		the replacements for the Windows functions the DLLs import

		Most are called by the C runtime that is linked into the DLL while it starts up. They are
		in alphabetical blocks at the end of the file; this table maps import names to them.

---------------------------------------------------------------
*/

typedef struct
{
	const char	*name;
	void		*fn;
} pe_import_t;

static void *PE_FindShim( const char *name );
static void PE_TrapInstall( void );

// a call to an import that has no replacement lands here (see PE_MakeTrap)
static void __cdecl PE_TrapHit( int index );

#define PE_MAX_TRAPS	64
static char	pe_trapNames[PE_MAX_TRAPS][48];
static int		pe_numTraps = 0;
static byte	*pe_trapCode = NULL;

static void *PE_MakeTrap( const char *name )
{
	byte	*p;
	dword	target = (dword)PE_TrapHit;

	if( pe_numTraps >= PE_MAX_TRAPS ) return NULL;

	if( !pe_trapCode )
	{
		pe_trapCode = (byte *)VirtualAlloc( NULL, PE_MAX_TRAPS * 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
		if( !pe_trapCode ) return NULL;
	}

	Q_strncpy( pe_trapNames[pe_numTraps], name, sizeof( pe_trapNames[0] ));

	// push <index> ; mov eax, PE_TrapHit ; call eax
	p = pe_trapCode + pe_numTraps * 16;
	p[0] = 0x68; *(dword *)(p + 1) = pe_numTraps;
	p[5] = 0xB8; *(dword *)(p + 6) = target;
	p[10] = 0xFF; p[11] = 0xD0;
	p[12] = 0xC3;
	pe_numTraps++;
	return p;
}

static void __cdecl PE_TrapHit( int index )
{
	PE_Log( "the game DLL called an import with no replacement: %s", pe_trapNames[index] );
	PE_Report( "at trap" );
	Sys_Error( "PE: the game DLL called an import with no replacement: %s", pe_trapNames[index] );
}

/*
---------------------------------------------------------------

		the loader

---------------------------------------------------------------
*/

static void PE_FreeImage( pe_module_t *m )
{
	if( m->base ) VirtualFree( m->base, 0, MEM_RELEASE );
	m->base = NULL;
}

static qboolean PE_BuildImports( pe_module_t *m, const byte *img, dword impRVA, dword impSize )
{
	const byte	*desc = img + impRVA;
	int		numDlls = 0, total = 0, shimmed = 0, missing = 0;

	if( !impRVA || !impSize )
	{
		PE_Log( "no import table" );
		return true;
	}

	for( ; PE_RD32( desc + 12 ) != 0; desc += 20 )	// Name
	{
		const char	*libname = (const char *)( img + PE_RD32( desc + 12 ));
		dword		oft = PE_RD32( desc + 0 );	// OriginalFirstThunk
		dword		ft = PE_RD32( desc + 16 );	// FirstThunk
		dword		*thunk = (dword *)( img + ( oft ? oft : ft ));
		dword		*func = (dword *)( img + ft );
		int		n = 0;

		numDlls++;

		for( ; *thunk; thunk++, func++ )
		{
			total++; n++;

			if( *thunk & 0x80000000 )
			{
				// imported by ordinal: none of the DLLs we know do this
				PE_Log( "%s: import by ordinal %u: not supported", libname, *thunk & 0xFFFF );
				*func = (dword)PE_MakeTrap( "(ordinal)" );
				missing++;
			}
			else
			{
				const char	*fname = (const char *)( img + ( *thunk & 0x7FFFFFFF ) + 2 );
				void		*fn = PE_FindShim( fname );

				if( fn ) shimmed++;
				else
				{
					fn = PE_MakeTrap( fname );
					missing++;
					PE_Log( "%s: %s has no replacement (a call to it will stop the game with its name in the log)", libname, fname );
				}
				*func = (dword)fn;
			}
		}
		PE_Log( "imports from %s: %d", libname, n );
	}

	PE_Log( "%d DLLs, %d imports, %d replaced, %d without replacement", numDlls, total, shimmed, missing );
	return true;
}

// The C runtime inside opfor.dll always sets up Microsoft's "small block heap" (V6): malloc requests up to
// __sbh_threshold bytes are carved out of 1 MB regions it reserves with VirtualAlloc. On the Xbox that heap fell over
// during startup (a list entry in the region was found zeroed). hl.dll's runtime uses the system heap and works, and
// the system heap also avoids reserving a 1 MB region. __set_sbh_threshold(size) is a fixed piece of code
//	mov eax,[esp+4] / cmp eax,3F8h / jbe +3 / xor eax,eax / ret / push 1 / mov [threshold],eax / pop eax / ret
// that names the threshold variable; setting that to 0 sends every allocation to HeapAlloc, and free() then finds
// nothing in the (empty) region table and calls HeapFree.
static qboolean PE_DisableSmallBlockHeap( pe_module_t *m, byte *base, dword size )
{
	static const byte	pattern[] = { 0x8B, 0x44, 0x24, 0x04, 0x3D, 0xF8, 0x03, 0x00, 0x00, 0x76, 0x03, 0x33, 0xC0, 0xC3, 0x6A, 0x01, 0xA3 };
	dword		i;

	if( size < sizeof( pattern ) + 4 )
		return false;

	for( i = 0; i + sizeof( pattern ) + 4 <= size; i++ )
	{
		if( base[i] != pattern[0] || memcmp( base + i, pattern, sizeof( pattern )))
			continue;

		{
			dword	*threshold = *(dword **)( base + i + sizeof( pattern ));

			if( (byte *)threshold < base || (byte *)threshold + 4 > base + size )
			{
				PE_Log( "small block heap: found __set_sbh_threshold at %s but the variable address %08X is outside the image", PE_Where( (dword)( base + i )), (dword)threshold );
				return false;
			}
			PE_Log( "small block heap: __set_sbh_threshold at %s, threshold %s was %u, set to 0 (malloc uses the system heap)",
				PE_Where( (dword)( base + i )), PE_Where( (dword)threshold ), *threshold );
			*threshold = 0;
			return true;
		}
	}
	PE_Log( "small block heap: no __set_sbh_threshold found in %s (left as it is)", m->tag );
	return false;
}

static void PE_ParseExports( pe_module_t *m, dword expRVA, dword expSize )
{
	const byte	*exp;
	int		i;

	if( !expRVA || !expSize )
	{
		PE_Log( "%s: no exports", m->tag );
		return;
	}

	exp = m->base + expRVA;
	m->numFuncs = PE_RD32( exp + 20 );
	m->numNames = PE_RD32( exp + 24 );
	m->funcRVA = (dword *)( m->base + PE_RD32( exp + 28 ));
	m->nameRVA = (dword *)( m->base + PE_RD32( exp + 32 ));
	m->ordinals = (word *)( m->base + PE_RD32( exp + 36 ));

	if( m->numNames > PE_MAX_EXPORTS )
	{
		PE_Log( "%s: %d exports is too many, using the first %d", m->tag, m->numNames, PE_MAX_EXPORTS );
		m->numNames = PE_MAX_EXPORTS;
	}

	// the names save games use: "?Think@CFoo@@QAEXXZ" -> "Think@CFoo" (same rule as the engine's GetMSVCName)
	m->simple = (char **)Mem_Calloc( host.mempool, m->numNames * sizeof( char * ));
	for( i = 0; i < m->numNames; i++ )
	{
		const char	*n = (const char *)( m->base + m->nameRVA[i] );

		if( n[0] == '?' )
		{
			const char	*end = Q_strstr( n, "@@" );

			if( end && end > n + 1 )
			{
				int len = end - ( n + 1 );
				m->simple[i] = (char *)Mem_Malloc( host.mempool, len + 1 );
				memcpy( m->simple[i], n + 1, len );
				m->simple[i][len] = 0;
				continue;
			}
		}
		m->simple[i] = (char *)n;	// plain name, points into the image
	}
	PE_Log( "%s: %d exported functions, %d names", m->tag, m->numFuncs, m->numNames );
}

void *PE_LoadLibrary( const char *pathIn, const char *tag )
{
	char		pathBuf[MAX_SYSPATH];
	const char	*path = pathIn;
	const byte	*data;
	long		filesize = 0;
	pe_module_t	*m;
	dword		pe, opt, nsec, optSize, i;
	dword		imageBase, imageSize, headersSize, delta, entry;
	dword		expRVA, expSize, impRVA, impSize, relRVA, relSize, tlsRVA;
	const byte	*sec;
	byte		*base;
	int		relocs = 0;
	BOOL		attached = FALSE;

	if( pe_numModules >= PE_MAX_MODULES )
	{
		PE_Log( "too many modules" );
		return NULL;
	}

	PE_Init();

	// liblist.gam may say "dll/hl.dll" (Half-Payne): the console file system only finds a name with backslashes
	{
		int	i;

		Q_strncpy( pathBuf, pathIn, sizeof( pathBuf ));
		for( i = 0; pathBuf[i]; i++ )
			if( pathBuf[i] == '/' ) pathBuf[i] = '\\';
		path = pathBuf;
	}

	PE_Log( "loading %s as \"%s\"", path, tag );
	// only the game's own folder: another game's DLL (the valve folder is always searched too) must not run in its place
	data = FS_LoadFile( path, &filesize, true );
	if( !data )
	{
		PE_Log( "%s: file not found in the game folder", path );
		return NULL;
	}
	PE_Log( "%s: %ld bytes read", path, filesize );

	if( filesize < 0x200 || PE_RD16( data ) != 0x5A4D )
	{
		PE_Log( "%s: not an executable (no MZ header)", path );
		goto fail;
	}

	pe = PE_RD32( data + 0x3C );
	if( pe + 0x100 > (dword)filesize || PE_RD32( data + pe ) != 0x00004550 )
	{
		PE_Log( "%s: no PE signature", path );
		goto fail;
	}

	if( PE_RD16( data + pe + 4 ) != 0x014C )
	{
		PE_Log( "%s: machine 0x%04X is not x86", path, PE_RD16( data + pe + 4 ));
		goto fail;
	}

	nsec = PE_RD16( data + pe + 6 );
	optSize = PE_RD16( data + pe + 20 );
	opt = pe + 24;

	if( PE_RD16( data + opt ) != 0x010B )
	{
		PE_Log( "%s: optional header magic 0x%04X is not PE32", path, PE_RD16( data + opt ));
		goto fail;
	}

	entry = PE_RD32( data + opt + 16 );
	imageBase = PE_RD32( data + opt + 28 );
	imageSize = PE_RD32( data + opt + 56 );
	headersSize = PE_RD32( data + opt + 60 );
	expRVA = PE_RD32( data + opt + 96 );	expSize = PE_RD32( data + opt + 100 );
	impRVA = PE_RD32( data + opt + 104 );	impSize = PE_RD32( data + opt + 108 );
	relRVA = PE_RD32( data + opt + 136 );	relSize = PE_RD32( data + opt + 140 );
	tlsRVA = PE_RD32( data + opt + 168 );

	PE_Log( "%s: %d sections, image %u KB, preferred base 0x%08X, entry RVA 0x%X, %s relocations, %s TLS",
		path, nsec, imageSize / 1024, imageBase, entry, relSize ? "has" : "NO", tlsRVA ? "HAS" : "no" );

	if( tlsRVA )
		PE_Log( "warning: the DLL has a thread local storage directory; the loader does not process it" );

	if( !imageSize || imageSize > 16 * 1024 * 1024 )
	{
		PE_Log( "%s: image size %u is not sane", path, imageSize );
		goto fail;
	}

	m = &pe_modules[pe_numModules];
	memset( m, 0, sizeof( *m ));
	Q_strncpy( m->tag, tag, sizeof( m->tag ));
	Q_strncpy( m->path, path, sizeof( m->path ));
	m->size = imageSize;
	m->preferred = imageBase;
	m->entry = entry;

	// 2. the image: the preferred base if it is free (then nothing needs relocating), otherwise anywhere
	base = (byte *)VirtualAlloc( (LPVOID)imageBase, imageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
	if( base )
		PE_Log( "got the preferred base 0x%08X", (dword)base );
	else
	{
		PE_Log( "preferred base 0x%08X not available (error %u), asking for any address", imageBase, GetLastError( ));
		base = (byte *)VirtualAlloc( NULL, imageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
		if( base ) PE_Log( "got 0x%08X, %u KB", (dword)base, imageSize / 1024 );
	}

	if( !base )
	{
		PE_Log( "could not allocate %u KB for the image (error %u)", imageSize / 1024, GetLastError( ));
		goto fail;
	}

	m->base = base;
	memset( base, 0, imageSize );
	memcpy( base, data, headersSize < (dword)filesize ? headersSize : (dword)filesize );

	// sections
	sec = data + opt + optSize;
	for( i = 0; i < nsec; i++, sec += 40 )
	{
		char	name[9];
		dword	vsize = PE_RD32( sec + 8 ), va = PE_RD32( sec + 12 ), rsize = PE_RD32( sec + 16 ), raw = PE_RD32( sec + 20 );
		dword	chr = PE_RD32( sec + 36 ), copy = rsize;

		memcpy( name, sec, 8 ); name[8] = 0;
		if( copy > vsize && vsize ) copy = vsize;	// the file may pad the section
		if( raw + copy > (dword)filesize ) copy = (dword)filesize > raw ? (dword)filesize - raw : 0;
		if( va + copy > imageSize ) { PE_Log( "section %s is outside the image", name ); goto fail; }

		if( copy ) memcpy( base + va, data + raw, copy );
		PE_Log( "  section %-8s rva 0x%06X size %6u KB raw %6u KB flags 0x%08X", name, va, vsize / 1024, rsize / 1024, chr );
	}

	// 3. relocations
	delta = (dword)base - imageBase;
	if( delta )
	{
		if( !relSize )
		{
			PE_Log( "the DLL has no relocations and did not get its preferred base" );
			goto fail;
		}
		else
		{
			const byte *block = base + relRVA, *end = block + relSize;

			while( block < end && PE_RD32( block ) != 0 )
			{
				dword	pageRVA = PE_RD32( block ), blockSize = PE_RD32( block + 4 );
				dword	n = ( blockSize - 8 ) / 2, j;
				const word *entries = (const word *)( block + 8 );

				for( j = 0; j < n; j++ )
				{
					int type = entries[j] >> 12;
					int offs = entries[j] & 0xFFF;

					if( type == 3 )	// HIGHLOW
					{
						*(dword *)( base + pageRVA + offs ) += delta;
						relocs++;
					}
					else if( type != 0 )
					{
						PE_Log( "unknown relocation type %d at rva 0x%X", type, pageRVA + offs );
					}
				}
				block += blockSize;
			}
			PE_Log( "relocated by %d bytes, %d fixups", (int)delta, relocs );
		}
	}

	// 4. imports and exports
	if( !PE_BuildImports( m, base, impRVA, impSize ))
		goto fail;
	PE_ParseExports( m, expRVA, expSize );

	pe_numModules++;
	pe_current = m;

	// the file copy is not needed any more
	Mem_Free( (void *)data );
	data = NULL;

	// 5. the entry point: starts the C runtime in the DLL
	PE_TrapInstall();
	PE_DisableSmallBlockHeap( m, base, imageSize );
	if( entry )
	{
		typedef BOOL (WINAPI *dllmain_t)( HINSTANCE, DWORD, LPVOID );
		dllmain_t	dllmain = (dllmain_t)( base + entry );

		PE_Log( "calling the entry point %s (DLL_PROCESS_ATTACH)", PE_Where( (dword)dllmain ));
		__try
		{
			attached = dllmain( (HINSTANCE)base, PE_DLL_PROCESS_ATTACH, NULL );
		}
		__except( PE_CatchFilter( GetExceptionInformation( )))
		{
			PE_Log( "the entry point raised an exception (see above)" );
			attached = FALSE;
		}

		if( !attached )
		{
			PE_Log( "the entry point failed" );
			pe_numModules--;
			pe_current = NULL;
			PE_FreeImage( m );
			return NULL;
		}
		m->attached = true;
		PE_Log( "entry point returned ok" );
	}

	PE_Report( "after load" );
	PE_Log( "%s is loaded at 0x%08X", path, (dword)base );
	return m;

fail:
	if( data ) Mem_Free( (void *)data );
	PE_Log( "%s failed to load", path );
	return NULL;
}

void *PE_GetProcAddress( void *module, const char *name )
{
	pe_module_t	*m = (pe_module_t *)module;
	int		i;

	if( !m || !m->base || !m->numNames ) return NULL;

	for( i = 0; i < m->numNames; i++ )
	{
		if( !Q_stricmp( name, (const char *)( m->base + m->nameRVA[i] )))
		{
			int idx = m->ordinals[i];

			if( idx >= m->numFuncs ) return NULL;
			return m->base + m->funcRVA[idx];
		}
	}
	return NULL;
}

dword PE_FunctionFromName( void *module, const char *name )
{
	pe_module_t	*m = (pe_module_t *)module;
	int		i;

	if( !m || !m->base ) return 0;

	for( i = 0; i < m->numNames; i++ )
	{
		if( !Q_strcmp( name, m->simple[i] ))
		{
			int idx = m->ordinals[i];

			if( idx >= m->numFuncs ) return 0;
			return (dword)m->base + m->funcRVA[idx];
		}
	}

	Con_Printf( "PE: save/restore: can't find function %s\n", name );
	return 0;
}

const char *PE_NameForFunction( void *module, dword function )
{
	pe_module_t	*m = (pe_module_t *)module;
	int		i;

	if( !m || !m->base ) return NULL;

	for( i = 0; i < m->numNames; i++ )
	{
		int idx = m->ordinals[i];

		if( idx < m->numFuncs && (dword)m->base + m->funcRVA[idx] == function )
			return m->simple[i];
	}

	Con_Printf( "PE: save/restore: can't find a name for the function at %08X\n", function );
	return NULL;
}

void PE_FreeLibrary( void *module )
{
	pe_module_t	*m = (pe_module_t *)module;

	if( !m || !m->base ) return;

	// the game never unloads its DLL (see the hack in SV_LoadProgs), so this is only here for completeness
	PE_Log( "unloading %s", m->path );
	if( m->attached )
	{
		typedef BOOL (WINAPI *dllmain_t)( HINSTANCE, DWORD, LPVOID );
		dllmain_t dllmain = (dllmain_t)( m->base + m->entry );

		__try { dllmain( (HINSTANCE)m->base, PE_DLL_PROCESS_DETACH, NULL ); }
		__except( PE_CatchFilter( GetExceptionInformation( )))
		{
			PE_Log( "DLL_PROCESS_DETACH raised an exception" );
		}
		m->attached = false;
	}
	PE_FreeImage( m );
}

/*
---------------------------------------------------------------

		protected calls into the DLL

---------------------------------------------------------------
*/

int PE_CallGiveFnptrs( void *fn, void *engfuncs, void *globals )
{
	typedef void (__stdcall *fn_t)( void *, void * );
	int failed = 0;

	PE_Log( "calling GiveFnptrsToDll at %s", PE_Where( (dword)fn ));
	__try { ((fn_t)fn)( engfuncs, globals ); }
	__except( PE_CatchFilter( GetExceptionInformation( ))) { failed = 1; }
	return failed;
}

int PE_CallGetAPI( void *fn, void *table, int version, int *failed )
{
	typedef int (*fn_t)( void *, int );
	int ret = 0;

	*failed = 0;
	PE_Log( "calling GetEntityAPI( version %d ) at %s", version, PE_Where( (dword)fn ));
	__try { ret = ((fn_t)fn)( table, version ); }
	__except( PE_CatchFilter( GetExceptionInformation( ))) { *failed = 1; }
	return ret;
}

int PE_CallGetAPI2( void *fn, void *table, int *version, int *failed )
{
	typedef int (*fn_t)( void *, int * );
	int ret = 0;

	*failed = 0;
	PE_Log( "calling GetEntityAPI2( version %d ) at %s", *version, PE_Where( (dword)fn ));
	__try { ret = ((fn_t)fn)( table, version ); }
	__except( PE_CatchFilter( GetExceptionInformation( ))) { *failed = 1; }
	return ret;
}

/*
---------------------------------------------------------------

		replacements for the Windows functions

		Called through the DLL's import table, so they are __stdcall like the originals.
		"HIT" logs the first call of an import that the DLL actually uses, which shows what a
		game DLL needs from the system (and, if it crashes, what it did last).

---------------------------------------------------------------
*/

#define SHIM	WINAPI
#define HIT( what )	do { static int hit_ = 0; if( !hit_ ) { hit_ = 1; PE_Log( "first call: %s", what ); } } while( 0 )

static dword	pe_hits = 0;

// the standard handles are made up: the C runtime only needs to be told they are character devices
#define PE_FAKE_HANDLE_BASE	0x7FFF0000
#define PE_IS_FAKE_STD( h )	((dword)(h) >= PE_FAKE_HANDLE_BASE && (dword)(h) <= PE_FAKE_HANDLE_BASE + 2 )

// ---- memory: committed address space. The Xbox commits on reserve, so a reserve is always a commit, and a later
// commit inside a region we already committed is a no-op.
static struct { byte *base; dword size; } pe_regions[PE_MAX_REGIONS];
static int pe_numRegions = 0;

static LPVOID SHIM shim_VirtualAlloc( LPVOID addr, SIZE_T size, DWORD type, DWORD protect )
{
	LPVOID	p;
	int	i;

	pe_hits++;
	if( addr && ( type & MEM_COMMIT ) && !( type & MEM_RESERVE ))
	{
		for( i = 0; i < pe_numRegions; i++ )
			if( (byte *)addr >= pe_regions[i].base && (byte *)addr + size <= pe_regions[i].base + pe_regions[i].size )
				return addr;
	}

	p = VirtualAlloc( addr, size, type | MEM_COMMIT, protect );
	{
		static int logged = 0;

		if( logged < 12 || !p )
		{
			logged++;
			PE_Log( "VirtualAlloc( %08X, %u KB, type %X ) = %08X%s", (dword)addr, (dword)size / 1024, type, (dword)p,
				p ? "" : " FAILED" );
		}
	}

	if( p && ( type & MEM_RESERVE ) && pe_numRegions < PE_MAX_REGIONS )
	{
		pe_regions[pe_numRegions].base = (byte *)p;
		pe_regions[pe_numRegions].size = (dword)size;
		pe_numRegions++;
	}
	return p;
}

static BOOL SHIM shim_VirtualFree( LPVOID addr, SIZE_T size, DWORD type )
{
	int	i;

	pe_hits++;
	if( type & MEM_RELEASE )
	{
		for( i = 0; i < pe_numRegions; i++ )
			if( pe_regions[i].base == (byte *)addr )
			{
				pe_regions[i] = pe_regions[--pe_numRegions];
				break;
			}
	}
	return VirtualFree( addr, size, type );
}

static HANDLE SHIM shim_HeapCreate( DWORD flags, SIZE_T initial, SIZE_T maximum )
{
	HANDLE	h = HeapCreate( flags, initial, maximum );
	static int logged = 0;

	if( logged++ < 6 )
		PE_Log( "HeapCreate( flags %X, initial %u KB, max %u KB ) = %08X", flags, (dword)initial / 1024, (dword)maximum / 1024, (dword)h );
	return h;
}

static BOOL SHIM shim_HeapDestroy( HANDLE h ) { HIT( "HeapDestroy" ); return HeapDestroy( h ); }
static BOOL SHIM shim_HeapFree( HANDLE h, DWORD flags, LPVOID p ) { return HeapFree( h, flags, p ); }
static LPVOID SHIM shim_HeapAlloc( HANDLE h, DWORD flags, SIZE_T n ) { return HeapAlloc( h, flags, n ); }
static LPVOID SHIM shim_HeapReAlloc( HANDLE h, DWORD flags, LPVOID p, SIZE_T n ) { return HeapReAlloc( h, flags, p, n ); }
static SIZE_T SHIM shim_HeapSize( HANDLE h, DWORD flags, LPCVOID p ) { return HeapSize( h, flags, (PVOID)p ); }
static HANDLE SHIM shim_GetProcessHeap( void ) { return GetProcessHeap(); }

// ---- critical sections
static void SHIM shim_InitializeCriticalSection( LPCRITICAL_SECTION cs ) { InitializeCriticalSection( cs ); }
static void SHIM shim_EnterCriticalSection( LPCRITICAL_SECTION cs ) { EnterCriticalSection( cs ); }
static void SHIM shim_LeaveCriticalSection( LPCRITICAL_SECTION cs ) { LeaveCriticalSection( cs ); }
static void SHIM shim_DeleteCriticalSection( LPCRITICAL_SECTION cs ) { }	// nothing to free on the Xbox

// ---- thread local storage and misc kernel
static DWORD SHIM shim_TlsAlloc( void ) { DWORD i = TlsAlloc(); HIT( "TlsAlloc" ); return i; }
static BOOL SHIM shim_TlsFree( DWORD i ) { return TlsFree( i ); }
static LPVOID SHIM shim_TlsGetValue( DWORD i ) { return TlsGetValue( i ); }
static BOOL SHIM shim_TlsSetValue( DWORD i, LPVOID v ) { return TlsSetValue( i, v ); }
static DWORD SHIM shim_GetLastError( void ) { return GetLastError(); }
static void SHIM shim_SetLastError( DWORD e ) { SetLastError( e ); }
static DWORD SHIM shim_GetCurrentThreadId( void ) { return GetCurrentThreadId(); }
static void SHIM shim_Sleep( DWORD ms ) { HIT( "Sleep" ); Sleep( ms ); }
static DWORD SHIM shim_WaitForSingleObject( HANDLE h, DWORD ms ) { HIT( "WaitForSingleObject" ); return WaitForSingleObject( h, ms ); }
static LONG SHIM shim_InterlockedIncrement( LONG volatile *p ) { return InterlockedIncrement( (LONG *)p ); }
static LONG SHIM shim_InterlockedDecrement( LONG volatile *p ) { return InterlockedDecrement( (LONG *)p ); }
static LONG SHIM shim_InterlockedExchange( LONG volatile *p, LONG v ) { return InterlockedExchange( (LONG *)p, v ); }
// the C runtime of the game DLLs uses these to convert the (empty) environment block and a few names. Own versions
// with the documented contract (n == -1: up to and including the terminator; no buffer: only the size is returned),
// treating the text as Latin-1, so what the C runtime then allocates always matches what is written.
static int PE_ConvCount( int n, int len ) { return ( n < 0 ) ? len + 1 : n; }

static int SHIM shim_MultiByteToWideChar( UINT cp, DWORD fl, LPCSTR s, int n, LPWSTR d, int dn )
{
	static int logged = 0;
	int	len, count, i;

	if( !s ) return 0;
	for( len = 0; ( n < 0 ) ? s[len] : ( len < n ); len++ ) { }
	count = PE_ConvCount( n, len );
	if( logged++ < 8 ) PE_Log( "MultiByteToWideChar( cp %u, flags %X, n %d, dest %s %d ) = %d", cp, fl, n, d ? "yes" : "no", dn, count );
	if( dn == 0 || !d ) return count;
	if( dn < count ) return 0;
	for( i = 0; i < count; i++ ) d[i] = (wchar_t)(byte)s[i];
	if( n < 0 ) d[len] = 0;
	return count;
}

static int SHIM shim_WideCharToMultiByte( UINT cp, DWORD fl, LPCWSTR s, int n, LPSTR d, int dn, LPCSTR dc, LPBOOL ud )
{
	static int logged = 0;
	int	len, count, i;

	if( ud ) *ud = FALSE;
	if( !s ) return 0;
	for( len = 0; ( n < 0 ) ? s[len] : ( len < n ); len++ ) { }
	count = PE_ConvCount( n, len );
	if( logged++ < 8 ) PE_Log( "WideCharToMultiByte( cp %u, flags %X, n %d, dest %s %d ) = %d", cp, fl, n, d ? "yes" : "no", dn, count );
	if( dn == 0 || !d ) return count;
	if( dn < count ) return 0;
	for( i = 0; i < count; i++ ) d[i] = ( s[i] < 256 ) ? (char)s[i] : '?';
	if( n < 0 ) d[len] = 0;
	return count;
}
static void SHIM shim_RaiseException( DWORD code, DWORD flags, DWORD n, const ULONG_PTR *args ) { HIT( "RaiseException" ); RaiseException( code, flags, n, args ); }

void __stdcall RtlUnwind( void *targetFrame, void *targetIp, void *record, void *value );	// xboxkrnl.lib
static void SHIM shim_RtlUnwind( void *f, void *ip, void *rec, void *v ) { HIT( "RtlUnwind" ); RtlUnwind( f, ip, rec, v ); }

static LONG SHIM shim_UnhandledExceptionFilter( EXCEPTION_POINTERS *ep ) { HIT( "UnhandledExceptionFilter" ); PE_LogException( ep ); return EXCEPTION_CONTINUE_SEARCH; }
static LPTOP_LEVEL_EXCEPTION_FILTER SHIM shim_SetUnhandledExceptionFilter( LPTOP_LEVEL_EXCEPTION_FILTER f ) { HIT( "SetUnhandledExceptionFilter (ignored: the loader's filter stays)" ); return NULL; }
static BOOL SHIM shim_IsBadReadPtr( const void *p, UINT n ) { return IsBadReadPtr( p, n ); }
static BOOL SHIM shim_IsBadWritePtr( LPVOID p, UINT n ) { return IsBadReadPtr( p, n ); }
static BOOL SHIM shim_IsBadCodePtr( FARPROC p ) { return IsBadReadPtr( (const void *)p, 1 ); }

static DWORD SHIM shim_GetTimeZoneInformation( LPTIME_ZONE_INFORMATION tz )
{
	HIT( "GetTimeZoneInformation" );
	memset( tz, 0, sizeof( *tz ));
	return 0;	// TIME_ZONE_ID_UNKNOWN
}

// ---- files: the game itself uses the engine's file system; this is the C runtime's fopen and friends
// The console's file system wants a full path with a drive and backslashes. A DLL written for Windows hands over paths with forward
// slashes, paths that start with a slash ("/mod/file") and paths relative to the Half-Life folder ("mod\file"). The game folders are
// on D: (the folder the game was started from), and GetCurrentDirectory reports D:\, so those all map to D:\...
static const char *PE_FixPath( const char *in, char *out, int size )
{
	int	i = 0, n;

	if( !in ) return in;
	n = (int)Q_strlen( in );
	if( !( n >= 2 && in[1] == ':' ))	// no drive
	{
		while( in[0] == '/' || in[0] == '\\' ) in++;	// the leading slash
		Q_strncpy( out, "D:\\", size );
		i = 3;
	}
	for( ; *in && i < size - 1; in++, i++ )
		out[i] = ( *in == '/' ) ? '\\' : *in;
	out[i] = 0;
	return out;
}

static HANDLE SHIM shim_CreateFileA( LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD attr, HANDLE tmpl )
{
	static int logged = 0;
	char	path[MAX_SYSPATH];
	HANDLE	h = CreateFileA( PE_FixPath( name, path, sizeof( path )), access, share, sa, disp, attr, tmpl );

	DWORD	err = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;

	if( logged++ < 64 )
		PE_Log( "CreateFile( \"%s\" -> \"%s\", access %X, share %X, disposition %u, attributes %X ) = %s (error %u)", name ? name : "(null)", path, access, share, disp, attr, h == INVALID_HANDLE_VALUE ? "failed" : "ok", err );
	if( err ) SetLastError( err );
	return h;
}

static BOOL SHIM shim_ReadFile( HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov ) { return ReadFile( h, buf, n, got, ov ); }

static BOOL SHIM shim_WriteFile( HANDLE h, LPCVOID buf, DWORD n, LPDWORD wrote, LPOVERLAPPED ov )
{
	if( PE_IS_FAKE_STD( h ))
	{
		// printf / fprintf from the DLL: show it in the log
		char	text[256];
		DWORD	len = n < sizeof( text ) - 1 ? n : sizeof( text ) - 1;

		memcpy( text, buf, len ); text[len] = 0;
		PE_Log( "the DLL wrote to %s: %s", (dword)h == PE_FAKE_HANDLE_BASE + 2 ? "stderr" : "stdout", text );
		if( wrote ) *wrote = n;
		return TRUE;
	}
	return WriteFile( h, buf, n, wrote, ov );
}

static DWORD SHIM shim_SetFilePointer( HANDLE h, LONG lo, PLONG hi, DWORD how ) { return SetFilePointer( h, lo, hi, how ); }
static BOOL SHIM shim_SetEndOfFile( HANDLE h ) { return SetEndOfFile( h ); }
static BOOL SHIM shim_FlushFileBuffers( HANDLE h ) { return FlushFileBuffers( h ); }
static BOOL SHIM shim_CloseHandle( HANDLE h ) { if( PE_IS_FAKE_STD( h )) return TRUE; return CloseHandle( h ); }
static BOOL SHIM shim_CreateDirectoryA( LPCSTR path, LPSECURITY_ATTRIBUTES sa )
{
	static int logged = 0;
	char	fixed[MAX_SYSPATH];
	BOOL	ok = CreateDirectoryA( PE_FixPath( path, fixed, sizeof( fixed )), sa );
	DWORD	err = ok ? 0 : GetLastError();

	if( logged++ < 64 )
		PE_Log( "CreateDirectory( \"%s\" -> \"%s\" ) = %s (error %u)", path ? path : "(null)", fixed, ok ? "ok" : "failed", err );
	if( err ) SetLastError( err );
	return ok;
}

// listing a folder (the C runtime's _findfirst, or a DLL that scans for maps, sounds, scripts)
static HANDLE SHIM shim_FindFirstFileA( LPCSTR pattern, LPVOID fd )
{
	static int	logged = 0;
	char		path[MAX_SYSPATH];
	HANDLE		h = FindFirstFile( PE_FixPath( pattern, path, sizeof( path )), (WIN32_FIND_DATA *)fd );

	DWORD		err = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;

	if( logged++ < 64 )
	{
		if( h == INVALID_HANDLE_VALUE ) PE_Log( "FindFirstFile( \"%s\" -> \"%s\" ) = nothing found (error %u)", pattern ? pattern : "(null)", path, err );
		else PE_Log( "FindFirstFile( \"%s\" -> \"%s\" ) = found \"%s\"", pattern ? pattern : "(null)", path, ((WIN32_FIND_DATA *)fd)->cFileName );
	}
	if( err ) SetLastError( err );
	return h;
}

static BOOL SHIM shim_FindNextFileA( HANDLE h, LPVOID fd ) { return FindNextFile( h, (WIN32_FIND_DATA *)fd ); }
static BOOL SHIM shim_FindClose( HANDLE h ) { return FindClose( h ); }

static HANDLE SHIM shim_GetStdHandle( DWORD which )
{
	HIT( "GetStdHandle" );
	return (HANDLE)( PE_FAKE_HANDLE_BASE + ( which == (DWORD)-10 ? 0 : which == (DWORD)-11 ? 1 : 2 ));
}
static BOOL SHIM shim_SetStdHandle( DWORD which, HANDLE h ) { HIT( "SetStdHandle" ); return TRUE; }
static DWORD SHIM shim_GetFileType( HANDLE h ) { HIT( "GetFileType" ); return PE_IS_FAKE_STD( h ) ? PE_FILE_TYPE_CHAR : PE_FILE_TYPE_DISK; }
static UINT SHIM shim_SetHandleCount( UINT n ) { HIT( "SetHandleCount" ); return n; }

// ---- process, module and environment
static DWORD SHIM shim_GetVersion( void ) { HIT( "GetVersion" ); return 0x0A280105; }	// 5.1 build 2600, NT family

static BOOL SHIM shim_GetVersionExA( pe_osversion_t *v )
{
	HIT( "GetVersionExA" );
	v->major = 5; v->minor = 1; v->build = 2600; v->platform = 2;
	v->csd[0] = 0;
	return TRUE;
}

static LPSTR SHIM shim_GetCommandLineA( void ) { HIT( "GetCommandLineA" ); return "default.xbe"; }

static void SHIM shim_GetStartupInfoA( void *si )
{
	HIT( "GetStartupInfoA" );
	memset( si, 0, PE_STARTUPINFO_SIZE );
	*(DWORD *)si = PE_STARTUPINFO_SIZE;	// cb
}

static char	pe_envA[4] = { 0, 0, 0, 0 };
static wchar_t	pe_envW[4] = { 0, 0, 0, 0 };

static LPSTR SHIM shim_GetEnvironmentStrings( void ) { HIT( "GetEnvironmentStrings" ); return pe_envA; }
static LPWSTR SHIM shim_GetEnvironmentStringsW( void ) { HIT( "GetEnvironmentStringsW" ); return pe_envW; }
static BOOL SHIM shim_FreeEnvironmentStringsA( LPSTR p ) { return TRUE; }
static BOOL SHIM shim_FreeEnvironmentStringsW( LPWSTR p ) { return TRUE; }
static DWORD SHIM shim_GetEnvironmentVariableA( LPCSTR n, LPSTR b, DWORD sz ) { HIT( "GetEnvironmentVariableA" ); return 0; }
static BOOL SHIM shim_SetEnvironmentVariableA( LPCSTR n, LPCSTR v ) { HIT( "SetEnvironmentVariableA" ); return TRUE; }

static HMODULE SHIM shim_GetModuleHandleA( LPCSTR name )
{
	HIT( "GetModuleHandleA" );
	if( !name && pe_current ) return (HMODULE)pe_current->base;
	return (HMODULE)1;	// "KERNEL32": GetProcAddress below answers from the replacement table
}

static DWORD SHIM shim_GetModuleFileNameA( HMODULE h, LPSTR buf, DWORD size )
{
	const char *p = pe_current ? pe_current->path : "default.xbe";
	DWORD len = (DWORD)Q_strlen( p );

	HIT( "GetModuleFileNameA" );
	if( len >= size ) len = size - 1;
	memcpy( buf, p, len ); buf[len] = 0;
	return len;
}

static FARPROC SHIM shim_GetProcAddress( HMODULE h, LPCSTR name )
{
	void	*fn;

	if( (dword)name < 0x10000 ) return NULL;	// by ordinal
	fn = PE_FindShim( name );
	PE_Log( "GetProcAddress( \"%s\" ) = %s", name, fn ? "replacement" : "not found" );
	return (FARPROC)fn;
}

static HMODULE SHIM shim_LoadLibraryA( LPCSTR name ) { PE_Log( "LoadLibrary( \"%s\" ) refused", name ); return NULL; }
static HANDLE SHIM shim_GetCurrentProcess( void ) { HIT( "GetCurrentProcess" ); return (HANDLE)-1; }
static HANDLE SHIM shim_GetCurrentThread( void ) { HIT( "GetCurrentThread" ); return (HANDLE)-2; }
static BOOL SHIM shim_SetConsoleCtrlHandler( LPVOID h, BOOL add ) { HIT( "SetConsoleCtrlHandler" ); return TRUE; }

static void SHIM shim_ExitProcess( UINT code )
{
	PE_Log( "the game DLL called ExitProcess( %u )", code );
	PE_Report( "at ExitProcess" );
	Sys_Error( "PE: the game DLL called ExitProcess( %u )", code );
}

static BOOL SHIM shim_TerminateProcess( HANDLE h, UINT code )
{
	PE_Log( "the game DLL called TerminateProcess( %u )", code );
	PE_Report( "at TerminateProcess" );
	Sys_Error( "PE: the game DLL called TerminateProcess( %u )", code );
	return FALSE;
}

static void SHIM shim_FatalAppExitA( UINT action, LPCSTR msg )
{
	PE_Log( "the game DLL called FatalAppExit: %s", msg ? msg : "(no message)" );
	PE_Report( "at FatalAppExit" );
	Sys_Error( "PE: the game DLL called FatalAppExit: %s", msg ? msg : "" );
}

static DWORD SHIM shim_GetCurrentDirectoryA( DWORD size, LPSTR buf )
{
	HIT( "GetCurrentDirectoryA" );
	if( size < 4 ) return 4;
	Q_strcpy( buf, "D:\\" );
	return 3;
}

static UINT SHIM shim_GetDriveTypeA( LPCSTR root ) { HIT( "GetDriveTypeA" ); return PE_DRIVE_FIXED; }

static DWORD SHIM shim_GetLogicalDriveStringsA( DWORD size, LPSTR buf )
{
	HIT( "GetLogicalDriveStringsA" );
	if( size < 6 ) return 6;
	memcpy( buf, "D:\\\0\0", 5 );
	return 4;
}

static BOOL SHIM shim_CreateProcessA( LPCSTR a, LPSTR b, LPVOID c, LPVOID d, BOOL e, DWORD f, LPVOID g, LPCSTR h, LPVOID i, LPVOID j )
{
	PE_Log( "CreateProcess( \"%s\" ) refused", a ? a : ( b ? b : "" ));
	SetLastError( ERROR_ACCESS_DENIED );
	return FALSE;
}

// ---- registry: nothing is there
static LONG SHIM shim_RegOpenKeyExA( HKEY k, LPCSTR sub, DWORD o, DWORD sam, HKEY *r ) { HIT( "RegOpenKeyExA" ); return 2; }
static LONG SHIM shim_RegQueryValueExA( HKEY k, LPCSTR v, LPDWORD r, LPDWORD t, LPBYTE d, LPDWORD n ) { HIT( "RegQueryValueExA" ); return 2; }
static LONG SHIM shim_RegDeleteKeyA( HKEY k, LPCSTR s ) { HIT( "RegDeleteKeyA" ); return 2; }
static LONG SHIM shim_RegCloseKey( HKEY k ) { HIT( "RegCloseKey" ); return 0; }

// ---- locale and character classes (the C runtime asks while it starts; the "C" locale only needs plain answers)
static UINT SHIM shim_GetACP( void ) { HIT( "GetACP" ); return 1252; }
static UINT SHIM shim_GetOEMCP( void ) { HIT( "GetOEMCP" ); return 437; }
static BOOL SHIM shim_IsValidCodePage( UINT cp ) { HIT( "IsValidCodePage" ); return cp == 1252 || cp == 437; }
static BOOL SHIM shim_IsValidLocale( DWORD l, DWORD f ) { HIT( "IsValidLocale" ); return TRUE; }
static DWORD SHIM shim_GetUserDefaultLCID( void ) { HIT( "GetUserDefaultLCID" ); return 0x0409; }
static BOOL SHIM shim_EnumSystemLocalesA( LPVOID proc, DWORD flags ) { HIT( "EnumSystemLocalesA" ); return TRUE; }
static int SHIM shim_GetLocaleInfoA( DWORD l, DWORD t, LPSTR b, int n ) { HIT( "GetLocaleInfoA" ); return 0; }
static int SHIM shim_GetLocaleInfoW( DWORD l, DWORD t, LPWSTR b, int n ) { HIT( "GetLocaleInfoW" ); return 0; }

static BOOL SHIM shim_GetCPInfo( UINT cp, pe_cpinfo_t *info )
{
	HIT( "GetCPInfo" );
	memset( info, 0, sizeof( *info ));
	info->maxCharSize = 1;
	info->defaultChar[0] = '?';
	return TRUE;
}

static int SHIM shim_CompareStringA( DWORD l, DWORD f, LPCSTR a, int na, LPCSTR b, int nb )
{
	int	i, n;

	HIT( "CompareStringA" );
	if( na < 0 ) na = (int)Q_strlen( a );
	if( nb < 0 ) nb = (int)Q_strlen( b );
	n = na < nb ? na : nb;
	for( i = 0; i < n; i++ )
	{
		unsigned char x = a[i], y = b[i];
		if( f & 1 ) { if( x >= 'A' && x <= 'Z' ) x += 32; if( y >= 'A' && y <= 'Z' ) y += 32; }	// NORM_IGNORECASE
		if( x != y ) return x < y ? 1 : 3;
	}
	return na == nb ? 2 : ( na < nb ? 1 : 3 );
}

static int SHIM shim_CompareStringW( DWORD l, DWORD f, LPCWSTR a, int na, LPCWSTR b, int nb )
{
	int	i, n;

	HIT( "CompareStringW" );
	if( na < 0 ) { na = 0; while( a[na] ) na++; }
	if( nb < 0 ) { nb = 0; while( b[nb] ) nb++; }
	n = na < nb ? na : nb;
	for( i = 0; i < n; i++ )
	{
		wchar_t x = a[i], y = b[i];
		if( f & 1 ) { if( x >= 'A' && x <= 'Z' ) x += 32; if( y >= 'A' && y <= 'Z' ) y += 32; }
		if( x != y ) return x < y ? 1 : 3;
	}
	return na == nb ? 2 : ( na < nb ? 1 : 3 );
}

static int SHIM shim_LCMapStringA( DWORD l, DWORD flags, LPCSTR src, int n, LPSTR dst, int dn )
{
	int	i;

	HIT( "LCMapStringA" );
	if( n < 0 ) n = (int)Q_strlen( src ) + 1;
	if( !dn ) return n;
	if( dn < n ) return 0;
	for( i = 0; i < n; i++ )
	{
		char c = src[i];
		if(( flags & 0x100 ) && c >= 'A' && c <= 'Z' ) c += 32;	// LCMAP_LOWERCASE
		if(( flags & 0x200 ) && c >= 'a' && c <= 'z' ) c -= 32;	// LCMAP_UPPERCASE
		dst[i] = c;
	}
	return n;
}

static int SHIM shim_LCMapStringW( DWORD l, DWORD flags, LPCWSTR src, int n, LPWSTR dst, int dn )
{
	int	i;

	HIT( "LCMapStringW" );
	if( n < 0 ) { n = 0; while( src[n] ) n++; n++; }
	if( !dn ) return n;
	if( dn < n ) return 0;
	for( i = 0; i < n; i++ )
	{
		wchar_t c = src[i];
		if(( flags & 0x100 ) && c >= 'A' && c <= 'Z' ) c += 32;
		if(( flags & 0x200 ) && c >= 'a' && c <= 'z' ) c -= 32;
		dst[i] = c;
	}
	return n;
}

static WORD PE_CharType( int c )
{
	WORD t = 0;

	if( c >= 'A' && c <= 'Z' ) t |= 0x001 | 0x100;		// C1_UPPER | C1_ALPHA
	if( c >= 'a' && c <= 'z' ) t |= 0x002 | 0x100;		// C1_LOWER | C1_ALPHA
	if( c >= '0' && c <= '9' ) t |= 0x004 | 0x080;		// C1_DIGIT | C1_XDIGIT
	if(( c >= 'A' && c <= 'F' ) || ( c >= 'a' && c <= 'f' )) t |= 0x080;
	if( c == ' ' || ( c >= 9 && c <= 13 )) t |= 0x008;		// C1_SPACE
	if( c == ' ' || c == 9 ) t |= 0x040;			// C1_BLANK
	if(( c >= 33 && c <= 47 ) || ( c >= 58 && c <= 64 ) || ( c >= 91 && c <= 96 ) || ( c >= 123 && c <= 126 )) t |= 0x010;	// C1_PUNCT
	if(( c >= 0 && c < 32 ) || c == 127 ) t |= 0x020;		// C1_CNTRL
	return t;
}

static BOOL SHIM shim_GetStringTypeA( DWORD l, DWORD type, LPCSTR s, int n, LPWORD out )
{
	int	i;

	HIT( "GetStringTypeA" );
	if( n < 0 ) n = (int)Q_strlen( s ) + 1;
	for( i = 0; i < n; i++ ) out[i] = (WORD)( type == 1 ? PE_CharType( (unsigned char)s[i] ) : 0 );
	return TRUE;
}

static BOOL SHIM shim_GetStringTypeW( DWORD type, LPCWSTR s, int n, LPWORD out )
{
	int	i;

	HIT( "GetStringTypeW" );
	if( n < 0 ) { n = 0; while( s[n] ) n++; n++; }
	for( i = 0; i < n; i++ ) out[i] = (WORD)( type == 1 && s[i] < 128 ? PE_CharType( s[i] ) : 0 );
	return TRUE;
}

#define SHIM_ENTRY( name )	{ #name, (void *)shim_##name }

static pe_import_t pe_shims[] =
{
	SHIM_ENTRY( CloseHandle ), SHIM_ENTRY( CompareStringA ), SHIM_ENTRY( CompareStringW ), SHIM_ENTRY( CreateDirectoryA ),
	SHIM_ENTRY( CreateFileA ), SHIM_ENTRY( CreateProcessA ), SHIM_ENTRY( DeleteCriticalSection ), SHIM_ENTRY( EnterCriticalSection ),
	SHIM_ENTRY( EnumSystemLocalesA ), SHIM_ENTRY( ExitProcess ), SHIM_ENTRY( FatalAppExitA ), SHIM_ENTRY( FlushFileBuffers ),
	SHIM_ENTRY( FreeEnvironmentStringsA ), SHIM_ENTRY( FreeEnvironmentStringsW ), SHIM_ENTRY( GetACP ), SHIM_ENTRY( GetCPInfo ),
	SHIM_ENTRY( GetCommandLineA ), SHIM_ENTRY( GetCurrentDirectoryA ), SHIM_ENTRY( GetCurrentProcess ), SHIM_ENTRY( GetCurrentThread ),
	SHIM_ENTRY( GetCurrentThreadId ), SHIM_ENTRY( GetDriveTypeA ), SHIM_ENTRY( GetEnvironmentStrings ), SHIM_ENTRY( GetEnvironmentStringsW ),
	SHIM_ENTRY( GetEnvironmentVariableA ), SHIM_ENTRY( GetFileType ), SHIM_ENTRY( GetLastError ), SHIM_ENTRY( GetLocaleInfoA ),
	SHIM_ENTRY( GetLocaleInfoW ), SHIM_ENTRY( GetLogicalDriveStringsA ), SHIM_ENTRY( GetModuleFileNameA ), SHIM_ENTRY( GetModuleHandleA ),
	SHIM_ENTRY( GetOEMCP ), SHIM_ENTRY( GetProcAddress ), SHIM_ENTRY( GetProcessHeap ), SHIM_ENTRY( GetStartupInfoA ),
	SHIM_ENTRY( GetStdHandle ), SHIM_ENTRY( GetStringTypeA ), SHIM_ENTRY( GetStringTypeW ), SHIM_ENTRY( GetTimeZoneInformation ),
	SHIM_ENTRY( GetUserDefaultLCID ), SHIM_ENTRY( GetVersion ), SHIM_ENTRY( GetVersionExA ), SHIM_ENTRY( HeapAlloc ),
	SHIM_ENTRY( HeapCreate ), SHIM_ENTRY( HeapDestroy ), SHIM_ENTRY( HeapFree ), SHIM_ENTRY( HeapReAlloc ),
	SHIM_ENTRY( HeapSize ), SHIM_ENTRY( InitializeCriticalSection ), SHIM_ENTRY( InterlockedDecrement ), SHIM_ENTRY( InterlockedIncrement ),
	SHIM_ENTRY( IsBadCodePtr ), SHIM_ENTRY( IsBadReadPtr ), SHIM_ENTRY( IsBadWritePtr ), SHIM_ENTRY( IsValidCodePage ),
	SHIM_ENTRY( IsValidLocale ), SHIM_ENTRY( LCMapStringA ), SHIM_ENTRY( LCMapStringW ), SHIM_ENTRY( LeaveCriticalSection ),
	SHIM_ENTRY( LoadLibraryA ), SHIM_ENTRY( MultiByteToWideChar ), SHIM_ENTRY( RaiseException ), SHIM_ENTRY( ReadFile ),
	SHIM_ENTRY( RtlUnwind ), SHIM_ENTRY( SetConsoleCtrlHandler ), SHIM_ENTRY( SetEndOfFile ), SHIM_ENTRY( SetEnvironmentVariableA ),
	SHIM_ENTRY( SetFilePointer ), SHIM_ENTRY( SetHandleCount ), SHIM_ENTRY( SetLastError ), SHIM_ENTRY( SetStdHandle ),
	SHIM_ENTRY( SetUnhandledExceptionFilter ), SHIM_ENTRY( Sleep ), SHIM_ENTRY( TerminateProcess ), SHIM_ENTRY( TlsAlloc ),
	SHIM_ENTRY( TlsFree ), SHIM_ENTRY( TlsGetValue ), SHIM_ENTRY( TlsSetValue ), SHIM_ENTRY( UnhandledExceptionFilter ),
	SHIM_ENTRY( VirtualAlloc ), SHIM_ENTRY( VirtualFree ), SHIM_ENTRY( WaitForSingleObject ), SHIM_ENTRY( WideCharToMultiByte ),
	SHIM_ENTRY( WriteFile ),
	SHIM_ENTRY( FindClose ), SHIM_ENTRY( FindFirstFileA ), SHIM_ENTRY( FindNextFileA ), SHIM_ENTRY( InterlockedExchange ),
	// ADVAPI32 (registry), Opposing Force only
	SHIM_ENTRY( RegCloseKey ), SHIM_ENTRY( RegDeleteKeyA ), SHIM_ENTRY( RegOpenKeyExA ), SHIM_ENTRY( RegQueryValueExA ),
	{ NULL, NULL }
};

static void *PE_FindShim( const char *name )
{
	int	i;

	for( i = 0; pe_shims[i].name; i++ )
		if( !Q_strcmp( name, pe_shims[i].name ))
			return pe_shims[i].fn;
	return NULL;
}

static void PE_TrapInstall( void )
{
	if( pe_filterSet ) return;
	SetUnhandledExceptionFilter( PE_UnhandledFilter );
	pe_filterSet = true;
	PE_Log( "exception logging is on" );
}

/*
=============
PE_SelfCheck

checks of the replacement functions that a test script can ask for: testexpect "pecheck <name>" 1
what: table, interlocked, findstruct, find, files. Returns 1 when it holds, 0 when not. The details go to the log.
=============
*/
int PE_SelfCheck( const char *what )
{
	int	i, j;

	if( !what ) return 0;

	if( !Q_stricmp( what, "table" ))
	{
		// every function this check is about is in the table the loader resolves imports against
		static const char *names[] = { "CreateFileA", "CreateDirectoryA", "FindFirstFileA", "FindNextFileA", "FindClose", "InterlockedExchange" };
		int	missing = 0;

		for( i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ )
		{
			for( j = 0; pe_shims[j].name; j++ )
				if( !Q_strcmp( pe_shims[j].name, names[i] )) break;
			if( !pe_shims[j].name ) { PE_Log( "selfcheck table: %s has no replacement", names[i] ); missing++; }
		}
		return missing == 0;
	}

	if( !Q_stricmp( what, "interlocked" ))
	{
		LONG	v = 5, old = shim_InterlockedExchange( &v, 9 );

		PE_Log( "selfcheck interlocked: returned %d (expected 5), value now %d (expected 9)", old, v );
		return old == 5 && v == 9;
	}

	if( !Q_stricmp( what, "findstruct" ))
	{
		// the DLL reads the file name at the offset of the Windows structure; the console's header must agree
		WIN32_FIND_DATA	fd;
		int		off = (int)( (char *)fd.cFileName - (char *)&fd );

		PE_Log( "selfcheck findstruct: sizeof %d, cFileName at %d (Windows: 320 and 44)", (int)sizeof( fd ), off );
		return sizeof( fd ) == 320 && off == 44;
	}

	if( !Q_stricmp( what, "find" ))
	{
		// list D:\tests\*.cfg through the replacements the way a DLL would, then a pattern nothing matches
		WIN32_FIND_DATA	fd;
		HANDLE		h;
		int		n = 0, bad = 0, closeOk, nomatch;

		memset( &fd, 0, sizeof( fd ));
		h = shim_FindFirstFileA( "/tests/any/*.cfg", &fd );
		if( h == INVALID_HANDLE_VALUE ) { PE_Log( "selfcheck find: FindFirstFile found nothing in /tests/any (error %u)", GetLastError() ); return 0; }
		do
		{
			int len = (int)Q_strlen( fd.cFileName );

			n++;
			if( len < 5 || Q_stricmp( fd.cFileName + len - 4, ".cfg" )) bad++;
		} while( shim_FindNextFileA( h, &fd ));
		closeOk = shim_FindClose( h );
		h = shim_FindFirstFileA( "/tests/*.nonexistent", &fd );
		nomatch = ( h == INVALID_HANDLE_VALUE );
		if( !nomatch ) shim_FindClose( h );
		PE_Log( "selfcheck find: %d file(s) listed, %d with a wrong name, close %s, a pattern with no match %s", n, bad, closeOk ? "ok" : "failed", nomatch ? "gives nothing (right)" : "found something (wrong)" );
		return n >= 1 && !bad && closeOk && nomatch;
	}

	if( !Q_stricmp( what, "files" ))
	{
		// forward slashes and a leading slash: make a folder, make it again (must fail, already there), write a file and read it back
		const char	*data = "abc";
		char		back[8];
		DWORD		got = 0, err;
		HANDLE		h;
		int		mk, again, wrote = 0, read = 0;

		int		rm1, rm2, rm3, rm4;
		DWORD		e1, e2, e3, e4;

		// leftovers of an earlier run first (their results are not part of the check)
		rm1 = RemoveDirectory( "D:\\tests\\pecheck_dir" ); e1 = rm1 ? 0 : GetLastError();
		rm2 = ( remove( "D:\\tests\\pecheck.tmp" ) == 0 ); e2 = rm2 ? 0 : GetLastError();
		mk = shim_CreateDirectoryA( "/tests/pecheck_dir", NULL );
		err = mk ? 0 : GetLastError();
		again = shim_CreateDirectoryA( "/tests/pecheck_dir", NULL );
		if( !mk && err == ERROR_ALREADY_EXISTS ) mk = 2;	// left by an earlier run (this console cannot remove it with RemoveDirectory): it exists, which is the answer
		err = GetLastError();
		rm3 = RemoveDirectory( "D:\\tests\\pecheck_dir" ); e3 = rm3 ? 0 : GetLastError();

		h = shim_CreateFileA( "/tests/pecheck.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
		if( h != INVALID_HANDLE_VALUE )
		{
			wrote = shim_WriteFile( h, data, 3, &got, NULL ) && got == 3;
			shim_CloseHandle( h );
		}
		memset( back, 0, sizeof( back ));
		h = shim_CreateFileA( "/tests/pecheck.tmp", GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
		if( h != INVALID_HANDLE_VALUE )
		{
			got = 0;
			read = shim_ReadFile( h, back, 3, &got, NULL ) && got == 3 && !Q_strncmp( back, data, 3 );
			shim_CloseHandle( h );
		}
		rm4 = ( remove( "D:\\tests\\pecheck.tmp" ) == 0 ); e4 = rm4 ? 0 : GetLastError();
		PE_Log( "selfcheck files: clean up before: folder %s (error %u), file %s (error %u); after: folder %s (error %u), file %s (error %u)",
			rm1 ? "removed" : "not removed", e1, rm2 ? "removed" : "not removed", e2, rm3 ? "removed" : "not removed", e3, rm4 ? "removed" : "not removed", e4 );
		PE_Log( "selfcheck files: folder made %s, made again %s (error %u, expected 183), file written %s, read back %s",
			mk == 2 ? "ok (it was there from an earlier run)" : mk ? "ok" : "FAILED", again ? "ok (wrong)" : "refused (right)", err, wrote ? "ok" : "FAILED", read ? "ok" : "FAILED" );
		return mk && !again && err == ERROR_ALREADY_EXISTS && wrote && read;
	}

	PE_Log( "selfcheck: unknown check \"%s\"", what );
	return 0;
}

/*
=============
PE_Report

what the DLL has used so far: modules and the replacement counters
=============
*/
void PE_Report( const char *when )
{
	int	i;

	PE_Log( "report (%s): %d module(s), %u calls through VirtualAlloc/VirtualFree, %d committed regions",
		when, pe_numModules, pe_hits, pe_numRegions );
	for( i = 0; i < pe_numModules; i++ )
	{
		pe_module_t *m = &pe_modules[i];
		PE_Log( "  %s: %s at 0x%08X, %u KB, preferred 0x%08X, %s", m->tag, m->path, (dword)m->base, m->size / 1024,
			m->preferred, m->attached ? "attached" : "not attached" );
	}
	for( i = 0; i < pe_numRegions; i++ )
		PE_Log( "  region %08X %u KB", (dword)pe_regions[i].base, pe_regions[i].size / 1024 );
}

static void PE_Report_f( void )
{
	PE_Report( "pereport" );
}

void PE_Init( void )
{
	static qboolean done = false;

	if( done ) return;
	done = true;
	Cmd_AddCommand( "pereport", PE_Report_f, "log the state of the loaded game DLL" );
}

#endif // _XBOX
