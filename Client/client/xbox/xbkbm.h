// xbkbm.h - USB keyboard and mouse on the Xbox (through the XDK's debug input devices)
//
// The XDK only documents these for development kits; whether a retail console reports them depends on the
// controller-port adapter. This module is a probe: it starts both device types, follows plug / unplug and logs what
// arrives (key presses, mouse buttons, movement). It does not feed anything to the game yet.
#ifndef XBKBM_H
#define XBKBM_H

typedef void (*XBKbm_LogFn)( const char *line );

// the two device types, for the XInitDevices list in SysInputXbox.cpp (PXPP_DEVICE_TYPE, as void *)
void *XBKbm_MouseType( void );
void *XBKbm_KeyboardType( void );

// call once after XInitDevices, and every frame with a function that prints one line to the log
void XBKbm_Init( void );
void XBKbm_Frame( XBKbm_LogFn log );
void XBKbm_SetVerbose( int on );
void XBKbm_MouseDelta( int *dx, int *dy );	// mouse movement since the last call
int XBKbm_Devices( void );			// the test framework: bit 1 a keyboard is open, bit 2 a mouse
void XBKbm_InjectMouse( int dx, int dy );	// the test framework: movement as if the mouse had made it
int XBKbm_Verbose( void );		// the kbm_debug cvar, or a file kb_debug.txt in the game folder	// kbm_debug: log every key too

#endif
