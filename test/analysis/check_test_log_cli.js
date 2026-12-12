// Command line: node test/analysis/check_test_log_cli.js [--play-floor KB] [--load-floor KB] <log> [<log> ...]
// Also runs under Bun. Exit status 1 if any log has a failure.
var fs = require( 'fs' );
var CheckTestLog = require( './check_test_log.js' );
var files = [], opt = {};
for( var i = 2; i < process.argv.length; i++ )
{
	var a = process.argv[i];
	if( a === '--play-floor' ) opt.playFloorKB = +process.argv[++i];
	else if( a === '--load-floor' ) opt.loadFloorKB = +process.argv[++i];
	else files.push( a );
}
if( !files.length ) { console.log( 'usage: check_test_log_cli.js [--play-floor KB] [--load-floor KB] <log> ...' ); process.exit( 2 ); }
var bad = 0;
files.forEach( function( f )
{
	var r = CheckTestLog.analyze( fs.readFileSync( f, 'latin1' ), opt );
	console.log( '== ' + f );
	console.log( CheckTestLog.report( r ) );
	if( !r.summary.ok ) bad++;
} );
process.exit( bad ? 1 : 0 );
