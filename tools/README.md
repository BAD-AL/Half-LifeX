# tools

## check_test_log: reads a `halflifex.log`

Plain JavaScript with no dependencies.

- **Browser:** open `check_test_log.html`, drop one or more logs on it (or paste text). Nothing is uploaded.
- **Command line:** `node tools/check_test_log_cli.js [--play-floor KB] [--load-floor KB] <log> ...` (Bun runs it too). Exit status 1 when a log has a failure.
- **Tests:** `node tools/check_test_log_test.js` runs the analyzer over `tools/fixtures`. The `real_*` logs are trimmed copies of real console logs (the expected numbers were counted with grep); the `syn_*` logs are made up to plant one problem each.

What it checks: the memory tour (floors, save/menu result, timeouts, a tour that did not finish and the map it stopped on), PERF lines (frame rate), loader faults (`PE: ... EXCEPTION`), USB keyboard lines from `kbm_debug` (key downs without ups, lost key ups, unmapped keys, queue start errors, suspiciously small move values), `TEST ...` lines from the test framework (not built yet; their format is a proposal in `notes/test_theory/README.html`), and any other `Error:` / `Warning:` line that is not on the list of known harmless ones.

The log formats are in one table (`FORMATS` in `check_test_log.js`), and the result codes in `CODES`; the codes must match `Engine/common/test_codes.h` once that exists.
