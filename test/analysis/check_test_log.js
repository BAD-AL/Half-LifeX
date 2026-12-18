// Half-LifeX log checker. Plain JavaScript, no dependencies: runs in a browser (check_test_log.html) and under Node or Bun.
//
//   CheckTestLog.analyze( text, options ) -> { findings, tour, perf, kbm, tests, other, lines }
//
// A finding is { sev: 'fail' | 'warn' | 'info', area, line, text }. Every log format is parsed in one place (FORMATS), so a
// change in what the game prints is a change to one regular expression.
( function( root, factory )
{
	if( typeof module === 'object' && module.exports ) module.exports = factory();
	else root.CheckTestLog = factory();
}( typeof self !== 'undefined' ? self : this, function()
{
	'use strict';

	// ---- result codes: the same list as Engine/common/test_codes.h (keep them in step) ----
	var CODES = {
		0: 'OK', 1: 'INFO',
		100: 'TIMEOUT', 101: 'NO_ITEM', 102: 'OUT_OF_RANGE', 103: 'WRONG_VALUE', 104: 'WRONG_SCREEN', 105: 'WRONG_STATE',
		106: 'NOT_READY', 107: 'UNKNOWN_GET', 108: 'BAD_ARGS',
		200: 'SKIP_GAME', 201: 'SKIP_MODE', 202: 'SKIP_DEVICE', 203: 'SKIP_MEMORY',
		300: 'ABORTED', 301: 'EXCEPTION'
	};

	function codeName( code )
	{
		return CODES[code] || ( 'CODE_' + code );
	}

	function codeRange( code )
	{
		if( code < 100 ) return 'ok';
		if( code < 200 ) return 'failure';
		if( code < 300 ) return 'skip';
		return 'abort';
	}

	// ---- what the game prints (one place) ----
	var FORMATS = {
		prefix:     /^\[\s*(-?\d+)\]\s?(.*)$/,		// "[ 12728] message": free physical memory in KB, then the text
		tourStart:  /^TOUR start: (\d+) maps from ([^\s,]+)/,
		tourBegin:  /^TOUR begin (\S+) \((\d+) of (\d+)\)/,
		tourMap:    /^TOUR map=(\S+) loadmin=(\d+)KB active=(\d+)KB playmin=(\d+)KB save=(\S+) menu=(\S+)/,
		tourTimeout:/^TOUR map=(\S+) TIMEOUT/,
		tourEnd:    /^TOUR (done|stopped)\s*$/,
		perf:       /^PERF (\S+): (\d+) fps average, worst frame (\d+) ms, sounds read (\d+), released (\d+), light style changes (\d+)/,
		peFault:    /^PE: (=====\s*EXCEPTION|access violation)/,
		kbmKey:     /^KBM: key (down|up)\s+vk ([0-9A-Fa-f]+) ascii '(.*)' flags ([0-9A-Fa-f]+)( \(repeat\))?/,
		kbmUnmapped:/^KBM: key vk ([0-9A-Fa-f]+) ascii (-?\d+) is not mapped/,
		kbmLost:    /^KBM: key (\d+) released \(its key up was missed\)/,
		kbmStall:   /^KBM: (\d+) key\(s\) released after a (\d+) ms stall/,
		kbmQueue:   /^KBM: keyboard queue start returned (\d+) \((.*)\)/,
		kbmOpen:    /^KBM: (keyboard opened|keyboard closed|mouse found|mouse removed) on port (\d+)/,
		kbmMove:    /^KBM: keys give forward (-?\d+) side (-?\d+)/,
		// the test framework (not built yet: these three are a proposal, see the test framework plan)
		testBegin:  /^TEST (\S+) BEGIN\b/,
		testLine:   /^TEST (\S+) step=(\d+) (PASS|FAIL|SKIP|INFO) code=(\d+)(?: "(.*)")?\s*$/,
		testEnd:    /^TEST (\S+) END pass=(\d+) fail=(\d+) skip=(\d+)/
	};

	// lines that are known to be harmless; anything else that says Error or Warning is counted and listed
	var KNOWN = [
		/^Warning: FS_LoadImage: couldn't load "gfx[\\\/]shell[\\\/](min|cls)_[nfd]"/,
		/^Warning: FS_LoadImage: couldn't load "gfx[\\\/]shell[\\\/]splashlogo"/,	// an optional picture
		/^Warning: FS_LoadSound: couldn't load "media\\launch_/,
		/^Error: sound\/media\\launch_\w+\.wav couldn't load/,
		/^FS_OpenStream: couldn't open "media\\gamestartup"/,
		/^couldn't exec (userconfig|joystick|autoexec)\.cfg/,
		/^Error: can't register variable '(servercfgfile|mapcyclefile|lservercfgfile)', is already defined/,
		/^GL_CheckExtension: GL_ARB_multitexture - failed/
	];

	var DEFAULTS = {
		playFloorKB: 1000,	// lowest free memory while playing a map
		loadFloorKB: 800,	// lowest free memory while a map loads
		fpsWarn: 15,		// average frame rate below this on a PERF line
		smallMove: 50		// a keyboard move value between 1 and this is suspect; only reliable once a getter logs the value the server gets
	};

	function analyze( text, options )
	{
		var opt = {}, k;
		for( k in DEFAULTS ) opt[k] = DEFAULTS[k];
		if( options ) for( k in options ) opt[k] = options[k];

		var lines = String( text ).split( /\r?\n/ );
		var res = {
			lines: lines.length,
			findings: [],
			tour: { maps: [], started: null, begun: null, done: false, stopped: false, expected: 0, timeouts: 0 },
			perf: [],
			kbm: { downs: 0, ups: 0, repeats: 0, lost: 0, stalls: 0, unmapped: {}, moves: 0, devices: [], stillDown: [] },
			tests: { byName: {}, order: [] },
			other: {},
			pe: 0
		};
		var down = {};		// vk -> line number where it went down
		var curTest = null;

		function add( sev, area, line, text )
		{
			res.findings.push( { sev: sev, area: area, line: line, text: text } );
		}

		function test( name )
		{
			var t = res.tests.byName[name];
			if( !t )
			{
				t = res.tests.byName[name] = { name: name, began: false, ended: false, pass: 0, fail: 0, skip: 0, info: 0, steps: [], summary: null };
				res.tests.order.push( name );
			}
			return t;
		}

		for( var i = 0; i < lines.length; i++ )
		{
			var raw = lines[i];
			if( !raw ) continue;
			var no = i + 1, m = FORMATS.prefix.exec( raw );
			var msg = m ? m[2] : raw;

			// tour
			if(( m = FORMATS.tourStart.exec( msg )))
			{
				res.tour.started = m[2];
				res.tour.expected = +m[1];
			}
			else if(( m = FORMATS.tourBegin.exec( msg )))
			{
				res.tour.begun = m[1];
			}
			else if(( m = FORMATS.tourTimeout.exec( msg )))
			{
				res.tour.timeouts++;
				add( 'fail', 'tour', no, 'map ' + m[1] + ': the level did not load (TIMEOUT)' );
			}
			else if(( m = FORMATS.tourMap.exec( msg )))
			{
				var t = { map: m[1], loadKB: +m[2], activeKB: +m[3], playKB: +m[4], save: m[5], menu: m[6], line: no };
				res.tour.maps.push( t );
				if( t.save !== 'ok' ) add( 'fail', 'tour', no, 'map ' + t.map + ': save ' + t.save );
				if( t.menu !== 'ok' ) add( 'fail', 'tour', no, 'map ' + t.map + ': pause menu ' + t.menu );
				if( t.playKB < opt.playFloorKB ) add( 'fail', 'tour', no, 'map ' + t.map + ': ' + t.playKB + ' KB free while playing, below ' + opt.playFloorKB );
				if( t.loadKB < opt.loadFloorKB ) add( 'fail', 'tour', no, 'map ' + t.map + ': ' + t.loadKB + ' KB free while loading, below ' + opt.loadFloorKB );
			}
			else if(( m = FORMATS.tourEnd.exec( msg )))
			{
				if( m[1] === 'done' ) res.tour.done = true;
				else res.tour.stopped = true;
			}
			// performance
			else if(( m = FORMATS.perf.exec( msg )))
			{
				var p = { map: m[1], fps: +m[2], worstMs: +m[3], line: no };
				res.perf.push( p );
				if( p.fps < opt.fpsWarn ) add( 'warn', 'perf', no, p.map + ': ' + p.fps + ' fps average (worst frame ' + p.worstMs + ' ms)' );
			}
			// loader fault
			else if( FORMATS.peFault.test( msg ))
			{
				res.pe++;
				add( 'fail', 'log', no, msg );
			}
			// keyboard and mouse
			else if(( m = FORMATS.kbmKey.exec( msg )))
			{
				var vk = m[2].toUpperCase();
				if( m[1] === 'down' )
				{
					res.kbm.downs++;
					if( m[5] ) res.kbm.repeats++;
					else down[vk] = no;
				}
				else
				{
					res.kbm.ups++;
					if( down[vk] === undefined ) add( 'warn', 'kbm', no, 'key up for vk ' + vk + ' that was not down' );
					delete down[vk];
				}
			}
			else if(( m = FORMATS.kbmUnmapped.exec( msg )))
			{
				var u = m[1].toUpperCase();
				res.kbm.unmapped[u] = ( res.kbm.unmapped[u] || 0 ) + 1;
			}
			else if(( m = FORMATS.kbmLost.exec( msg )))
			{
				res.kbm.lost++;
				add( 'warn', 'kbm', no, 'a key up was lost (engine key ' + m[1] + ' released by the stall rule)' );
			}
			else if(( m = FORMATS.kbmStall.exec( msg )))
			{
				res.kbm.stalls++;
				add( 'info', 'kbm', no, m[1] + ' key(s) released after a ' + m[2] + ' ms stall' );
			}
			else if(( m = FORMATS.kbmQueue.exec( msg )))
			{
				if( +m[1] !== 0 ) add( 'fail', 'kbm', no, 'keyboard queue start returned ' + m[1] + ' (' + m[2] + ')' );
			}
			else if(( m = FORMATS.kbmOpen.exec( msg )))
			{
				res.kbm.devices.push( { what: m[1], port: +m[2], line: no } );
			}
			else if(( m = FORMATS.kbmMove.exec( msg )))
			{
				res.kbm.moves++;
				var f = +m[1], s = +m[2];
				if(( f !== 0 && Math.abs( f ) <= opt.smallMove ) || ( s !== 0 && Math.abs( s ) <= opt.smallMove ))
					add( 'fail', 'kbm', no, 'keyboard move value ' + f + '/' + s + ' is too small (the engine rescales moves by 400/32767, so a keyboard move that was not scaled up arrives as about 5)' );
			}
			// test framework
			else if(( m = FORMATS.testBegin.exec( msg )))
			{
				// the same test run twice in one log: keep the earlier run under its own name, count the new one fresh
				var prev = res.tests.byName[m[1]];
				if( prev && prev.began )
				{
					var k = 1, oldKey;
					while( res.tests.byName[( oldKey = m[1] + ' (run ' + k + ')' )] ) k++;
					res.tests.byName[oldKey] = prev;
					prev.name = oldKey;
					res.tests.order[res.tests.order.indexOf( m[1] )] = oldKey;
					delete res.tests.byName[m[1]];
				}
				curTest = test( m[1] );
				curTest.began = true;
			}
			else if(( m = FORMATS.testLine.exec( msg )))
			{
				var tt = test( m[1] ), lvl = m[3], code = +m[4];
				tt.steps.push( { step: +m[2], level: lvl, code: code, name: codeName( code ), text: m[5] || '', line: no } );
				if( lvl === 'PASS' ) tt.pass++;
				else if( lvl === 'FAIL' )
				{
					tt.fail++;
					add( 'fail', 'test', no, m[1] + ' step ' + m[2] + ': ' + codeName( code ) + ( m[5] ? ' ' + m[5] : '' ) );
				}
				else if( lvl === 'SKIP' )
				{
					tt.skip++;
					add( 'info', 'test', no, m[1] + ' step ' + m[2] + ': skipped, ' + codeName( code ) + ( m[5] ? ' ' + m[5] : '' ) );
				}
				else tt.info++;
				if( codeRange( code ) === 'abort' ) add( 'fail', 'test', no, m[1] + ': ' + codeName( code ) );
			}
			else if(( m = FORMATS.testEnd.exec( msg )))
			{
				var te = test( m[1] );
				te.ended = true;
				te.summary = { pass: +m[2], fail: +m[3], skip: +m[4] };
				if( te.summary.pass !== te.pass || te.summary.fail !== te.fail || te.summary.skip !== te.skip )
					add( 'warn', 'test', no, m[1] + ': the END line says ' + m[2] + '/' + m[3] + '/' + m[4] + ' but the lines before it count ' + te.pass + '/' + te.fail + '/' + te.skip );
			}
			// anything else that complains
			else if( /^(Error|Warning):/.test( msg ) || /couldn't|can't|failed/i.test( msg ))
			{
				var known = false;
				for( var j = 0; j < KNOWN.length && !known; j++ ) known = KNOWN[j].test( msg );
				if( !known )
				{
					var key = msg.replace( /[0-9]+/g, 'N' ).slice( 0, 120 );
					var o = res.other[key];
					if( !o ) o = res.other[key] = { count: 0, first: no, sample: msg };
					o.count++;
				}
			}
		}

		// end of the log: what is still open
		for( var vk2 in down )
		{
			res.kbm.stillDown.push( vk2 );
			add( 'warn', 'kbm', down[vk2], 'vk ' + vk2 + ' went down and no key up followed' );
		}
		if( res.tour.started && !res.tour.done && !res.tour.stopped )
			add( 'fail', 'tour', lines.length, 'the tour did not finish: ' + res.tour.maps.length + ' of ' + res.tour.expected + ' maps reported, the last one begun was ' + res.tour.begun );
		else if( res.tour.started && res.tour.maps.length + res.tour.timeouts !== res.tour.expected && res.tour.done )
			add( 'warn', 'tour', lines.length, 'the tour says done but ' + res.tour.maps.length + ' maps reported of ' + res.tour.expected );
		for( var n = 0; n < res.tests.order.length; n++ )
		{
			var tx = res.tests.byName[res.tests.order[n]];
			if( tx.began && !tx.ended ) add( 'fail', 'test', lines.length, tx.name + ': began but never ended (the game stopped, or the test was cut short)' );
		}
		for( var key2 in res.other )
			add( 'warn', 'log', res.other[key2].first, res.other[key2].count + 'x ' + res.other[key2].sample );

		res.summary = summarize( res );
		return res;
	}

	function summarize( res )
	{
		var c = { fail: 0, warn: 0, info: 0 };
		for( var i = 0; i < res.findings.length; i++ ) c[res.findings[i].sev]++;
		var out = { counts: c, ok: c.fail === 0 };
		var lowPlay = null, lowLoad = null;
		for( var j = 0; j < res.tour.maps.length; j++ )
		{
			var t = res.tour.maps[j];
			if( !lowPlay || t.playKB < lowPlay.playKB ) lowPlay = t;
			if( !lowLoad || t.loadKB < lowLoad.loadKB ) lowLoad = t;
		}
		out.lowestPlay = lowPlay;
		out.lowestLoad = lowLoad;
		return out;
	}

	// plain text report, for the command line and for copying out of the page
	function report( res )
	{
		var o = [], s = res.summary;
		o.push( ( s.ok ? 'PASS' : 'FAIL' ) + ': ' + s.counts.fail + ' failure(s), ' + s.counts.warn + ' warning(s), ' + s.counts.info + ' note(s); ' + res.lines + ' lines' );
		if( res.tour.started )
		{
			o.push( 'Tour: ' + res.tour.maps.length + ' of ' + res.tour.expected + ' maps from ' + res.tour.started + ( res.tour.done ? ', done' : ', NOT finished' ) );
			if( s.lowestPlay ) o.push( '  lowest while playing: ' + s.lowestPlay.playKB + ' KB on ' + s.lowestPlay.map );
			if( s.lowestLoad ) o.push( '  lowest while loading: ' + s.lowestLoad.loadKB + ' KB on ' + s.lowestLoad.map );
		}
		if( res.perf.length )
		{
			var worst = res.perf[0];
			for( var i = 1; i < res.perf.length; i++ ) if( res.perf[i].fps < worst.fps ) worst = res.perf[i];
			o.push( 'Performance: ' + res.perf.length + ' PERF lines, lowest average ' + worst.fps + ' fps on ' + worst.map );
		}
		if( res.kbm.downs || res.kbm.devices.length )
			o.push( 'Keyboard: ' + res.kbm.downs + ' downs (' + res.kbm.repeats + ' repeats), ' + res.kbm.ups + ' ups, ' + res.kbm.lost + ' lost key ups, ' + res.kbm.stalls + ' stall release(s)' );
		if( res.tests.order.length )
		{
			o.push( 'Tests:' );
			for( var n = 0; n < res.tests.order.length; n++ )
			{
				var t = res.tests.byName[res.tests.order[n]];
				o.push( '  ' + t.name + ': ' + t.pass + ' pass, ' + t.fail + ' fail, ' + t.skip + ' skip' + ( t.began && !t.ended ? ' (NO END)' : '' ) );
			}
		}
		for( var f = 0; f < res.findings.length; f++ )
		{
			var x = res.findings[f];
			if( x.sev === 'info' ) continue;
			o.push( x.sev.toUpperCase() + ' [' + x.area + '] line ' + x.line + ': ' + x.text );
		}
		return o.join( '\n' );
	}

	return { analyze: analyze, report: report, codeName: codeName, codeRange: codeRange, CODES: CODES, DEFAULTS: DEFAULTS, FORMATS: FORMATS };
} ));
