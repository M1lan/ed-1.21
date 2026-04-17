<!-- Parent: ../AGENTS.md -->
<!-- Generated: 2026-04-18 | Updated: 2026-04-18 -->

# testsuite

## Purpose
Black-box regression tests for GNU ed. The harness is shell-based (`check.sh`)
and operates entirely through stdin/stdout/file comparisons — no unit-testing
framework, no linkage against ed internals. Three kinds of scripts exercise
three modes of execution: positive scripts (`.ed` → compare output to `.r`),
error scripts (`.err` → must exit non-zero without mutating the buffer), plus
inline argv/flag checks at the top of `check.sh`.

## Key Files

| File | Description |
|------|-------------|
| `check.sh` | Top-level harness invoked by `make check` / `just test`. Copies fixtures to `../tmp/`, runs three `.err` passes (file, `-l`, pipe) + all `.ed` scripts, diffs outputs |
| `test.txt` | Primary fixture: an 8-line ASCII text file used as the input buffer by every test |
| `test.bin` | Binary fixture (256 bytes) for binary-mode / NUL handling checks |
| `*.ed` | Positive ed scripts — sequence of ed commands ending in `w out.o` / `q`. Expected stdout is `*.r` |
| `*.r` | Expected output for the matching `*.ed` (byte-exact `cmp` target) |
| `*.err` | Error scripts — ed commands that MUST exit non-zero without modifying the buffer. Organized by command: `a/c/d/e/g/h/i/k/m/p/q/r/s/t/u/w/x/z.err` (plus numbered suffixes like `q1.err`..`q8.err` for distinct error paths of the same command) |
| `addr[1-4].err` / `bang[12].err` / `f[12].err` | Address parser and `!`/`f` command error cases |
| `filter.ed` / `filter.r` | Pipeline/filter command (`!cmd`) behavior |
| `m_addr.ed` / `m_addr.r` | Move-command address edge cases |

## Subdirectories
None.

## For AI Agents

### Working In This Directory
- **Do not rename test files.** `check.sh` discovers them by extension glob and the `.err` numbering scheme (e.g. `q1..q8`) is referenced in bug reports and the ChangeLog.
- Adding a positive test: drop both a `foo.ed` and a `foo.r` in this directory. `check.sh` will pick it up automatically. Generate `foo.r` by running `../ed test.txt < foo.ed > foo.r` (inspect the result before committing).
- Adding an error test: drop `foo.err` containing ed commands that must fail. The harness runs it three ways — make sure all three semantics hold:
  1. stdin is a regular file → ed must exit non-zero.
  2. stdin is a regular file + `-l` (loose) → ed must exit zero.
  3. stdin is a pipe → ed must exit non-zero AND the buffer must remain byte-identical to `test.txt` (harness compares `out.ro` to `test.txt`).
- Test scripts run in a scratch `../tmp/` dir with `test.txt`, `test.bin`, and an empty file copied in. Refer to those filenames directly; don't hard-code absolute paths.
- The harness uses `LC_ALL=C`. Scripts must be ASCII-locale-safe — no UTF-8 regex assumptions.

### Testing Requirements
- Run the full suite: `make check` (from the build dir) or `just test` (from repo root).
- On failure, the harness leaves `../tmp/` with the diverging `*.o` / `*.ro` / `*.log` files for inspection. The final message tells the user to tarball `tmp/` when filing a bug.
- Under sanitizers: `just test-asan`, `just test-ubsan`, `just test-sanitizers` rebuild `../ed` with the sanitizer and re-run this harness.
- A single failure sets `fail=127` but the loop continues, so a full run reports every regression in one pass.

### Common Patterns
- Positive script skeleton — write a buffer, optionally manipulate, then dump to `out.o`:
  ```
  a
  hello
  .
  w out.o
  q
  ```
- Error scripts are usually 1–3 lines; the first invalid command is enough. Keep them minimal so the intent is obvious from the filename.
- The `.ed` / `.r` pair is compared with `cmp -s` — byte-exact. Trailing newlines matter.
- Commands that print line counts (`r`, `w`, `e`) emit those counts to stdout unless `-s` is used. Match the harness's invocation (`${ED} test.txt < "$i"`, i.e. no `-s`) when generating `.r`.

## Dependencies

### Internal
- Requires a built `../ed` binary. `check.sh` fails fast if `${objdir}/ed` is missing/non-executable.
- Uses `../testsuite/check.sh`'s `$1` (testdir) and `$2` (version string) — both passed by the Makefile's `check` target and by `just test`.

### External
- POSIX shell, `cmp`, `grep`, `sed`, `cp`, `mv`, `rm`, `touch`, `printf`, `echo`. Nothing exotic.
- Some inline checks use `grep -q` on ed stdout to assert content (see the `printf | ed | grep -q 'agrarian'` lines near the top of `check.sh`).

<!-- MANUAL: Any manually added notes below this line are preserved on regeneration -->
