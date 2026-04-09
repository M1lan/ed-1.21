# AGENTS.md -- GNU ed Fork

## Project Identity

- **Name**: GNU ed (personal fork of 1.21)
- **Language**: C (C99-compatible, compiles under C23)
- **License**: GPLv2+
- **Upstream**: http://www.gnu.org/software/ed/ed.html
- **Upstream maintainer**: Antonio Diaz Diaz
- **Upstream bugs**: bug-ed@gnu.org

## Build System

Hand-written `configure` + `Makefile.in` (NOT autoconf/automake).

```sh
./configure            # generates Makefile and config.status
make                   # builds 'ed' binary and 'red' wrapper
make check             # runs ~160 tests via testsuite/check.sh
make clean             # removes objects and binaries
make distclean         # also removes Makefile and config.status
```

- Compiler: `gcc -Wall -W -O2`
- No external dependencies beyond libc and POSIX `<regex.h>`
- `PROGVERSION` is injected via `-D` only when compiling `main.o`
- `red` is generated from `red.in` (a 3-line shell wrapper that execs `ed --restricted`)

## Verification Commands

Always run after any code change:

```sh
make clean && make && make check
```

Both `make` and `make check` must succeed. There are ~160 test cases.

## Source Architecture

| File | Lines | Purpose |
|------|-------|---------|
| `main.c` | ~320 | Entry point, CLI parsing via `carg_parser`, `main()` |
| `main_loop.c` | ~790 | REPL, command dispatcher (`exec_command` switch), address parser |
| `buffer.c` | ~660 | Line storage (circular doubly-linked list + scratch tempfile), undo stack |
| `io.c` | ~360 | stdin reading, file read/write, print commands |
| `regex.c` | ~450 | Regex compile, search, substitute |
| `global.c` | ~96 | Global command (`g`/`v`) active-list management |
| `signal.c` | ~183 | Signal handling, interrupt mutex, `resize_buffer()` |
| `carg_parser.c` | ~313 | Standalone CLI argument parser library (own header) |
| `ed.h` | ~155 | Master header: all data structures and prototypes |
| `carg_parser.h` | ~102 | Header for the argument parser |

## Key Data Structures

- **`line_t`** (`ed.h:30-37`): Circular doubly-linked list node. Text stored in scratch tempfile; node holds only offset (`pos`) and length (`len`).
- **`undo_t`** (`ed.h:40-46`): Undo atom with type (UADD/UDEL/UMOV/VMOV) and head/tail pointers. Undo/redo is symmetric via XOR toggle.
- **Buffer head**: `buffer_head` sentinel at `buffer.c:40`. Line 0 = sentinel, no text.
- **Marks**: `const line_t * mark[26]` array at `main_loop.c:87-88`.
- **Regex slots**: Three pre-allocated `regex_t` at `regex.c:121`.

## C Coding Conventions -- MANDATORY

These conventions MUST be followed exactly. Do not reformat existing code.

### Indentation and Braces

- **2-space indent** throughout
- Opening brace on the **next line**, indented to match the control statement:
  ```c
  if( condition )
    {
    body;
    }
  ```
- Short error paths may use single-line braces:
  ```c
  if( error ) { set_error_msg( "msg" ); return false; }
  ```

### Spacing

- **Space inside parentheses**: `if( x )`, `while( *p )`, `func( arg1, arg2 )`
- **Space inside macro parens**: `#define max( a, b ) ( (( a ) > ( b )) ? ( a ) : ( b ) )`
- No space before the opening paren of a function definition/call when immediately preceded by the name -- the space is INSIDE: `foo( bar )`

### Naming

- Types: `snake_case_t` (e.g., `line_t`, `undo_t`)
- Functions: `snake_case` (e.g., `get_sbuf_line`, `search_and_replace`)
- Static globals with trailing underscore: `current_addr_`, `last_addr_`, `modified_`
- Accessor functions for encapsulated state: `current_addr()`, `modified()`, `set_modified()`
- Error message constants: `static const char * const` at file scope

### Error Handling

- Functions return `bool` (success/failure) or `int` (value, negative on error)
- Errors communicated via `set_error_msg()` into a static 80-byte buffer
- REPL prints `?` on error; verbose mode (`H` command) prints the message
- Exit codes: 0=normal, 1=environmental, 2=input file, 3=internal bug

### Memory and Safety

- `resize_buffer()` is the single centralized growth function (512-byte chunks)
- Static local buffers persist across calls (deliberate: no per-call alloc overhead)
- `disable_interrupts()` / `enable_interrupts()` bracket all linked-list mutations
- SIGHUP saves buffer to `ed.hup` or `~/ed.hup` before exit

### Includes

- Every `.c` file (except `carg_parser.c`) includes only `ed.h`
- `ed.h` has no include guards (relies on single inclusion per TU)
- `carg_parser.c` includes only `carg_parser.h`

## Test Suite

- Location: `testsuite/`
- Harness: `testsuite/check.sh` (POSIX shell)
- Test input: `testsuite/test.txt` (13-line Malthus excerpt), `testsuite/test.bin`
- `.ed` files: ed command scripts (must exit 0, output compared to `.r` files)
- `.r` files: expected results
- `.err` files: invalid commands (must exit nonzero, buffer unchanged)
- Four test phases: inline exit-code tests, .err with regular file, .err with `-l`, .ed scripts

## Fork Maintenance Rules

- Tag upstream imports: `git tag upstream/1.21` on the import commit
- Keep fork changes on `main`, rebase against upstream when new versions release
- Preserve upstream coding style exactly -- do not reformat
- Run `make clean && make && make check` before every commit
- Commit messages: imperative mood, concise, reference upstream if relevant
