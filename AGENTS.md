<!-- Generated: 2026-04-18 | Updated: 2026-04-18 -->

# ed-1.21

## Purpose

GNU ed 1.21 — the GNU line editor. A portable C implementation of the classic Unix `ed(1)` line-oriented text editor, based on Kernighan & Plauger's "Software Tools in Pascal". Builds two binaries:
`ed` (the editor) and `red` (a restricted wrapper that forbids shell-outs and filesystem traversal). The source is a single flat directory of ~8 translation units plus a bundled POSIX/GNU argument
parser (`carg_parser`).

This tree is a working fork of upstream GNU ed 1.21, with local additions for syntax-highlighted output (the `b` command uses `bat` when available or a built-in fallback colorizer) and a `Justfile`
wrapping the autoconf-style build with sanitizer, debugger, profiling, and tooling recipes.

## Key Files

| File                                                                | Description                                                                                           |
|---------------------------------------------------------------------|-------------------------------------------------------------------------------------------------------|
| `ed.h`                                                              | Global declarations: `line_t`, `undo_t`, `Pflags`, cross-module function prototypes                   |
| `main.c`                                                            | Entry point, CLI option parsing, command-line `+line`/`+/RE` handling, flag accessors                 |
| `main_loop.c`                                                       | REPL, command dispatcher (`exec_command`), address parsing, global command engine                     |
| `buffer.c`                                                          | Scratch-file buffer, doubly linked line queue, yank buffer, undo stack                                |
| `io.c`                                                              | Read/write streams, stdin reader, `print_line` (with syntax-highlight wiring), extended-line handling |
| `regex.c`                                                           | POSIX regex compilation, `s` command replacement engine, global active-list builder                   |
| `global.c`                                                          | `g`/`v`/`G`/`V` active-line list management                                                           |
| `signal.c`                                                          | SIGHUP/SIGINT/SIGWINCH handlers, `resize_buffer`, terminal window size, `$HOME` lookup                |
| `highlight.c` / `highlight.h`                                       | Local extension: dependency-free syntax highlighter. Language detection + 10 lexical families         |
| `carg_parser.c` / `carg_parser.h`                                   | Self-contained POSIX/GNU arg parser (3rd-party, Antonio Diaz Diaz)                                    |
| `configure`                                                         | POSIX sh autoconf-style configure script (generates `Makefile` + `config.status`)                     |
| `Makefile.in`                                                       | Build rules template consumed by `configure`                                                          |
| `Justfile`                                                          | Local `just` recipes (build, asan/ubsan, gdb/lldb, profile, tags, fuzz helpers)                       |
| `red.in`                                                            | Shell template for the restricted `red` wrapper                                                       |
| `compile_commands.json`                                             | clangd/LSP database -- gitignored, generated on demand via `just compile-commands`                    |
| `AUTHORS` / `COPYING` / `ChangeLog` / `NEWS` / `README` / `INSTALL` | GNU package metadata                                                                                  |

## Subdirectories

| Directory    | Purpose                                                                                                       |
|--------------|---------------------------------------------------------------------------------------------------------------|
| `doc/`       | User documentation: man page, Texinfo manual, compiled `.info` (see `doc/AGENTS.md`)                          |
| `testsuite/` | Black-box test harness: `.ed` scripts, `.r` expected output, `.err` error scripts (see `testsuite/AGENTS.md`) |
|              |                                                                                                               |

## For AI Agents

### Working In This Directory

- This is pure C89/C99 with `<stdbool.h>` (added in 1.21 for C23 compat — see `NEWS`).
- Coding style: 2-space indent, K&R-ish braces on their own line aligned with body, parenthesized conditions with spaces inside `( ... )`. Match it.
- Module boundaries are enforced by `ed.h`: cross-file symbols are declared there; file-local ones are `static`. Do not add a symbol to `ed.h` unless it is truly used from another translation unit.
- State is kept in file-static variables (`current_addr_`, `last_addr_`, `buffer_head`, `active_list`, etc.) with `static` accessor functions. Do not restructure to add globals.
- Memory discipline: every heap buffer is paired with a size and grown via `resize_buffer` in `signal.c`. On OOM, set `mem_msg` via `set_error_msg` and unwind.
- Signal safety: mutations to the buffer/undo stack MUST be wrapped in `disable_interrupts()` / `enable_interrupts()`. SIGINT longjmps to `main_loop`; SIGHUP writes `ed.hup` and exits.
- Error reporting: set a message with `set_error_msg`, return `false`/`-1`/`ERR`. The REPL prints `?` unless `H` verbose mode is on.
- Addresses: `0` is the "before first line" sentinel (`buffer_head`); real lines start at `1`. `inc_addr`/`dec_addr` cycle through 0.
- Undo: every buffer-mutating operation must `push_undo_atom` before or during the mutation (see `buffer.c`). `clear_undo_stack` is called at top level in `exec_command` for each non-global command.

### Testing Requirements

- `make check` (or `just test`) runs `testsuite/check.sh`. It builds a `tmp/` dir with `test.txt`/`test.bin`, then runs every `.err`, `.ed` pair.
- For any behavior change, add/update a `.ed`+`.r` pair or an `.err` script in `testsuite/`.
- Sanitizer runs: `just test-asan`, `just test-ubsan`, `just test-sanitizers`. Use these when touching memory/signal code.
- Warnings baseline: `just warnings` adds `-Wextra -pedantic -Wshadow -Wconversion -Wstrict-prototypes`. Don't regress it.

### Common Patterns

- **Buffer growth**: `if( !resize_buffer( &buf, &bufsz, needed ) ) return false;` — never raw `realloc` application buffers.
- **Line iteration**: `line_t * bp = search_line_node( from ); for( ... ; bp = bp->q_forw )`. `search_line_node(0)` resets the cached cursor.
- **Address parsing**: `extract_addresses` sets file-scope `first_addr`/`second_addr` and returns a count. Follow with `check_addr_range*` validators before use.
- **Command suffixes**: `get_command_suffix` / `get_command_s_suffix` consume trailing `l|n|p` flags and the newline.
- **Global commands**: `g`, `v`, `G`, `V` are routed through `build_active_list` → `exec_global`. They cannot nest (checked in `exec_command`).
- **Restricted mode**: `restricted()` gates `!` shell-outs and `/` / `..` in filenames (see `may_access_filename` in `main.c` and `get_shell_command` in `main_loop.c`).

### Local extension: built-in syntax highlighting for `p`, `n`, `l`

`highlight.c` / `highlight.h` implement a dependency-free syntax highlighter that the regular print commands (`p`, `n`, `l`) activate automatically when stdout is a TTY and scripted mode is off. There
is **no separate `b` command** — highlighting is transparent, and piped / `-s` output remains byte-identical to upstream ed so the testsuite (`make check`) still passes.

Two layers:

1. **Detection** (`highlight_detect`): exact basename match (Makefile, Dockerfile, CMakeLists.txt, Cargo.toml, .bashrc, ...) → extension match (~200 suffixes covering every language bat(1) bundles) →
   shebang parse (with `/usr/bin/env [-flags] <interp>` support) → first-line heuristics (`<?xml`, `<!DOCTYPE html`, `%YAML`, `diff --git`, `---`/`+++`). Precedence is filename > extension > shebang
   > content.

2. **Scanning** (`highlight_line`): dispatches to one of ten per-family single-pass scanners: `HL_C` (braces + `//` + `/* */`), `HL_HASH` (`#` + `"` / `'`), `HL_LISP`, `HL_ML`, `HL_SQL`
   (case-insensitive), `HL_MARKUP`, `HL_MARKDOWN`, `HL_DIFF`, `HL_ASM`, `HL_PLAIN`. Shared helpers: `scan_number`, `scan_quoted`, `in_keyword_table[_ci]`. Many languages collapse to the same family
   because their comment/string grammar is identical; per-language flavour comes from merged keyword tables, which are intentionally generous (better to colour an unused word than miss a common one).

**Trade-off for `l`**: when highlighting is active, the per-byte escape rendering of the `l` command is suppressed in favour of the coloured output. When stdout is piped or `-s` is in effect, the
original escape-and-wrap logic is preserved.

Keep the highlighter out of the hot edit path. Detection runs once per `print_lines` call; scanners are line-local and allocate nothing. Do not grow the module with multi-line state — ed's command
grammar is line-oriented, so per-line best-effort highlighting is correct by construction.

## Dependencies

### Internal

- `ed.h` is included by every `.c` except `carg_parser.c`.
- `main.c` and `carg_parser.c` include `carg_parser.h`.
- Function-level fan-in: `main_loop.c` calls into `buffer.c`, `io.c`, `regex.c`, `global.c`, `signal.c`. Header discipline means these edges are visible in `ed.h`.

### External

- POSIX libc: `<regex.h>`, `<signal.h>`, `<setjmp.h>`, `<termios.h>`, `<sys/ioctl.h>`, `<sys/stat.h>`, `<sys/file.h>`.
- Build: POSIX `sh`, `make`, a C compiler (defaults to `gcc`, falls back to `cc`).
- Docs: `makeinfo` (Texinfo), `help2man` (man page regen).
- Runtime: none beyond libc. The built-in highlighter is dependency-free; no `bat(1)` or external colorizer is invoked.
- Optional dev tooling driven by `Justfile`: `just`, `clang` (sanitizers), `gdb`/`lldb`, `cppcheck`, `scan-build`, `ctags`/`etags`, `fd`, `fzf`, `rg`, `gprof`.

## Build & Run

``` sh
./configure --prefix=/usr/local   # or: just configure
make                              # or: just build
make check                        # or: just test
```

Common `just` shortcuts: `just build-asan`, `just gdb-main foo.txt`,
`just warnings`, `just smoke`, `just ci`.

## Exit Status

`0` normal · `1` environmental (bad options, OOM, command failed) · `2`
input-file problem (not found, buffer modified at EOF, I/O error) · `3`
internal consistency error (panic).

<!-- MANUAL: Any manually added notes below this line are preserved on regeneration -->
