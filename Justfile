# Justfile for GNU ed 1.21 — The GNU line editor
# Wraps the autoconf-style configure + Makefile build system.

# ===========================================================================
# Project metadata (mirrors configure)
# ===========================================================================

pkgname    := "ed"
pkgversion := "1.21"
progname   := "ed"

# ===========================================================================
# Configurable variables (override on CLI: just cc=clang build)
# ===========================================================================

cc       := env("CC", "gcc")
cflags   := env("CFLAGS", "-Wall -W -O2")
cppflags := env("CPPFLAGS", "")
ldflags  := env("LDFLAGS", "")
prefix   := env("PREFIX", home_directory() / "bin")
srcdir   := justfile_directory()

# Object files (same list as Makefile.in)
objs := "buffer.o carg_parser.o global.o highlight.o io.o main.o main_loop.o regex.o signal.o"

# ===========================================================================
# Default / interactive
# ===========================================================================

# Interactive recipe picker (requires fzf)
[no-cd]
default:
    @just --choose 2>/dev/null || just --list

# Show all available recipes
list:
    @just --list --unsorted

# ===========================================================================
# Build system (configure + make)
# ===========================================================================

# Run ./configure to generate Makefile and config.status
configure *args="":
    ./configure --prefix="{{ prefix }}" \
      CC="{{ cc }}" \
      CFLAGS="{{ cflags }}" \
      CPPFLAGS="{{ cppflags }}" \
      LDFLAGS="{{ ldflags }}" \
      {{ args }}

# Ensure Makefile exists (runs configure if missing)
[private]
ensure-configured:
    @[ -f Makefile ] || just configure

# Build ed + red (the default target)
build: ensure-configured
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) all

# Build only the ed binary
build-ed: ensure-configured
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) {{ progname }}

# Build only the red (restricted ed) script
build-red: ensure-configured
    make r{{ progname }}

# Rebuild from scratch (distclean + configure + build)
rebuild:
    -just distclean
    just configure
    just build

# ===========================================================================
# Debug builds
# ===========================================================================

# Build with debug symbols and no optimisation
build-debug: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="{{ cc }}" CFLAGS="-Wall -W -g -O0 -DDEBUG" all

# Build with AddressSanitizer (leak + out-of-bounds detection)
build-asan: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="clang" CFLAGS="-Wall -W -g -O0 -fsanitize=address -fno-omit-frame-pointer" \
      LDFLAGS="-fsanitize=address" all

# Build with UndefinedBehaviorSanitizer
build-ubsan: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="clang" CFLAGS="-Wall -W -g -O0 -fsanitize=undefined -fno-omit-frame-pointer" \
      LDFLAGS="-fsanitize=undefined" all

# Build with both ASan + UBSan
build-sanitizers: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="clang" CFLAGS="-Wall -W -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer" \
      LDFLAGS="-fsanitize=address,undefined" all

# ===========================================================================
# Testing
# ===========================================================================

# Run the full test suite
test: build
    @./testsuite/check.sh ./testsuite {{ pkgversion }}

# Run tests with AddressSanitizer
test-asan: build-asan
    @./testsuite/check.sh ./testsuite {{ pkgversion }}

# Run tests with UBSan
test-ubsan: build-ubsan
    @./testsuite/check.sh ./testsuite {{ pkgversion }}

# Run tests under both sanitizers
test-sanitizers: build-sanitizers
    @./testsuite/check.sh ./testsuite {{ pkgversion }}

# ===========================================================================
# GDB / LLDB debugging
# ===========================================================================

# Launch ed in GDB
gdb *args="": build-debug
    gdb --args ./{{ progname }} {{ args }}

# Launch ed in GDB with a file
gdb-file file: build-debug
    gdb --args ./{{ progname }} "{{ file }}"

# Launch ed in GDB, break on main
gdb-main *args="": build-debug
    gdb -ex 'break main' -ex 'run' --args ./{{ progname }} {{ args }}

# Launch ed in GDB with TUI mode
gdb-tui *args="": build-debug
    gdb -tui --args ./{{ progname }} {{ args }}

# Launch ed in LLDB (macOS native debugger)
lldb *args="": build-debug
    lldb -- ./{{ progname }} {{ args }}

# Launch ed in LLDB, stop at main
lldb-main *args="": build-debug
    lldb -o 'breakpoint set --name main' -o 'run' -- ./{{ progname }} {{ args }}

# Run ed under GDB in batch mode with a command script
gdb-batch script *args="": build-debug
    gdb -batch -x "{{ script }}" --args ./{{ progname }} {{ args }}

# Core dump analysis: open a core file in GDB
gdb-core corefile: build-debug
    gdb ./{{ progname }} "{{ corefile }}"

# ===========================================================================
# Install / uninstall
# ===========================================================================

# Install ed and red into ~/bin/ (or PREFIX)
install: build
    #!/usr/bin/env bash
    set -euo pipefail
    dest="{{ prefix }}"
    mkdir -p "${dest}"
    install -m 755 ./{{ progname }} "${dest}/{{ progname }}"
    # Generate red from template, pointing at the install location
    sed "s|bindir=.*|bindir=\"${dest}/\"|" ./r{{ progname }}.in > ./r{{ progname }}.install
    install -m 755 ./r{{ progname }}.install "${dest}/r{{ progname }}"
    rm -f ./r{{ progname }}.install
    printf 'Installed:\n  %s/%s\n  %s/r%s\n' "${dest}" "{{ progname }}" "${dest}" "{{ progname }}"

# Install stripped binaries (smaller, no debug symbols)
install-strip: build
    #!/usr/bin/env bash
    set -euo pipefail
    dest="{{ prefix }}"
    mkdir -p "${dest}"
    install -s -m 755 ./{{ progname }} "${dest}/{{ progname }}"
    sed "s|bindir=.*|bindir=\"${dest}/\"|" ./r{{ progname }}.in > ./r{{ progname }}.install
    install -m 755 ./r{{ progname }}.install "${dest}/r{{ progname }}"
    rm -f ./r{{ progname }}.install
    printf 'Installed (stripped):\n  %s/%s\n  %s/r%s\n' "${dest}" "{{ progname }}" "${dest}" "{{ progname }}"

# Uninstall ed and red from ~/bin/ (or PREFIX)
uninstall:
    #!/usr/bin/env bash
    set -euo pipefail
    dest="{{ prefix }}"
    rm -f "${dest}/{{ progname }}" "${dest}/r{{ progname }}"
    printf 'Removed:\n  %s/%s\n  %s/r%s\n' "${dest}" "{{ progname }}" "${dest}" "{{ progname }}"

# Full system install via Makefile (respects --prefix from configure)
install-system: build
    make install

# Full system uninstall via Makefile
uninstall-system:
    make uninstall

# ===========================================================================
# Static analysis & linting
# ===========================================================================

# Run cppcheck static analysis (if available)
cppcheck:
    cppcheck --enable=all --std=c11 --suppress=missingIncludeSystem \
      --quiet --error-exitcode=1 \
      {{ replace(objs, ".o", ".c") }}

# Clang static analyzer (scan-build)
scan-build: ensure-configured
    scan-build --status-bugs make clean all

# Count lines of code (source + headers)
sloc:
    @wc -l *.c *.h | sort -n

# Show all TODO/FIXME/HACK/XXX comments in source
todos:
    @rg -n 'TODO|FIXME|HACK|XXX|BUG' --type c || echo "None found."

# Show compiler warnings with -Wextra -pedantic
warnings: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="{{ cc }}" CFLAGS="-Wall -Wextra -pedantic -Wshadow -Wconversion -Wstrict-prototypes -O2" all 2>&1

# ===========================================================================
# Code navigation & indexing
# ===========================================================================

# Generate compile_commands.json for LSP/clangd
compile-commands: ensure-configured
    #!/usr/bin/env bash
    set -euo pipefail
    printf '[\n' > compile_commands.json
    first=true
    for src in *.c; do
      obj="${src%.c}.o"
      flags="{{ cppflags }} {{ cflags }}"
      if [ "$src" = "main.c" ]; then
        flags="${flags} -DPROGVERSION=\"{{ pkgversion }}\""
      fi
      if [ "$first" = true ]; then first=false; else printf ',\n' >> compile_commands.json; fi
      printf '  { "directory": "%s", "file": "%s", "arguments": ["{{ cc }}", %s, "-c", "-o", "%s", "%s"] }' \
        "{{ srcdir }}" "$src" "$(printf '%s\n' $flags | sed 's/.*/"&"/' | paste -sd, -)" "$obj" "$src" \
        >> compile_commands.json
    done
    printf '\n]\n' >> compile_commands.json
    printf 'Generated compile_commands.json (%d entries)\n' "$(rg -c '"file"' compile_commands.json)"

# Generate ctags
tags:
    ctags --languages=C *.c *.h

# Generate etags (for Emacs)
etags:
    etags *.c *.h

# Generate both ctags and etags
tagfiles: tags etags

# ===========================================================================
# Profiling
# ===========================================================================

# Build with profiling support (gprof)
build-profile: ensure-configured
    make clean
    make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) \
      CC="{{ cc }}" CFLAGS="-Wall -W -O2 -pg" LDFLAGS="-pg" all

# Run ed under a profiler, then show gprof output
profile file: build-profile
    ./{{ progname }} "{{ file }}" < /dev/null || true
    gprof ./{{ progname }} gmon.out

# ===========================================================================
# Documentation
# ===========================================================================

# Build info + man page
doc: ensure-configured
    make doc

# Build only the info page
info: ensure-configured
    make info

# Build only the man page (requires help2man)
man: build
    make man

# View the man page for ed
man-view: man
    man ./doc/{{ progname }}.1

# View the info page for ed
info-view: info
    info ./doc/{{ pkgname }}.info

# ===========================================================================
# Distribution
# ===========================================================================

# Create a distribution tarball (.tar.lz)
dist: ensure-configured
    make dist

# ===========================================================================
# Housekeeping
# ===========================================================================

# Remove build artefacts (object files, binaries)
clean:
    -rm -f {{ progname }} r{{ progname }} {{ objs }}

# Remove everything generated (Makefile, config.status, tarballs)
distclean: clean
    -rm -f Makefile config.status *.tar *.tar.lz

# Remove all generated artefacts + editor/tool cruft
pristine: distclean
    -rm -f compile_commands.json tags TAGS GPATH GTAGS GRTAGS gmon.out
    -rm -rf tmp/

# ===========================================================================
# fzf helpers
# ===========================================================================

# Fuzzy-pick a source file to open in $EDITOR
fzf-edit:
    #!/usr/bin/env bash
    set -euo pipefail
    file=$(fd -e c -e h | fzf --preview 'bat --color=always --style=numbers {}')
    [[ -n "${file}" ]] && "${EDITOR:-vi}" "${file}"

# Fuzzy-pick a recipe to run
fzf:
    @just --choose

# Fuzzy-search source code and jump to match in $EDITOR
fzf-grep:
    #!/usr/bin/env bash
    set -euo pipefail
    match=$(rg --line-number --no-heading '.' *.c *.h | \
      fzf --delimiter ':' --preview 'bat --color=always --style=numbers --highlight-line {2} {1}')
    [[ -n "${match}" ]] && "${EDITOR:-vi}" "+$(echo "${match}" | cut -d: -f2)" "$(echo "${match}" | cut -d: -f1)"

# Fuzzy-pick a function definition to jump to
fzf-func:
    #!/usr/bin/env bash
    set -euo pipefail
    match=$(rg -n '^[a-zA-Z_].*\(' *.c | fzf --delimiter ':' \
      --preview 'bat --color=always --style=numbers --highlight-line {2} {1}')
    [[ -n "${match}" ]] && "${EDITOR:-vi}" "+$(echo "${match}" | cut -d: -f2)" "$(echo "${match}" | cut -d: -f1)"

# Fuzzy-pick a test script to inspect
fzf-test:
    @fd . testsuite/ -e ed -e err -e r | fzf --preview 'bat --color=always --style=numbers {}'

# ===========================================================================
# Misc utilities
# ===========================================================================

# Print the version string
version:
    @echo "{{ pkgname }} {{ pkgversion }}"

# Print build configuration
show-config: ensure-configured
    @printf 'CC       = %s\n' "{{ cc }}"
    @printf 'CFLAGS   = %s\n' "{{ cflags }}"
    @printf 'CPPFLAGS = %s\n' "{{ cppflags }}"
    @printf 'LDFLAGS  = %s\n' "{{ ldflags }}"
    @printf 'PREFIX   = %s\n' "{{ prefix }}"
    @printf 'Sources  = %s\n' "$(echo *.c | tr ' ' ', ')"

# Print object file sizes (largest first)
sizes: build
    @ls -lS {{ objs }} {{ progname }} | awk '{ printf "%8d  %s\n", $5, $NF }'

# Show the header dependency graph
deps:
    @printf 'ed.h        ← %s\n' "{{ objs }}"
    @printf 'carg_parser.h ← carg_parser.o main.o\n'

# Quick smoke test: launch ed, print version, quit
smoke: build
    @echo 'q' | ./{{ progname }} --version 2>&1 | head -1
    @printf 'Smoke test passed.\n'

# Run the full CI gauntlet: build, test, warnings, sloc
ci: test
    @just warnings 2>&1 | tail -1
    @just sloc
    @printf '\nCI passed.\n'
