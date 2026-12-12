// Tests for check_test_log.js against the logs in test/analysis/fixtures. Run: bun test/analysis/check_test_log_test.js   (or node)
// The expected numbers for the real_* logs were counted with grep, not taken from the analyzer.
var fs = require( 'fs' ), path = require( 'path' );
var CheckTestLog = require( './check_test_log.js' );

var cases = [
	{ file: 'real_tour_opfor.log', expect: { fail: 0, warn: 1, maps: 38, expected: 38, done: true, lowPlay: 1636, lowLoad: 956, other: 1 } },
	{ file: 'real_tour_opfor_crash.log', expect: { fail: 3, maps: 6, expected: 43, done: false, pe: 2 } },
	{ file: 'real_kbm_keys.log', expect: { fail: 0, warn: 0, downs: 85, repeats: 47, ups: 38, lost: 0, moves: 15, stillDown: 0 } },
	{ file: 'real_kbm_lostkeys.log', expect: { fail: 0, warn: 16, lost: 16, perf: 33 } },
	{ file: 'syn_clean.log', expect: { fail: 0, warn: 0, other: 0, perf: 1 } },
	{ file: 'syn_tour_timeout.log', expect: { fail: 3, maps: 3, done: true } },
	{ file: 'syn_tour_died.log', expect: { fail: 3, maps: 1, done: false, pe: 2 } },
	{ file: 'syn_kbm_stuck_and_small.log', expect: { fail: 1, warn: 2, downs: 2, ups: 2, stillDown: 1, unmapped: 1 } },
	{ file: 'syn_kbm_queue_fail.log', expect: { fail: 1 } },
	{ file: 'syn_tests.log', expect: { fail: 5, warn: 1, tests: 4 } },
	{ file: 'syn_other_errors.log', expect: { fail: 0, warn: 2, other: 1 } }
];

function value( r, key )
{
	switch( key )
	{
	case 'fail': case 'warn': case 'info': return r.summary.counts[key];
	case 'maps': return r.tour.maps.length;
	case 'expected': return r.tour.expected;
	case 'done': return r.tour.done;
	case 'lowPlay': return r.summary.lowestPlay.playKB;
	case 'lowLoad': return r.summary.lowestLoad.loadKB;
	case 'other': return Object.keys( r.other ).length;
	case 'downs': case 'repeats': case 'ups': case 'lost': case 'moves': return r.kbm[key];
	case 'stillDown': return r.kbm.stillDown.length;
	case 'unmapped': return Object.keys( r.kbm.unmapped ).length;
	case 'perf': return r.perf.length;
	case 'pe': return r.pe;
	case 'tests': return r.tests.order.length;
	}
	throw new Error( 'unknown key ' + key );
}

var bad = 0, total = 0;
cases.forEach( function( c )
{
	var r = CheckTestLog.analyze( fs.readFileSync( path.join( __dirname, 'fixtures', c.file ), 'latin1' ) );
	Object.keys( c.expect ).forEach( function( k )
	{
		total++;
		var got = value( r, k );
		if( got !== c.expect[k] )
		{
			bad++;
			console.log( 'FAIL ' + c.file + ' ' + k + ': expected ' + c.expect[k] + ', got ' + got );
		}
	} );
} );

// the test results of syn_tests.log in detail
var t = CheckTestLog.analyze( fs.readFileSync( path.join( __dirname, 'fixtures', 'syn_tests.log' ), 'latin1' ) ).tests.byName;
function eq( what, got, want )
{
	total++;
	if( got !== want ) { bad++; console.log( 'FAIL ' + what + ': expected ' + want + ', got ' + got ); }
}
eq( 'ui_audio_values pass', t.ui_audio_values.pass, 1 );
eq( 'ui_audio_values fail', t.ui_audio_values.fail, 1 );
eq( 'ui_audio_values skip', t.ui_audio_values.skip, 1 );
eq( 'game_kbd_move fail', t.game_kbd_move.fail, 2 );
eq( 'sys_never_ends ended', t.sys_never_ends.ended, false );
eq( 'code name 103', CheckTestLog.codeName( 103 ), 'WRONG_VALUE' );
eq( 'code name 999', CheckTestLog.codeName( 999 ), 'CODE_999' );
eq( 'range 203', CheckTestLog.codeRange( 203 ), 'skip' );
eq( 'range 300', CheckTestLog.codeRange( 300 ), 'abort' );
eq( 'range 0', CheckTestLog.codeRange( 0 ), 'ok' );


// the same test run twice in one log: two separate runs, not one with doubled counts
var twice = CheckTestLog.analyze( [ 'TEST a BEGIN', 'TEST a step=1 PASS code=0 "x"', 'TEST a END pass=1 fail=0 skip=0 ms=5',
	'TEST a BEGIN', 'TEST a step=1 FAIL code=103 "y"', 'TEST a END pass=0 fail=1 skip=0 ms=5' ].join( String.fromCharCode( 10 ) ) ).tests;
eq( 'twice: two entries', twice.order.length, 2 );
eq( 'twice: first run passes', twice.byName['a (run 1)'].pass, 1 );
eq( 'twice: second run fails', twice.byName['a'].fail, 1 );

// options: a higher floor makes the real tour fail on its tightest map
var hi = CheckTestLog.analyze( fs.readFileSync( path.join( __dirname, 'fixtures', 'real_tour_opfor.log' ), 'latin1' ), { playFloorKB: 2000 } );
eq( 'play floor 2000 fails', hi.summary.counts.fail > 0, true );
// an empty log is not a failure
eq( 'empty log', CheckTestLog.analyze( '' ).summary.ok, true );
// CRLF line ends and a log with no prefix work the same
eq( 'crlf', CheckTestLog.analyze( 'TOUR start: 1 maps from a, 15 s on each\r\nTOUR begin a (1 of 1)\r\n' ).summary.counts.fail, 1 );

console.log( ( bad ? 'FAILED ' + bad : 'ok' ) + ' (' + total + ' checks)' );
process.exit( bad ? 1 : 0 );
