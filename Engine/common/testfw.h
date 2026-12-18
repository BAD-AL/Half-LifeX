/*
testfw.h - the test framework (Xbox): scripts in D:\tests are run from the Tests menu, check state through
getters and write TEST lines to the log. Everything is switched on by the folder D:\tests; without it nothing
is registered. See notes/TestPlan.html and notes/test_theory/README.html.
*/
#ifndef TESTFW_H
#define TESTFW_H

// Result codes. The same list is in tools/check_test_log.js (CODES): keep them in step.
// 0-99 success and notes, 100-199 failures, 200-299 skips, 300 and up aborts.
#define TEST_OK			0
#define TEST_INFO			1
#define TEST_E_TIMEOUT		100	// testwaitfor or the test limit ran out
#define TEST_E_NO_ITEM		101	// no menu item with that label
#define TEST_E_OUT_OF_RANGE		102	// value outside the allowed limits
#define TEST_E_WRONG_VALUE		103	// value differs from the expected one
#define TEST_E_WRONG_SCREEN		104	// a different screen is up
#define TEST_E_WRONG_STATE		105	// for example an item hidden when it should be visible
#define TEST_E_NOT_READY		106	// the state needed (a game running, the menu up) is not there
#define TEST_E_UNKNOWN_GET		107	// testget name not in the table
#define TEST_E_BAD_ARGS		108	// command used wrongly
#define TEST_SKIP_GAME		200	// needs another game
#define TEST_SKIP_MODE		201	// needs a game running, or the menu
#define TEST_SKIP_DEVICE		202	// needs a USB keyboard or mouse that is not plugged in
#define TEST_SKIP_MEMORY		203	// not enough free memory
#define TEST_ABORTED		300	// stopped by the user or the watchdog
#define TEST_EXCEPTION		301	// the loader reported an exception during the run

// what a getter returns (testget <name>)
typedef struct
{
	float		v;		// the value, or x of a vector
	float		x, y, z;		// a vector (origin, angles, a pixel's R G B)
	char		s[128];		// a string (the weapon, the map)
	qboolean		isStr;
	qboolean		isVec;
	int		err;		// 0, or a TEST_E_ code: the value is not available
} testval_t;

// provided by the server (sv_cmds.c) and the client (cl_cmds.c): return true when the name is theirs
qboolean SV_TestGet( const char *name, int argc, const char **argv, testval_t *out );
qboolean CL_TestGet( const char *name, int argc, const char **argv, testval_t *out );
int CL_TestSnapshot( const char *name, int *w, int *h, char *msg, int size );	// cl_scrn.c: 0, or the code of the skip / failure
void Test_SnapDone( int ok, const char *file, int w, int h );	// the picture was taken (or not)
qboolean CL_TestOp( int op, float *v );	// the client DLL: 1 mouse, 2 sticks, 3 last command, 4 reset peaks

qboolean Sys_TestsFolderExists( void );		// D:\tests
void Test_Init( void );				// registers the commands and cvars (only when D:\tests exists)
void Test_UnknownCommand( const char *text );	// an unknown command line while a test runs (outside a game)
qboolean Test_IsActive( void );			// between testbegin and testend
qboolean Test_Waiting( void );			// Cbuf_Execute: a testwait / testwaitfor is pending
void Test_Report( const char *level, int code, const char *text );	// the menu's test commands: one step in the log
void Test_Draw( void );				// top left of the screen: the running test, or how the last one ended
qboolean Cbuf_IsExecuting( void );		// cmd.c: a script line is running
void Cbuf_ResetDepth( void );			// cmd.c: after an aborted frame nothing is inside Cbuf_Execute
int Cbuf_Depth( void );				// cmd.c: how deep Cbuf_Execute is (the stall report)
const char *Cbuf_Peek( void );			// cmd.c: the start of the text waiting in the buffer (the stall report)
int Cbuf_Size( void );				// cmd.c: the command buffer, so injected keys run before the rest of the script
void Cbuf_MoveToFront( int from );
void Test_Frame( void );				// once a frame: watchdog, frame rate

// the settings (config.cfg, opengl.cfg, video.cfg) are not written while a test runs
extern qboolean Host_SettingsLocked;

#endif // TESTFW_H
