// xbkbm.cpp - see xbkbm.h
//
// The device tables and the mouse / keyboard structures only exist when these are defined before the XDK headers.
#define DEBUG_KEYBOARD
#define DEBUG_MOUSE
#include <xtl.h>
#include <stdio.h>

#include "xbkbm.h"
#include "../../engine/keydefs.h"	// the engine's key codes (K_ENTER, K_UPARROW ...)

#define XBKBM_PORTS	4

static HANDLE s_keyboard[XBKBM_PORTS];		// open keyboard handle per controller port (a keyboard that is not opened sends nothing)
static HANDLE s_mouse[XBKBM_PORTS];		// open mouse handle per controller port

// bit 1: a keyboard is open on some port, bit 2: a mouse (testneeds device, testget kbm)
int XBKbm_Devices( void )
{
	int port, mask = 0;

	for( port = 0; port < XBKBM_PORTS; port++ )
	{
		if( s_keyboard[port] ) mask |= 1;
		if( s_mouse[port] ) mask |= 2;
	}
	return mask;
}
static DWORD s_mouseLast[XBKBM_PORTS];		// packet number of the last state seen
static BYTE s_mouseButtons[XBKBM_PORTS];
static BOOL s_keyboardUp;				// the key queue exists
static BOOL s_keyboardTried;			// the queue has been tried (it is started on the first frame, not at start up)
static BOOL s_started;

// a keyboard is opened with explicit polling: automatic polling, with the LED output (Num / Caps / Scroll Lock)
// every 32 ms. The mouse works with the default (NULL), the keyboard did not deliver keys that way.
static void XBKbm_PollParams( XINPUT_POLLING_PARAMETERS *pp )
{
	pp->fAutoPoll = TRUE;
	pp->fInterruptOut = TRUE;
	pp->bInputInterval = 32;
	pp->bOutputInterval = 32;
	pp->ReservedMBZ1 = 0;
	pp->ReservedMBZ2 = 0;
}

// movement is summed and reported about every two seconds, not every frame
static int s_sumX, s_sumY, s_sumWheel;
static DWORD s_sumTime;

void *XBKbm_MouseType( void )
{
	return (void *)XDEVICE_TYPE_DEBUG_MOUSE;
}

void *XBKbm_KeyboardType( void )
{
	return (void *)XDEVICE_TYPE_DEBUG_KEYBOARD;
}

void XBKbm_Init( void )
{
	// the keystroke queue is not started here: this runs from a constructor before the game is up (see XBKbm_Keyboard)
	s_started = TRUE;
}

static XBKbm_LogFn s_log;		// set by XBKbm_Frame; plug / unplug and errors are always reported through it
static int s_verbose;			// kbm_debug: also log every key

static int s_fileFlag = -1;	// kb_debug.txt in the game folder: -1 not looked for yet

void XBKbm_SetVerbose( int on )
{
	s_verbose = on;
}

int XBKbm_Verbose( void )
{
	if( s_fileFlag < 0 )
		s_fileFlag = ( GetFileAttributes( "D:\\kb_debug.txt" ) != 0xFFFFFFFF );

	return s_verbose || s_fileFlag;
}

static char s_pending[512];	// lines said before the log function was known (the first keyboard messages)

static void XBKbm_Say( const char *line )
{
	if( s_log )
		s_log( line );
	else if( strlen( s_pending ) + strlen( line ) < sizeof( s_pending ))
		strcat( s_pending, line );
}

// ---------------------------------------------------------------------------------------------------------------
// key events for the engine: the keystrokes of the XDK, turned into key codes (and the typed character), waiting
// until the engine asks (StaticIN_XBoxKeyboardEvent, from Sys_SendKeyEvents)

typedef struct
{
	int key;		// engine key code, 0 for none
	int down;
	int ch;		// typed character for CL_CharEvent, 0 for none
} kbmEvent_t;

#define XBKBM_RING	64

static kbmEvent_t s_ring[XBKBM_RING];
static int s_ringHead, s_ringTail;
static int s_mods;			// modifier keys that are down: 1 Ctrl, 2 Shift, 4 Alt (as in the flags of a keystroke)

static void XBKbm_Push( int key, int down, int ch )
{
	int next = ( s_ringHead + 1 ) % XBKBM_RING;

	if( next == s_ringTail )
		s_ringTail = ( s_ringTail + 1 ) % XBKBM_RING;	// full: the oldest goes

	s_ring[s_ringHead].key = key;
	s_ring[s_ringHead].down = down;
	s_ring[s_ringHead].ch = ch;
	s_ringHead = next;
}

static int XBKbm_ModKey( int bit )
{
	return ( bit == 1 ) ? K_CTRL : ( bit == 2 ) ? K_SHIFT : K_ALT;
}

// the keystrokes carry the state of the modifier keys: press / release them for the engine when it changed
static void XBKbm_SyncMods( int now )
{
	int bit;

	for( bit = 1; bit <= 4; bit <<= 1 )
	{
		if(( now & bit ) != ( s_mods & bit ))
			XBKbm_Push( XBKbm_ModKey( bit ), ( now & bit ) != 0, 0 );
	}
	s_mods = now;
}

// Windows virtual key (what the XDK reports) -> engine key code; 0 for keys the engine has no code for
static int XBKbm_VkToKey( int vk )
{
	if( vk >= 0x41 && vk <= 0x5A ) return vk + 32;	// letters: lower case, as the engine names them
	if( vk >= 0x30 && vk <= 0x39 ) return vk;
	if( vk >= 0x60 && vk <= 0x69 ) return '0' + ( vk - 0x60 );	// keypad digits
	if( vk >= 0x70 && vk <= 0x7B ) return K_F1 + ( vk - 0x70 );

	switch( vk )
	{
	case 0x08: return K_BACKSPACE;
	case 0x09: return K_TAB;
	case 0x0D: return K_ENTER;
	case 0x13: return K_PAUSE;
	case 0x14: return K_CAPSLOCK;
	case 0x1B: return K_ESCAPE;
	case 0x20: return K_SPACE;
	case 0x21: return K_PGUP;
	case 0x22: return K_PGDN;
	case 0x23: return K_END;
	case 0x24: return K_HOME;
	case 0x25: return K_LEFTARROW;
	case 0x26: return K_UPARROW;
	case 0x27: return K_RIGHTARROW;
	case 0x28: return K_DOWNARROW;
	case 0x2D: return K_INS;
	case 0x2E: return K_DEL;
	case 0x6A: return '*';
	case 0x6B: return K_KP_PLUS;
	case 0x6D: return K_KP_MINUS;
	case 0x6E: return '.';
	case 0x6F: return K_KP_SLASH;
	case 0xBA: return ';';
	case 0xBB: return '=';
	case 0xBC: return ',';
	case 0xBD: return '-';
	case 0xBE: return '.';
	case 0xBF: return '/';
	case 0xC0: return '`';
	case 0xDB: return '[';
	case 0xDC: return '\\';
	case 0xDD: return ']';
	case 0xDE: return '\'';
	}
	return 0;
}

// a modifier key reported as a key of its own (some keyboards / drivers do): returns its bit, or 0
static int XBKbm_ModBit( int vk )
{
	if( vk == 0x11 || vk == 0xA2 || vk == 0xA3 ) return 1;
	if( vk == 0x10 || vk == 0xA0 || vk == 0xA1 ) return 2;
	if( vk == 0x12 || vk == 0xA4 || vk == 0xA5 ) return 4;
	return 0;
}



static int s_moveX, s_moveY;		// mouse movement not yet used by the view
static DWORD s_moveSince;		// when the first of it came

static void XBKbm_MouseButton( int key, int down )
{
	XBKbm_Push( key, down, 0 );
}

static void XBKbm_Mouse( void )
{
	DWORD insertions = 0, removals = 0;
	char line[160];
	int port;

	if( XGetDeviceChanges( XDEVICE_TYPE_DEBUG_MOUSE, &insertions, &removals ))
	{
		for( port = 0; port < XBKBM_PORTS; port++ )
		{
			if(( removals & ( 1 << port )) && s_mouse[port] )
			{
				XInputClose( s_mouse[port] );
				s_mouse[port] = NULL;
				_snprintf( line, sizeof( line ), "KBM: mouse removed from port %d\n", port + 1 );
				XBKbm_Say( line );
				if( s_mouseButtons[port] & XINPUT_DEBUG_MOUSE_LEFT_BUTTON ) XBKbm_MouseButton( K_MOUSE1, 0 );
				if( s_mouseButtons[port] & XINPUT_DEBUG_MOUSE_RIGHT_BUTTON ) XBKbm_MouseButton( K_MOUSE2, 0 );
				if( s_mouseButtons[port] & XINPUT_DEBUG_MOUSE_MIDDLE_BUTTON ) XBKbm_MouseButton( K_MOUSE3, 0 );
				s_mouseButtons[port] = 0;
			}

			if( insertions & ( 1 << port ))
			{
				s_mouse[port] = XInputOpen( XDEVICE_TYPE_DEBUG_MOUSE, port, XDEVICE_NO_SLOT, NULL );
				s_mouseLast[port] = 0;
				s_mouseButtons[port] = 0;
				_snprintf( line, sizeof( line ), "KBM: mouse found on port %d%s\n", port + 1, s_mouse[port] ? "" : " (XInputOpen failed)" );
				XBKbm_Say( line );
			}
		}
	}

	for( port = 0; port < XBKBM_PORTS; port++ )
	{
		XINPUT_STATE state;
		BYTE changed;
		int wheel;

		if( !s_mouse[port] || XInputGetState( s_mouse[port], &state ) != ERROR_SUCCESS )
			continue;

		if( state.dwPacketNumber == s_mouseLast[port] )
			continue;
		s_mouseLast[port] = state.dwPacketNumber;

		if( state.DebugMouse.cMickeysX || state.DebugMouse.cMickeysY )
		{
			if( !s_moveX && !s_moveY )
				s_moveSince = GetTickCount();
			s_moveX += state.DebugMouse.cMickeysX;
			s_moveY += state.DebugMouse.cMickeysY;
		}

		changed = (BYTE)( state.DebugMouse.bButtons ^ s_mouseButtons[port] );
		if( changed )
		{
			if( XBKbm_Verbose( ))
			{
				_snprintf( line, sizeof( line ), "KBM: mouse buttons %02X\n", state.DebugMouse.bButtons );
				XBKbm_Say( line );
			}

			if( changed & XINPUT_DEBUG_MOUSE_LEFT_BUTTON ) XBKbm_MouseButton( K_MOUSE1, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_LEFT_BUTTON ) != 0 );
			if( changed & XINPUT_DEBUG_MOUSE_RIGHT_BUTTON ) XBKbm_MouseButton( K_MOUSE2, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_RIGHT_BUTTON ) != 0 );
			if( changed & XINPUT_DEBUG_MOUSE_MIDDLE_BUTTON ) XBKbm_MouseButton( K_MOUSE3, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_MIDDLE_BUTTON ) != 0 );
			if( changed & XINPUT_DEBUG_MOUSE_XBUTTON1 ) XBKbm_MouseButton( K_MOUSE4, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_XBUTTON1 ) != 0 );
			if( changed & XINPUT_DEBUG_MOUSE_XBUTTON2 ) XBKbm_MouseButton( K_MOUSE5, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_XBUTTON2 ) != 0 );
			s_mouseButtons[port] = state.DebugMouse.bButtons;
		}

		// the wheel: one press and release of the wheel key per notch (a notch is 120 on some mice, 1 on others)
		wheel = state.DebugMouse.cWheel;
		if( wheel )
		{
			int notches = ( wheel < 0 ? -wheel : wheel ) / 120;
			int key = ( wheel > 0 ) ? K_MWHEELUP : K_MWHEELDOWN;

			if( notches < 1 ) notches = 1;
			if( notches > 4 ) notches = 4;

			if( XBKbm_Verbose( ))
			{
				_snprintf( line, sizeof( line ), "KBM: mouse wheel %d\n", wheel );
				XBKbm_Say( line );
			}

			while( notches-- )
			{
				XBKbm_Push( key, 1, 0 );
				XBKbm_Push( key, 0, 0 );
			}
		}
	}
}

// the engine moves the menu cursor with it while a menu is up (Sys_SendKeyEvents)
extern "C" void StaticIN_XBoxMouseDelta( int *dx, int *dy )
{
	XBKbm_MouseDelta( dx, dy );
}

// the mouse movement since the last call, for the view (inputw32.cpp); movement that is older than a tenth of
// a second (made while a menu was up) is dropped, so the view does not jump when the game comes back
void XBKbm_MouseDelta( int *dx, int *dy )
{
	if(( s_moveX || s_moveY ) && GetTickCount() - s_moveSince > 100 )
		s_moveX = s_moveY = 0;

	*dx = s_moveX;
	*dy = s_moveY;
	s_moveX = s_moveY = 0;
}

// test framework (kbm_mouse): the same accumulator the mouse fills
void XBKbm_InjectMouse( int dx, int dy )
{
	s_moveX += dx;
	s_moveY += dy;
	s_moveSince = GetTickCount();
}


// Keys that are down. The XDK keeps 64 key events in its queue, and a held key adds a repeat every 100 ms (only the
// newest key repeats: the others are quiet while they are held, so quiet does not mean released). A level change
// blocks the game for ten seconds or more with nothing reading the queue, which fills it and loses the "key up" of
// a key let go meanwhile; the game would then keep that key down for ever. So after a stall of this length every
// key is released: the keys that are still held come back through the key events that follow (the repeat of the
// newest one) or by pressing them again.
#define XBKBM_STALL_MS	3000

static unsigned char s_held[256];
static DWORD s_lastPump;

static void XBKbm_ReleaseAfterStall( void )
{
	DWORD now = GetTickCount();
	int key, count = 0;

	if( s_lastPump && now - s_lastPump > XBKBM_STALL_MS )
	{
		for( key = 0; key < 256; key++ )
		{
			if( s_held[key] )
			{
				s_held[key] = 0;
				XBKbm_Push( key, 0, 0 );
				count++;
			}
		}

		if( count )
		{
			char line[96];

			_snprintf( line, sizeof( line ), "KBM: %d key(s) released after a %lu ms stall (key ups may have been lost)\n", count, now - s_lastPump );
			XBKbm_Say( line );
		}
	}

	s_lastPump = now;
}

// starts the queue and opens keyboards as they appear; then turns what the XDK has queued into engine events
static void XBKbm_Keyboard( void )
{
	static DWORD s_lastMask = 0xFFFFFFFF;
	static DWORD s_lastRc = 0xFFFFFFFF;
	XINPUT_DEBUG_KEYSTROKE ks;
	char line[128];
	DWORD mask, insertions = 0, removals = 0;
	int count = 0;

	// the queue is started BEFORE any keyboard is opened (XBMC does it in this order; with the queue started after the
	// keyboard was opened, no key ever arrived)
	if( !s_keyboardTried )
	{
		// the queue takes key presses and releases, with the repeat of a held key; no ASCII-only filter, which would
		// hide Shift, Ctrl and the arrow keys
		XINPUT_DEBUG_KEYQUEUE_PARAMETERS params;
		DWORD rc;

		params.dwFlags = XINPUT_DEBUG_KEYQUEUE_FLAG_KEYDOWN | XINPUT_DEBUG_KEYQUEUE_FLAG_KEYREPEAT | XINPUT_DEBUG_KEYQUEUE_FLAG_KEYUP;
		params.dwQueueSize = 64;
		params.dwRepeatDelay = 400;
		params.dwRepeatInterval = 100;

		rc = XInputDebugInitKeyboardQueue( &params );
		s_keyboardUp = ( rc == ERROR_SUCCESS );
		s_keyboardTried = TRUE;
		_snprintf( line, sizeof( line ), "KBM: keyboard queue start returned %lu (%s)\n", rc, s_keyboardUp ? "ok" : "failed, keys will not be read" );
		XBKbm_Say( line );
	}

	// say when a keyboard appears or goes, and open it: the queue only receives keys from keyboards that are open
	if( XGetDeviceChanges( XDEVICE_TYPE_DEBUG_KEYBOARD, &insertions, &removals ))
	{
		int port;

		for( port = 0; port < XBKBM_PORTS; port++ )
		{
			if(( removals & ( 1 << port )) && s_keyboard[port] )
			{
				XInputClose( s_keyboard[port] );
				s_keyboard[port] = NULL;
				_snprintf( line, sizeof( line ), "KBM: keyboard closed on port %d\n", port + 1 );
				XBKbm_Say( line );
				XBKbm_SyncMods( 0 );	// keys that were down when it was pulled out are not held forever
				{
					int k;
					for( k = 0; k < 256; k++ )
					{
						if( s_held[k] ) { s_held[k] = 0; XBKbm_Push( k, 0, 0 ); }
					}
				}
			}

			if( insertions & ( 1 << port ))
			{
				XINPUT_POLLING_PARAMETERS pp;

				XBKbm_PollParams( &pp );
				s_keyboard[port] = XInputOpen( XDEVICE_TYPE_DEBUG_KEYBOARD, port, XDEVICE_NO_SLOT, &pp );
				_snprintf( line, sizeof( line ), "KBM: keyboard opened on port %d%s\n", port + 1, s_keyboard[port] ? "" : " (XInputOpen failed)" );
				XBKbm_Say( line );
			}
		}

		mask = XGetDevices( XDEVICE_TYPE_DEBUG_KEYBOARD );
		if( mask != s_lastMask )
		{
			_snprintf( line, sizeof( line ), "KBM: keyboards present (port mask %08X)%s\n", mask, mask ? "" : " - none" );
			XBKbm_Say( line );
			s_lastMask = mask;
		}
	}

	if( !s_keyboardUp )
		return;

	XBKbm_ReleaseAfterStall();

	// at most 32 per call, so a stuck queue cannot stall the game
	while( count++ < 32 )
	{
		DWORD rc = XInputDebugGetKeystroke( &ks );
		int vk, keyUp, modBit, key, ch;

		if( rc != s_lastRc )
		{
			// "nothing waiting" (38) is the normal answer; anything else that is not a key is worth seeing
			if( XBKbm_Verbose( ) || ( rc != ERROR_SUCCESS && rc != ERROR_HANDLE_EOF ))
			{
				_snprintf( line, sizeof( line ), "KBM: keystroke read returned %lu\n", rc );
				XBKbm_Say( line );
			}
			s_lastRc = rc;
		}

		if( rc != ERROR_SUCCESS )
			break;

		vk = ks.VirtualKey;
		keyUp = ( ks.Flags & XINPUT_DEBUG_KEYSTROKE_FLAG_KEYUP ) != 0;
		modBit = XBKbm_ModBit( vk );

		if( XBKbm_Verbose( ))
		{
			_snprintf( line, sizeof( line ), "KBM: key %s vk %02X ascii '%c' flags %02X%s\n", keyUp ? "up  " : "down", vk,
				( ks.Ascii >= 32 && ks.Ascii < 127 ) ? ks.Ascii : '.', ks.Flags,
				( ks.Flags & XINPUT_DEBUG_KEYSTROKE_FLAG_REPEAT ) ? " (repeat)" : "" );
			XBKbm_Say( line );
		}

		if( modBit )
		{
			// a modifier as a key of its own
			XBKbm_SyncMods( keyUp ? ( s_mods & ~modBit ) : ( s_mods | modBit ));
			continue;
		}

		XBKbm_SyncMods( ks.Flags & 7 );	// Ctrl 1, Shift 2, Alt 4

		key = XBKbm_VkToKey( vk );
		if( !key )
		{
			// a key the engine has no code for: say so (always), so a missing mapping is found quickly
			if( !keyUp )
			{
				_snprintf( line, sizeof( line ), "KBM: key vk %02X ascii %d is not mapped\n", vk, ks.Ascii );
				XBKbm_Say( line );
			}
			continue;
		}

		// a typed character goes to the console and the menus (key down and repeat only; not with Ctrl, not Alt)
		ch = 0;
		if( !keyUp && ks.Ascii >= 32 && ks.Ascii < 127 && !( ks.Flags & ( XINPUT_DEBUG_KEYSTROKE_FLAG_CTRL | XINPUT_DEBUG_KEYSTROKE_FLAG_ALT )))
			ch = (unsigned char)ks.Ascii;

		XBKbm_Push( key, !keyUp, ch );

		if( key < 256 )
		{
			s_held[key] = !keyUp;
		}
	}

}

// the engine asks for the next event (see Sys_SendKeyEvents); returns 0 when there are none
extern "C" int StaticIN_XBoxKeyboardEvent( int *key, int *down, int *ch )
{
	if( !s_started )
		return 0;

	if( s_ringHead == s_ringTail )
		XBKbm_Keyboard();

	if( s_ringHead == s_ringTail )
		return 0;

	*key = s_ring[s_ringTail].key;
	*down = s_ring[s_ringTail].down;
	*ch = s_ring[s_ringTail].ch;
	s_ringTail = ( s_ringTail + 1 ) % XBKBM_RING;
	return 1;
}

void XBKbm_Frame( XBKbm_LogFn log )
{
	if( !s_started || !log )
		return;

	s_log = log;
	if( s_pending[0] )
	{
		log( s_pending );
		s_pending[0] = 0;
	}
	XBKbm_Mouse();
	XBKbm_Keyboard();	// also finds keyboards that are plugged in while the engine is not asking for keys
}
