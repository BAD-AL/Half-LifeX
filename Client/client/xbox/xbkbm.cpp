// xbkbm.cpp - see xbkbm.h
//
// The device tables and the mouse / keyboard structures only exist when these are defined before the XDK headers.
#define DEBUG_KEYBOARD
#define DEBUG_MOUSE
#include <xtl.h>
#include <stdio.h>

#include "xbkbm.h"

#define XBKBM_PORTS	4

static HANDLE s_keyboard[XBKBM_PORTS];		// open keyboard handle per controller port (a keyboard that is not opened sends nothing)
static HANDLE s_mouse[XBKBM_PORTS];		// open mouse handle per controller port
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
	// the keystroke queue is not started here: this runs from a constructor before the game is up, and the first
	// version of this probe saw a keyboard but no keys (the start may have failed unseen). See XBKbm_Keyboard.
	s_started = TRUE;
}

static void XBKbm_Mouse( XBKbm_LogFn log )
{
	DWORD insertions = 0, removals = 0;
	char line[128];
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
				log( line );
			}

			if( insertions & ( 1 << port ))
			{
				s_mouse[port] = XInputOpen( XDEVICE_TYPE_DEBUG_MOUSE, port, XDEVICE_NO_SLOT, NULL );
				s_mouseLast[port] = 0;
				s_mouseButtons[port] = 0;
				_snprintf( line, sizeof( line ), "KBM: mouse found on port %d%s\n", port + 1, s_mouse[port] ? "" : " (XInputOpen failed)" );
				log( line );
			}
		}
	}

	for( port = 0; port < XBKBM_PORTS; port++ )
	{
		XINPUT_STATE state;

		if( !s_mouse[port] || XInputGetState( s_mouse[port], &state ) != ERROR_SUCCESS )
			continue;

		if( state.dwPacketNumber == s_mouseLast[port] )
			continue;
		s_mouseLast[port] = state.dwPacketNumber;

		s_sumX += state.DebugMouse.cMickeysX;
		s_sumY += state.DebugMouse.cMickeysY;
		s_sumWheel += state.DebugMouse.cWheel;

		if( state.DebugMouse.bButtons != s_mouseButtons[port] )
		{
			_snprintf( line, sizeof( line ), "KBM: mouse buttons %02X (left %d right %d middle %d x1 %d x2 %d)\n", state.DebugMouse.bButtons,
				( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_LEFT_BUTTON ) != 0, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_RIGHT_BUTTON ) != 0,
				( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_MIDDLE_BUTTON ) != 0, ( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_XBUTTON1 ) != 0,
				( state.DebugMouse.bButtons & XINPUT_DEBUG_MOUSE_XBUTTON2 ) != 0 );
			log( line );
			s_mouseButtons[port] = state.DebugMouse.bButtons;
		}
	}

	if(( s_sumX || s_sumY || s_sumWheel ) && GetTickCount() - s_sumTime >= 2000 )
	{
		_snprintf( line, sizeof( line ), "KBM: mouse moved x %d y %d wheel %d (sum of the last two seconds)\n", s_sumX, s_sumY, s_sumWheel );
		log( line );
		s_sumX = s_sumY = s_sumWheel = 0;
		s_sumTime = GetTickCount();
	}
	else if( !s_sumX && !s_sumY && !s_sumWheel )
		s_sumTime = GetTickCount();
}

static void XBKbm_Keyboard( XBKbm_LogFn log )
{
	static DWORD s_lastMask = 0xFFFFFFFF;
	XINPUT_DEBUG_KEYSTROKE key;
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
		log( line );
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
				log( line );
			}

			if( insertions & ( 1 << port ))
			{
				XINPUT_POLLING_PARAMETERS pp;

				XBKbm_PollParams( &pp );
				s_keyboard[port] = XInputOpen( XDEVICE_TYPE_DEBUG_KEYBOARD, port, XDEVICE_NO_SLOT, &pp );
				_snprintf( line, sizeof( line ), "KBM: keyboard opened on port %d%s\n", port + 1, s_keyboard[port] ? "" : " (XInputOpen failed)" );
				log( line );
			}
		}

		mask = XGetDevices( XDEVICE_TYPE_DEBUG_KEYBOARD );
		if( mask != s_lastMask )
		{
			_snprintf( line, sizeof( line ), "KBM: keyboards present (port mask %08X)%s\n", mask, mask ? "" : " - none" );
			log( line );
			s_lastMask = mask;
		}
	}

	if( !s_keyboardUp )
		return;

	// at most 16 per frame, so a stuck queue cannot stall the game
	while( count++ < 16 )
	{
		static DWORD s_lastRc = 0xFFFFFFFF;
		DWORD rc = XInputDebugGetKeystroke( &key );

		if( rc != s_lastRc )
		{
			// the code that means "nothing waiting" is logged once, then only when it changes
			_snprintf( line, sizeof( line ), "KBM: keystroke read returned %lu\n", rc );
			log( line );
			s_lastRc = rc;
		}

		if( rc != ERROR_SUCCESS )
			break;

		_snprintf( line, sizeof( line ), "KBM: key %s vk %02X ascii '%c' flags %02X%s\n",
			( key.Flags & XINPUT_DEBUG_KEYSTROKE_FLAG_KEYUP ) ? "up  " : "down", key.VirtualKey,
			( key.Ascii >= 32 && key.Ascii < 127 ) ? key.Ascii : '.', key.Flags,
			( key.Flags & XINPUT_DEBUG_KEYSTROKE_FLAG_REPEAT ) ? " (repeat)" : "" );
		log( line );
	}
}

void XBKbm_Frame( XBKbm_LogFn log )
{
	if( !s_started || !log )
		return;

	XBKbm_Mouse( log );
	XBKbm_Keyboard( log );
}
