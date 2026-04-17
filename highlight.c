/* highlight.c: syntax highlighting for the ed line editor. */
/* GNU ed - The GNU line editor.
   Copyright (C) 2025 Antonio Diaz Diaz.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "ed.h"
#include "highlight.h"


/* Portable replacement for memrchr(3), which is a GNU extension. */
static const char * scan_last_slash( const char * const s, const int len )
  {
  int i;
  for( i = len - 1; i >= 0; --i )
    if( s[i] == '/' ) return s + i;
  return 0;
  }


/* --------------------------------------------------------------------- *
 *  file name -> family lookup
 *
 *  Ordered alphabetically.  Entries are compared case-sensitively: users
 *  who write 'makefile' (lowercase) miss out, as does the convention of
 *  bat(1) and most editors.  Keep the table compact; unusual filenames
 *  can still be recognized through the extension or shebang paths.
 * --------------------------------------------------------------------- */

struct Name_entry
  {
  const char * name;
  enum Highlight_lang lang;
  };

static const struct Name_entry name_table[] =
  {
  { ".bash_aliases",    HL_HASH },
  { ".bash_logout",     HL_HASH },
  { ".bash_profile",    HL_HASH },
  { ".bashrc",          HL_HASH },
  { ".clang-format",    HL_HASH },	/* YAML-ish, hash family */
  { ".clang-tidy",      HL_HASH },
  { ".cshrc",           HL_HASH },
  { ".dockerignore",    HL_HASH },
  { ".editorconfig",    HL_HASH },
  { ".emacs",           HL_LISP },
  { ".envrc",           HL_HASH },
  { ".gitattributes",   HL_HASH },
  { ".gitconfig",       HL_HASH },
  { ".gitignore",       HL_HASH },
  { ".gitmodules",      HL_HASH },
  { ".npmrc",           HL_HASH },
  { ".profile",         HL_HASH },
  { ".tmux.conf",       HL_HASH },
  { ".vimrc",           HL_HASH },	/* VimL uses " for comments; close enough */
  { ".zprofile",        HL_HASH },
  { ".zshenv",          HL_HASH },
  { ".zshrc",           HL_HASH },
  { "BUILD",            HL_HASH },	/* Bazel */
  { "BUILD.bazel",      HL_HASH },
  { "CMakeLists.txt",   HL_HASH },
  { "Cargo.lock",       HL_HASH },	/* TOML */
  { "Cargo.toml",       HL_HASH },
  { "Containerfile",    HL_HASH },
  { "Dockerfile",       HL_HASH },
  { "Gemfile",          HL_HASH },
  { "Gemfile.lock",     HL_HASH },
  { "Justfile",         HL_HASH },
  { "Kbuild",           HL_HASH },
  { "MANIFEST.in",      HL_HASH },
  { "Makefile",         HL_HASH },
  { "Makefile.am",      HL_HASH },
  { "Makefile.in",      HL_HASH },
  { "PKGBUILD",         HL_HASH },
  { "Pipfile",          HL_HASH },
  { "Pipfile.lock",     HL_HASH },	/* TOML */
  { "Podfile",          HL_HASH },
  { "Procfile",         HL_HASH },
  { "Rakefile",         HL_HASH },
  { "SConstruct",       HL_HASH },
  { "Vagrantfile",      HL_HASH },
  { "WORKSPACE",        HL_HASH },
  { "_vimrc",           HL_HASH },
  { "build.gradle",     HL_C    },	/* Groovy */
  { "configure",        HL_HASH },
  { "flake.lock",       HL_C    },	/* JSON */
  { "go.mod",           HL_HASH },
  { "go.sum",           HL_HASH },
  { "httpd.conf",       HL_HASH },
  { "make.bat",         HL_HASH },
  { "meson.build",      HL_HASH },
  { "mime.types",       HL_HASH },
  { "nginx.conf",       HL_HASH },
  { "pyproject.toml",   HL_HASH },
  { "requirements.txt", HL_HASH },
  { "shell.nix",        HL_HASH }	/* Nix uses # comments */
  };
static const int name_table_size =
  (int) ( sizeof name_table / sizeof name_table[0] );


/* --------------------------------------------------------------------- *
 *  extension -> family lookup
 *
 *  Exhaustive coverage of the syntaxes bundled by bat(1) (both the
 *  Sublime default package and bat's 02_Extra set), plus the extra
 *  mappings declared in bat's syntax_mapping/builtins.  Some languages
 *  (Kotlin vs. Java, Rust vs. Go) collapse to the same family because
 *  their comment/string grammar is identical; per-language flavor is
 *  handled later by the keyword tables.
 *
 *  Keep sorted for maintainability.  The lookup is linear; this runs
 *  once per loaded file, not per line, so the cost is negligible.
 * --------------------------------------------------------------------- */

struct Ext_entry
  {
  const char * ext;
  enum Highlight_lang lang;
  };

static const struct Ext_entry ext_table[] =
  {
  /* C family: curly braces, line and block comments, C-style strings.
     Covers C, C++, ObjC, Java, C#, JS/TS and variants, Rust, Go, Swift,
     Kotlin, Scala, D, Zig, Dart, Nim, Crystal, Vala, GLSL/HLSL, CUDA,
     Groovy, Verilog/SystemVerilog, Proto, JSON variants, and more. */
  { "as",         HL_C        },	/* ActionScript */
  { "bal",        HL_C        },	/* Ballerina */
  { "c",          HL_C        },
  { "c++",        HL_C        },
  { "cc",         HL_C        },
  { "cjs",        HL_C        },	/* CommonJS */
  { "cl",         HL_LISP     },	/* Common Lisp */
  { "clj",        HL_LISP     },
  { "cljc",       HL_LISP     },
  { "cljs",       HL_LISP     },
  { "coffee",     HL_HASH     },	/* CoffeeScript uses # */
  { "cpp",        HL_C        },
  { "cr",         HL_C        },	/* Crystal */
  { "cs",         HL_C        },	/* C# */
  { "csproj",     HL_MARKUP   },	/* XML */
  { "css",        HL_C        },	/* CSS block comments only */
  { "csv",        HL_PLAIN    },
  { "cts",        HL_C        },	/* CommonJS TypeScript */
  { "cu",         HL_C        },	/* CUDA */
  { "cuh",        HL_C        },
  { "cxx",        HL_C        },
  { "d",          HL_C        },
  { "dart",       HL_C        },
  { "def",        HL_C        },
  { "diff",       HL_DIFF     },
  { "dockerfile", HL_HASH     },
  { "dts",        HL_C        },
  { "el",         HL_LISP     },
  { "elisp",      HL_LISP     },
  { "elm",        HL_ML       },
  { "erl",        HL_ML       },	/* Erlang -- punted to ML family */
  { "ex",         HL_HASH     },	/* Elixir */
  { "exs",        HL_HASH     },
  { "f",          HL_C        },	/* Fortran: punted to C */
  { "f#",         HL_ML       },
  { "f03",        HL_C        },
  { "f08",        HL_C        },
  { "f77",        HL_C        },
  { "f90",        HL_C        },
  { "f95",        HL_C        },
  { "fish",       HL_HASH     },
  { "fs",         HL_ML       },	/* F# */
  { "fsi",        HL_ML       },
  { "fsx",        HL_ML       },
  { "geojson",    HL_C        },
  { "glsl",       HL_C        },
  { "gnuplot",    HL_HASH     },
  { "go",         HL_C        },
  { "gql",        HL_HASH     },	/* GraphQL */
  { "gradle",     HL_C        },
  { "graphql",    HL_HASH     },
  { "groovy",     HL_C        },
  { "h",          HL_C        },
  { "h++",        HL_C        },
  { "hbs",        HL_MARKUP   },
  { "hh",         HL_C        },
  { "hlsl",       HL_C        },
  { "hpp",        HL_C        },
  { "hrl",        HL_ML       },	/* Erlang header */
  { "hs",         HL_ML       },	/* Haskell */
  { "htm",        HL_MARKUP   },
  { "html",       HL_MARKUP   },
  { "hxx",        HL_C        },
  { "idl",        HL_C        },
  { "ini",        HL_HASH     },
  { "java",       HL_C        },
  { "jinja",      HL_MARKUP   },
  { "jinja2",     HL_MARKUP   },
  { "jl",         HL_HASH     },	/* Julia uses # */
  { "js",         HL_C        },
  { "json",       HL_C        },
  { "json5",      HL_C        },
  { "jsonc",      HL_C        },
  { "jsonl",      HL_C        },
  { "jsonld",     HL_C        },
  { "jsx",        HL_C        },
  { "jupyter",    HL_HASH     },
  { "kt",         HL_C        },
  { "kts",        HL_C        },
  { "latex",      HL_HASH     },	/* LaTeX uses % for comments */
  { "less",       HL_C        },
  { "lhs",        HL_ML       },	/* Literate Haskell */
  { "lisp",       HL_LISP     },
  { "log",        HL_PLAIN    },
  { "lsp",        HL_LISP     },
  { "lua",        HL_HASH     },	/* -- but # shebang is common */
  { "m",          HL_C        },	/* Objective-C */
  { "make",       HL_HASH     },
  { "man",        HL_HASH     },
  { "markdown",   HL_MARKDOWN },
  { "md",         HL_MARKDOWN },
  { "mdown",      HL_MARKDOWN },
  { "mdx",        HL_MARKDOWN },
  { "mjs",        HL_C        },
  { "mk",         HL_HASH     },
  { "mkd",        HL_MARKDOWN },
  { "ml",         HL_ML       },
  { "mli",        HL_ML       },
  { "mm",         HL_C        },	/* Objective-C++ */
  { "mts",        HL_C        },
  { "nim",        HL_HASH     },	/* Nim uses # */
  { "nix",        HL_HASH     },
  { "ninja",      HL_HASH     },
  { "nu",         HL_HASH     },	/* Nushell */
  { "odin",       HL_C        },
  { "org",        HL_HASH     },
  { "pas",        HL_ML       },	/* Pascal: punt to ML for (* *) */
  { "patch",      HL_DIFF     },
  { "php",        HL_C        },	/* PHP has // and # */
  { "pl",         HL_HASH     },	/* Perl */
  { "pm",         HL_HASH     },	/* Perl module */
  { "pod",        HL_HASH     },
  { "pony",       HL_C        },
  { "ppcss",      HL_C        },
  { "pro",        HL_HASH     },	/* Prolog -- punted */
  { "props",      HL_MARKUP   },
  { "proto",      HL_C        },
  { "ps1",        HL_HASH     },	/* PowerShell */
  { "psd1",       HL_HASH     },
  { "psm1",       HL_HASH     },
  { "pug",        HL_HASH     },
  { "purs",       HL_ML       },	/* PureScript */
  { "py",         HL_HASH     },
  { "py3",        HL_HASH     },
  { "pyi",        HL_HASH     },
  { "pyw",        HL_HASH     },
  { "pyx",        HL_HASH     },	/* Cython */
  { "qml",        HL_C        },
  { "r",          HL_HASH     },	/* R uses # */
  { "rake",       HL_HASH     },
  { "rb",         HL_HASH     },
  { "rbi",        HL_HASH     },
  { "rbw",        HL_HASH     },
  { "rkt",        HL_LISP     },	/* Racket */
  { "rktl",       HL_LISP     },
  { "rktd",       HL_LISP     },
  { "rs",         HL_C        },
  { "rst",        HL_MARKDOWN },
  { "s",          HL_ASM      },
  { "S",          HL_ASM      },
  { "sarif",      HL_C        },
  { "sass",       HL_HASH     },
  { "sc",         HL_C        },	/* Scala worksheet */
  { "scala",      HL_C        },
  { "scm",        HL_LISP     },
  { "scss",       HL_C        },
  { "sh",         HL_HASH     },
  { "bash",       HL_HASH     },
  { "ksh",        HL_HASH     },
  { "zsh",        HL_HASH     },
  { "shell",      HL_HASH     },
  { "sld",        HL_LISP     },	/* Scheme library */
  { "sls",        HL_LISP     },	/* Scheme */
  { "sml",        HL_ML       },
  { "sql",        HL_SQL      },
  { "ss",         HL_LISP     },
  { "stan",       HL_C        },	/* Stan */
  { "styl",       HL_HASH     },	/* Stylus */
  { "sv",         HL_C        },	/* SystemVerilog */
  { "svelte",     HL_MARKUP   },
  { "svg",        HL_MARKUP   },
  { "svh",        HL_C        },
  { "swift",      HL_C        },
  { "t",          HL_HASH     },	/* Perl test */
  { "targets",    HL_MARKUP   },
  { "tcl",        HL_HASH     },
  { "tcsh",       HL_HASH     },
  { "tex",        HL_HASH     },	/* % is comment */
  { "tf",         HL_C        },	/* Terraform */
  { "tfvars",     HL_C        },
  { "toml",       HL_HASH     },
  { "ts",         HL_C        },
  { "tsv",        HL_PLAIN    },
  { "tsx",        HL_C        },
  { "twig",       HL_MARKUP   },
  { "txt",        HL_PLAIN    },
  { "v",          HL_C        },	/* Verilog */
  { "vala",       HL_C        },
  { "vb",         HL_C        },	/* Visual Basic approx */
  { "vbproj",     HL_MARKUP   },
  { "vh",         HL_C        },
  { "vim",        HL_HASH     },	/* " comment, but # works */
  { "vue",        HL_MARKUP   },
  { "wgsl",       HL_C        },
  { "xhtml",      HL_MARKUP   },
  { "xml",        HL_MARKUP   },
  { "xsd",        HL_MARKUP   },
  { "xsl",        HL_MARKUP   },
  { "xslt",       HL_MARKUP   },
  { "yaml",       HL_HASH     },
  { "yml",        HL_HASH     },
  { "zig",        HL_C        }
  };
static const int ext_table_size =
  (int) ( sizeof ext_table / sizeof ext_table[0] );


/* --------------------------------------------------------------------- *
 *  shebang interpreter -> family lookup
 *
 *  The detector strips '#!', skips leading white space, accepts either
 *  a direct path ('/bin/bash', '/usr/bin/perl') or '/usr/bin/env foo',
 *  then looks up the basename of the interpreter in this table.
 * --------------------------------------------------------------------- */

struct Shebang_entry
  {
  const char * interp;
  enum Highlight_lang lang;
  };

static const struct Shebang_entry shebang_table[] =
  {
  { "ash",         HL_HASH },
  { "awk",         HL_HASH },
  { "bash",        HL_HASH },
  { "csh",         HL_HASH },
  { "dash",        HL_HASH },
  { "elixir",      HL_HASH },
  { "fish",        HL_HASH },
  { "gawk",        HL_HASH },
  { "guile",       HL_LISP },
  { "julia",       HL_HASH },
  { "ksh",         HL_HASH },
  { "lua",         HL_HASH },
  { "luajit",      HL_HASH },
  { "make",        HL_HASH },
  { "nawk",        HL_HASH },
  { "nix-shell",   HL_HASH },
  { "node",        HL_C    },
  { "nu",          HL_HASH },
  { "osascript",   HL_HASH },
  { "perl",        HL_HASH },
  { "php",         HL_C    },
  { "pwsh",        HL_HASH },
  { "python",      HL_HASH },
  { "python2",     HL_HASH },
  { "python3",     HL_HASH },
  { "racket",      HL_LISP },
  { "ruby",        HL_HASH },
  { "runghc",      HL_ML   },
  { "runhaskell",  HL_ML   },
  { "rush",        HL_HASH },
  { "sbcl",        HL_LISP },
  { "scheme",      HL_LISP },
  { "sed",         HL_HASH },
  { "sh",          HL_HASH },
  { "swift",       HL_C    },
  { "tcl",         HL_HASH },
  { "tclsh",       HL_HASH },
  { "tcsh",        HL_HASH },
  { "wish",        HL_HASH },
  { "zsh",         HL_HASH }
  };
static const int shebang_table_size =
  (int) ( sizeof shebang_table / sizeof shebang_table[0] );


/* --------------------------------------------------------------------- *
 *  detection helpers
 * --------------------------------------------------------------------- */

/* Return pointer to the basename of path (after the last '/'), or path
   itself when there is no slash.  Never returns null. */
static const char * basename_of( const char * const path )
  {
  const char * const slash = strrchr( path, '/' );
  return slash ? slash + 1 : path;
  }


/* Return pointer to the file extension (the part after the last '.' in
   the basename), or null when there is no extension or the basename is
   a pure dotfile like '.bashrc'. */
static const char * extension_of( const char * const name )
  {
  const char * const dot = strrchr( name, '.' );
  if( !dot || dot == name ) return 0;
  return dot + 1;
  }


/* Lookup helpers.  Small tables, linear scan; lookup cost is paid
   once per loaded file (see print_lines in io.c for the cache). */

static enum Highlight_lang lookup_name( const char * const name )
  {
  int i;
  for( i = 0; i < name_table_size; ++i )
    if( strcmp( name, name_table[i].name ) == 0 )
      return name_table[i].lang;
  return HL_PLAIN;
  }


static enum Highlight_lang lookup_ext( const char * const ext )
  {
  int i;
  for( i = 0; i < ext_table_size; ++i )
    if( strcmp( ext, ext_table[i].ext ) == 0 )
      return ext_table[i].lang;
  return HL_PLAIN;
  }


static enum Highlight_lang lookup_shebang_interp( const char * const interp )
  {
  int i;
  for( i = 0; i < shebang_table_size; ++i )
    if( strcmp( interp, shebang_table[i].interp ) == 0 )
      return shebang_table[i].lang;
  return HL_PLAIN;
  }


/* Return the first word of [start, end) written NUL-terminated into buf,
   truncating to buflen-1 bytes.  Returns the number of bytes copied. */
static int copy_word( const char * const start, const char * const end,
                      char * const buf, const int buflen )
  {
  int i = 0;
  const char * p = start;
  while( p < end && *p != ' ' && *p != '\t' && *p != '\n' &&
         i < buflen - 1 )
    { buf[i++] = *p++; }
  buf[i] = 0;
  return i;
  }


/* Parse a shebang line and classify it.
   Accepts a direct interpreter path (e.g., '#!/bin/bash') and the
   '/usr/bin/env <interp>' form, with env flags ('-S', '-i', ...)
   skipped.  Returns the lang, or HL_PLAIN when the line is not a
   shebang or the interpreter is unknown. */
static enum Highlight_lang detect_shebang( const char * const line,
                                           const int len )
  {
  char buf[32];
  int i;

  if( len < 2 || line[0] != '#' || line[1] != '!' ) return HL_PLAIN;
  i = 2;
  while( i < len && ( line[i] == ' ' || line[i] == '\t' ) ) ++i;
  if( i >= len ) return HL_PLAIN;

  /* word1 is either the interpreter path or /usr/bin/env.  Find its
     extent, then find the basename within it. */
  const char * const word1_start = line + i;
  const char * word1_end = word1_start;
  while( word1_end < line + len && *word1_end != ' ' &&
         *word1_end != '\t' && *word1_end != '\n' )
    ++word1_end;
  const char * const slash =
    scan_last_slash( word1_start, word1_end - word1_start );
  const char * const base = slash ? slash + 1 : word1_start;
  const int blen = word1_end - base;

  /* 'env' means the real interpreter is the last whitespace-separated
     word on the line, possibly preceded by env flags like '-S'.  We
     skip over tokens that look like flags and settle on the first
     non-flag word after 'env'. */
  if( blen == 3 && memcmp( base, "env", 3 ) == 0 )
    {
    const char * p = word1_end;
    while( p < line + len )
      {
      while( p < line + len && ( *p == ' ' || *p == '\t' ) ) ++p;
      if( p >= line + len || *p == '\n' ) break;
      const char * const w_start = p;
      while( p < line + len && *p != ' ' && *p != '\t' && *p != '\n' ) ++p;
      if( *w_start != '-' )			/* not an env flag */
        {
        copy_word( w_start, p, buf, (int) sizeof buf );
        return lookup_shebang_interp( buf );
        }
      }
    return HL_PLAIN;
    }

  copy_word( base, word1_end, buf, (int) sizeof buf );
  return lookup_shebang_interp( buf );
  }


/* Classify by content of the first line when file name and extension
   both failed.  Returns HL_PLAIN when no heuristic matched. */
static enum Highlight_lang detect_first_line( const char * const line,
                                              const int len )
  {
  int i = 0;
  while( i < len && ( line[i] == ' ' || line[i] == '\t' ) ) ++i;
  if( i >= len ) return HL_PLAIN;

  if( i + 5 <= len && memcmp( line + i, "<?xml", 5 ) == 0 )
    return HL_MARKUP;
  if( i + 9 <= len &&
      ( memcmp( line + i, "<!DOCTYPE", 9 ) == 0 ||
        memcmp( line + i, "<!doctype", 9 ) == 0 ) )
    return HL_MARKUP;
  if( i + 5 <= len && memcmp( line + i, "%YAML", 5 ) == 0 )
    return HL_HASH;
  if( i + 10 <= len && memcmp( line + i, "diff --git", 10 ) == 0 )
    return HL_DIFF;
  if( i + 3 <= len && ( memcmp( line + i, "---", 3 ) == 0 ||
                        memcmp( line + i, "+++", 3 ) == 0 ) )
    return HL_DIFF;
  return HL_PLAIN;
  }


enum Highlight_lang highlight_detect( const char * filename,
                                      const char * first_line,
                                      int first_line_len )
  {
  enum Highlight_lang lang = HL_PLAIN;

  if( filename && filename[0] )
    {
    const char * const base = basename_of( filename );
    lang = lookup_name( base );
    if( lang != HL_PLAIN ) return lang;
    const char * const ext = extension_of( base );
    if( ext ) lang = lookup_ext( ext );
    if( lang != HL_PLAIN ) return lang;
    }
  if( first_line && first_line_len > 0 )
    {
    lang = detect_shebang( first_line, first_line_len );
    if( lang != HL_PLAIN ) return lang;
    lang = detect_first_line( first_line, first_line_len );
    }
  return lang;
  }


/* --------------------------------------------------------------------- *
 *  scanner: palette and shared helpers
 *
 *  Ten per-family scanners share five primitives: a color-write helper,
 *  identifier classification, a number scanner, a single-line quoted
 *  string scanner, and a keyword-table lookup.  The scanners run left
 *  to right, one pass, with no state beyond the current line.
 * --------------------------------------------------------------------- */

/* 256-color ANSI escapes (same palette the previous bat-based path
   used; pick something visible against both dark and light themes). */
#define C_RESET    "\033[0m"
#define C_COMMENT  "\033[38;5;243m"	/* grey */
#define C_STRING   "\033[38;5;114m"	/* green */
#define C_NUMBER   "\033[38;5;141m"	/* purple */
#define C_KEYWORD  "\033[38;5;203m"	/* red/orange */
#define C_PREPROC  "\033[38;5;175m"	/* pink */
#define C_TYPE     "\033[38;5;81m"	/* cyan */
#define C_TAG      "\033[38;5;75m"	/* blue */
#define C_HEAD     "\033[1;38;5;203m"	/* bold orange (markdown headings) */
#define C_ADD      "\033[38;5;114m"	/* green (diff +) */
#define C_DEL      "\033[38;5;203m"	/* red/orange (diff -) */
#define C_HUNK     "\033[38;5;81m"	/* cyan (@@) */


static void emit( FILE * const out, const char * const color,
                  const char * const p, const int len )
  {
  fputs( color, out );
  fwrite( p, 1, len, out );
  fputs( C_RESET, out );
  }


static bool is_ident_start( const unsigned char ch )
  { return isalpha( ch ) || ch == '_'; }

static bool is_ident_cont( const unsigned char ch )
  { return isalnum( ch ) || ch == '_'; }


/* Scan a numeric literal starting at p.  Returns the number of bytes
   consumed.  Handles hex (0x), binary (0b), octal (0o), decimals,
   floats with '.', exponents, and Rust/C++-style digit separators '_'
   and suffixes (u32, LL, f, ...). */
static int scan_number( const char * const p, const int len )
  {
  int i = 0;
  if( i >= len ) return 0;
  if( !isdigit( (unsigned char) p[i] ) ) return 0;

  if( p[i] == '0' && i + 1 < len &&
      ( p[i+1] == 'x' || p[i+1] == 'X' ) )
    {
    i += 2;
    while( i < len && ( isxdigit( (unsigned char) p[i] ) || p[i] == '_' ) )
      ++i;
    }
  else if( p[i] == '0' && i + 1 < len &&
           ( p[i+1] == 'b' || p[i+1] == 'B' ) )
    {
    i += 2;
    while( i < len && ( p[i] == '0' || p[i] == '1' || p[i] == '_' ) ) ++i;
    }
  else if( p[i] == '0' && i + 1 < len &&
           ( p[i+1] == 'o' || p[i+1] == 'O' ) )
    {
    i += 2;
    while( i < len && p[i] >= '0' && p[i] <= '7' ) ++i;
    }
  else
    {
    while( i < len && ( isdigit( (unsigned char) p[i] ) || p[i] == '_' ) )
      ++i;
    if( i < len && p[i] == '.' && i + 1 < len &&
        isdigit( (unsigned char) p[i+1] ) )
      {
      ++i;
      while( i < len && ( isdigit( (unsigned char) p[i] ) || p[i] == '_' ) )
        ++i;
      }
    if( i < len && ( p[i] == 'e' || p[i] == 'E' ) )
      {
      ++i;
      if( i < len && ( p[i] == '+' || p[i] == '-' ) ) ++i;
      while( i < len && isdigit( (unsigned char) p[i] ) ) ++i;
      }
    }
  /* numeric suffix: UL, f, i32, u64, ... */
  while( i < len && ( is_ident_cont( (unsigned char) p[i] ) ) ) ++i;
  return i;
  }


/* Scan a quoted string starting at p (p[0] is the opening quote).
   Returns the number of bytes consumed, including the closing quote
   when present; if the string runs off the end of the line, returns
   the entire remainder.  When honor_escape is true, backslashes escape
   the next byte (so "\"" stays open). */
static int scan_quoted( const char * const p, const int len,
                        const char quote, const bool honor_escape )
  {
  int i = 1;				/* skip opening quote */
  while( i < len )
    {
    if( honor_escape && p[i] == '\\' && i + 1 < len ) { i += 2; continue; }
    if( p[i] == quote ) return i + 1;
    ++i;
    }
  return i;				/* unterminated: swallow rest of line */
  }


/* Case-sensitive keyword match against a null-terminated table. */
static bool in_keyword_table( const char * const word, const int wlen,
                              const char * const * table )
  {
  int i;
  for( i = 0; table[i]; ++i )
    {
    const int klen = (int) strlen( table[i] );
    if( klen == wlen && memcmp( word, table[i], wlen ) == 0 ) return true;
    }
  return false;
  }


/* Case-insensitive variant, for SQL. */
static bool in_keyword_table_ci( const char * const word, const int wlen,
                                 const char * const * table )
  {
  int i, j;
  for( i = 0; table[i]; ++i )
    {
    const int klen = (int) strlen( table[i] );
    if( klen != wlen ) continue;
    for( j = 0; j < wlen; ++j )
      if( tolower( (unsigned char) word[j] ) !=
          tolower( (unsigned char) table[i][j] ) ) break;
    if( j == wlen ) return true;
    }
  return false;
  }


/* --------------------------------------------------------------------- *
 *  keyword tables
 *
 *  Each family carries one merged keyword list (union of the languages
 *  mapped to it) and an optional type list.  Coverage is intentionally
 *  generous: it is better to colour an unused word than to miss a
 *  common one.  The scanners consult the tables with a linear scan;
 *  list lengths are short enough that the cost is in the noise.
 * --------------------------------------------------------------------- */

/* C family: C, C++, ObjC, Java, C#, JS, TS, Rust, Go, Swift, Kotlin,
   Scala, D, Zig, Dart, Nim, Crystal, Groovy, GLSL, HLSL, Vala, etc. */
static const char * const c_keywords[] =
  {
  "abstract", "alignas", "alignof", "and", "as", "assert", "async", "await",
  "box", "break", "case", "catch", "chan", "class", "const", "constexpr",
  "continue", "crate", "def", "default", "defer", "delete", "do", "dyn",
  "else", "enum", "export", "extends", "extern", "fallthrough", "false",
  "final", "finally", "fn", "for", "foreach", "from", "fun", "func",
  "get", "go", "goto", "guard", "if", "impl", "implements", "import",
  "in", "inline", "instanceof", "interface", "internal", "is", "lateinit",
  "let", "loop", "macro", "match", "mod", "module", "move", "mut",
  "mutable", "namespace", "new", "nil", "none", "null", "nullptr",
  "object", "of", "open", "operator", "or", "out", "override", "package",
  "private", "protected", "pub", "public", "pure", "range", "readonly",
  "rec", "ref", "register", "repeat", "require", "return", "sealed",
  "select", "self", "set", "sizeof", "static", "struct", "super", "switch",
  "synchronized", "template", "this", "throw", "throws", "trait", "true",
  "try", "type", "typedef", "typeof", "union", "unsafe", "use", "using",
  "val", "var", "virtual", "void", "volatile", "when", "where", "while",
  "with", "yield",
  0 };

static const char * const c_types[] =
  {
  "Any", "Array", "Bool", "Box", "Byte", "Char", "Dict", "Double",
  "Error", "Float", "HashMap", "Int", "List", "Long", "Map", "Number",
  "Option", "Rc", "Result", "Set", "Short", "String", "Vec", "auto",
  "bool", "byte", "char", "double", "f32", "f64", "float", "i16",
  "i32", "i64", "i8", "int", "int16_t", "int32_t", "int64_t", "int8_t",
  "intptr_t", "isize", "long", "nullptr_t", "off_t", "ptrdiff_t",
  "rune", "short", "signed", "size_t", "ssize_t", "str", "string",
  "u16", "u32", "u64", "u8", "uint", "uint16_t", "uint32_t", "uint64_t",
  "uint8_t", "uintptr_t", "unsigned", "usize", "wchar_t",
  0 };


/* Hash-comment scripts: Python, Ruby, Perl, Shell, Lua, R, Julia,
   Elixir, Tcl, PowerShell, and so on.  Also used for TOML/YAML/INI
   files, so true/false/null enter the list. */
static const char * const hash_keywords[] =
  {
  "alias", "and", "async", "await", "begin", "break", "case", "catch",
  "class", "continue", "def", "defer", "del", "do", "done", "elif",
  "else", "elsif", "end", "ensure", "esac", "except", "false", "fi",
  "finally", "for", "foreach", "from", "function", "global", "if",
  "import", "in", "is", "lambda", "let", "local", "match", "module",
  "new", "next", "nil", "none", "nonlocal", "not", "null", "of", "or",
  "package", "pass", "print", "private", "proc", "public", "raise",
  "redo", "require", "rescue", "return", "self", "set", "source",
  "subroutine", "super", "switch", "then", "throw", "to", "true",
  "try", "typeof", "unless", "until", "use", "var", "when", "where",
  "while", "with", "yield",
  0 };

static const char * const hash_types[] =
  {
  "Array", "Bool", "Dict", "False", "Float", "Hash", "Int", "Integer",
  "List", "None", "Set", "Str", "String", "True", "Tuple", "bool",
  "bytes", "dict", "float", "int", "list", "set", "str", "tuple",
  0 };


static const char * const lisp_keywords[] =
  {
  "and", "begin", "case", "cond", "define", "defmacro", "defmethod",
  "defn", "defparameter", "defstruct", "defun", "defvar", "do", "else",
  "error", "fn", "if", "lambda", "let", "let*", "letrec", "loop",
  "macro", "module", "not", "or", "progn", "quote", "require", "return",
  "set!", "setq", "setf", "unless", "use", "when", "while",
  0 };


static const char * const ml_keywords[] =
  {
  "and", "as", "assert", "begin", "case", "class", "data", "default",
  "deriving", "do", "else", "end", "exception", "external", "false",
  "finally", "fn", "for", "forall", "fun", "function", "functor", "hiding",
  "if", "import", "in", "include", "infix", "infixl", "infixr", "instance",
  "lazy", "let", "match", "module", "mutable", "newtype", "object", "of",
  "open", "or", "private", "rec", "ref", "sig", "struct", "then", "to",
  "true", "try", "type", "val", "when", "where", "while", "with",
  0 };

static const char * const ml_types[] =
  {
  "Bool", "Char", "Double", "Either", "Float", "IO", "Int", "Integer",
  "List", "Map", "Maybe", "Ord", "Set", "String", "Unit", "bool", "char",
  "float", "int", "int32", "int64", "list", "option", "string", "unit",
  0 };


/* SQL: ANSI + common extensions.  Matched case-insensitively. */
static const char * const sql_keywords[] =
  {
  "add", "all", "alter", "and", "any", "array", "as", "asc", "autoincrement",
  "begin", "between", "by", "case", "cast", "check", "collate", "column",
  "commit", "constraint", "create", "cross", "current_date", "current_time",
  "current_timestamp", "database", "default", "delete", "desc", "distinct",
  "do", "drop", "else", "end", "escape", "except", "exists", "false",
  "foreign", "from", "full", "function", "grant", "group", "having", "if",
  "in", "index", "inner", "insert", "instead", "intersect", "into", "is",
  "join", "key", "left", "like", "limit", "natural", "no", "not", "null",
  "of", "offset", "on", "only", "or", "order", "outer", "over", "partition",
  "primary", "procedure", "rank", "references", "returning", "revoke",
  "right", "rollback", "row", "rows", "schema", "select", "set", "some",
  "table", "temp", "temporary", "then", "to", "transaction", "trigger",
  "true", "union", "unique", "update", "using", "values", "view", "when",
  "where", "window", "with",
  0 };

static const char * const sql_types[] =
  {
  "bigint", "binary", "bit", "blob", "boolean", "bytea", "char", "clob",
  "date", "datetime", "decimal", "double", "float", "int", "integer",
  "interval", "json", "jsonb", "money", "nchar", "nclob", "numeric",
  "nvarchar", "real", "serial", "smallint", "text", "time", "timestamp",
  "tinyint", "uuid", "varbinary", "varchar", "xml",
  0 };


/* x86/ARM assembly: just the common instructions and directives we
   expect to see; anything unknown stays uncolored. */
static const char * const asm_keywords[] =
  {
  "add", "adc", "and", "b", "bl", "blr", "br", "bx", "call", "cmp",
  "dec", "div", "eor", "idiv", "imul", "inc", "int", "ja", "jae", "jb",
  "jbe", "je", "jg", "jge", "jl", "jle", "jmp", "jne", "jnz", "jz",
  "lea", "ldr", "mov", "movl", "movq", "movw", "movzx", "mul", "neg",
  "nop", "not", "or", "pop", "push", "ret", "rol", "ror", "sar", "sbb",
  "shl", "shr", "str", "sub", "test", "xchg", "xor",
  ".align", ".ascii", ".asciz", ".balign", ".byte", ".data", ".double",
  ".end", ".endm", ".equ", ".extern", ".file", ".float", ".global",
  ".globl", ".ident", ".include", ".int", ".long", ".macro", ".p2align",
  ".rodata", ".section", ".set", ".short", ".size", ".space", ".string",
  ".text", ".type", ".word",
  0 };


/* --------------------------------------------------------------------- *
 *  per-family scanners
 * --------------------------------------------------------------------- */

/* Scan an identifier starting at p.  Returns length (>= 1).  Caller has
   already verified is_ident_start( p[0] ). */
static int scan_ident( const char * const p, const int len )
  {
  int i = 1;
  while( i < len && is_ident_cont( (unsigned char) p[i] ) ) ++i;
  return i;
  }


/* Emit identifier coloured as keyword or type, or plain otherwise. */
static void emit_word( FILE * const out, const char * const p,
                       const int wlen,
                       const char * const * keywords,
                       const char * const * types,
                       const bool ci )
  {
  if( types && ( ci ? in_keyword_table_ci( p, wlen, types )
                    : in_keyword_table( p, wlen, types ) ) )
    emit( out, C_TYPE, p, wlen );
  else if( keywords && ( ci ? in_keyword_table_ci( p, wlen, keywords )
                            : in_keyword_table( p, wlen, keywords ) ) )
    emit( out, C_KEYWORD, p, wlen );
  else
    fwrite( p, 1, wlen, out );
  }


/* Scan from p up to end of line, emitting line and block comments,
   strings, numbers, keywords, types, and C preprocessor directives.
   Covers all HL_C-family languages. */
static void scan_c( FILE * const out, const char * const line, const int len )
  {
  int i = 0;
  bool line_start = true;
  while( i < len && ( line[i] == ' ' || line[i] == '\t' ) )
    { putc( line[i++], out ); }
  if( i < len && line[i] == '#' && line_start )
    { emit( out, C_PREPROC, line + i, len - i ); return; }
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '/' && i + 1 < len && line[i+1] == '/' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '/' && i + 1 < len && line[i+1] == '*' )
      {
      int j = i + 2;
      while( j + 1 < len && !( line[j] == '*' && line[j+1] == '/' ) ) ++j;
      if( j + 1 < len ) j += 2; else j = len;
      emit( out, C_COMMENT, line + i, j - i );
      i = j; line_start = false; continue;
      }
    if( ch == '"' || ch == '\'' )
      {
      const int n = scan_quoted( line + i, len - i, ch, true );
      emit( out, C_STRING, line + i, n );
      i += n; line_start = false; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; line_start = false; continue;
      }
    if( is_ident_start( ch ) )
      {
      const int n = scan_ident( line + i, len - i );
      emit_word( out, line + i, n, c_keywords, c_types, false );
      i += n; line_start = false; continue;
      }
    if( !isspace( ch ) ) line_start = false;
    putc( ch, out );
    ++i;
    }
  }


/* Shared scanner for the hash-comment family: `#' line comments, `"'
   and `'' strings, numbers, keywords, and types.  Triple-quoted Python
   strings are not specially handled -- a triple quote just starts a
   normal string that runs to end of line, which is acceptable since
   ed's print command operates line by line anyway. */
static void scan_hash( FILE * const out, const char * const line,
                       const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '#' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '"' || ch == '\'' )
      {
      const int n = scan_quoted( line + i, len - i, ch, true );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; continue;
      }
    if( is_ident_start( ch ) )
      {
      const int n = scan_ident( line + i, len - i );
      emit_word( out, line + i, n, hash_keywords, hash_types, false );
      i += n; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


static void scan_lisp( FILE * const out, const char * const line,
                       const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == ';' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '"' )
      {
      const int n = scan_quoted( line + i, len - i, '"', true );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; continue;
      }
    /* lisp identifiers: allow !, ?, -, :, + besides alphanumerics */
    if( is_ident_start( ch ) )
      {
      int j = i + 1;
      while( j < len )
        {
        const unsigned char c2 = line[j];
        if( !( is_ident_cont( c2 ) || c2 == '-' || c2 == '!' ||
               c2 == '?' || c2 == ':' || c2 == '+' || c2 == '*' ||
               c2 == '/' || c2 == '<' || c2 == '>' || c2 == '=' ) )
          break;
        ++j;
        }
      const int n = j - i;
      emit_word( out, line + i, n, lisp_keywords, 0, false );
      i = j; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


/* ML-like: OCaml `(* ... *)`, Haskell `--` and `{- ... -}`, F#, SML.
   Strings `"..."`, numbers, keywords, types. */
static void scan_ml( FILE * const out, const char * const line, const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '-' && i + 1 < len && line[i+1] == '-' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '(' && i + 1 < len && line[i+1] == '*' )
      {
      int j = i + 2;
      while( j + 1 < len && !( line[j] == '*' && line[j+1] == ')' ) ) ++j;
      if( j + 1 < len ) j += 2; else j = len;
      emit( out, C_COMMENT, line + i, j - i );
      i = j; continue;
      }
    if( ch == '{' && i + 1 < len && line[i+1] == '-' )
      {
      int j = i + 2;
      while( j + 1 < len && !( line[j] == '-' && line[j+1] == '}' ) ) ++j;
      if( j + 1 < len ) j += 2; else j = len;
      emit( out, C_COMMENT, line + i, j - i );
      i = j; continue;
      }
    if( ch == '"' )
      {
      const int n = scan_quoted( line + i, len - i, '"', true );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; continue;
      }
    if( is_ident_start( ch ) )
      {
      const int n = scan_ident( line + i, len - i );
      emit_word( out, line + i, n, ml_keywords, ml_types, false );
      i += n; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


static void scan_sql( FILE * const out, const char * const line,
                      const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '-' && i + 1 < len && line[i+1] == '-' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '/' && i + 1 < len && line[i+1] == '*' )
      {
      int j = i + 2;
      while( j + 1 < len && !( line[j] == '*' && line[j+1] == '/' ) ) ++j;
      if( j + 1 < len ) j += 2; else j = len;
      emit( out, C_COMMENT, line + i, j - i );
      i = j; continue;
      }
    if( ch == '\'' || ch == '"' )
      {
      const int n = scan_quoted( line + i, len - i, ch, false );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; continue;
      }
    if( is_ident_start( ch ) )
      {
      const int n = scan_ident( line + i, len - i );
      emit_word( out, line + i, n, sql_keywords, sql_types, true );
      i += n; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


/* Markup: colour tags (<tag ...>), attribute values in quotes, and
   comments (<!-- -->).  We do not try to recognize the hundreds of
   HTML attributes; instead we colour the tag word and leave the rest
   of the tag interior in the default foreground. */
static void scan_markup( FILE * const out, const char * const line,
                         const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '<' && i + 3 < len && line[i+1] == '!' &&
        line[i+2] == '-' && line[i+3] == '-' )
      {
      int j = i + 4;
      while( j + 2 < len &&
             !( line[j] == '-' && line[j+1] == '-' && line[j+2] == '>' ) )
        ++j;
      if( j + 2 < len ) j += 3; else j = len;
      emit( out, C_COMMENT, line + i, j - i );
      i = j; continue;
      }
    if( ch == '<' )
      {
      int j = i + 1;
      while( j < len && line[j] != '>' ) ++j;
      if( j < len ) ++j;
      emit( out, C_TAG, line + i, j - i );
      i = j; continue;
      }
    if( ch == '&' )
      {
      int j = i + 1;
      while( j < len && line[j] != ';' && is_ident_cont( (unsigned char) line[j] ) )
        ++j;
      if( j < len && line[j] == ';' ) ++j;
      emit( out, C_KEYWORD, line + i, j - i );
      i = j; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


/* Markdown: colour headings, quotes, list markers, inline code, and
   bold/italic runs.  Best effort; exotic markdown extensions fall
   through as plain text. */
static void scan_markdown( FILE * const out, const char * const line,
                           const int len )
  {
  int i = 0, ws = 0;
  while( ws < len && ( line[ws] == ' ' || line[ws] == '\t' ) ) ++ws;
  /* heading: `#+ ` up to 6 hashes */
  if( ws < len && line[ws] == '#' )
    {
    int h = ws;
    while( h < len && h < ws + 6 && line[h] == '#' ) ++h;
    if( h < len && ( line[h] == ' ' || line[h] == '\t' ) )
      { emit( out, C_HEAD, line, len ); return; }
    }
  /* block quote */
  if( ws < len && line[ws] == '>' )
    { emit( out, C_COMMENT, line, len ); return; }
  /* fence */
  if( ws + 2 < len && line[ws] == '`' && line[ws+1] == '`' && line[ws+2] == '`' )
    { emit( out, C_STRING, line, len ); return; }
  /* list marker: -, *, + followed by space */
  if( ws + 1 < len && ( line[ws] == '-' || line[ws] == '*' ||
                        line[ws] == '+' ) && line[ws+1] == ' ' )
    {
    fwrite( line, 1, ws, out );
    emit( out, C_KEYWORD, line + ws, 1 );
    i = ws + 1;
    }
  /* inline runs */
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == '`' )
      {
      const int n = scan_quoted( line + i, len - i, '`', false );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( ( ch == '*' || ch == '_' ) && i + 1 < len &&
        line[i+1] == ch )
      {
      int j = i + 2;
      while( j + 1 < len && !( line[j] == ch && line[j+1] == ch ) ) ++j;
      if( j + 1 < len ) j += 2; else j = len;
      emit( out, C_KEYWORD, line + i, j - i );
      i = j; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


/* Diff/patch: colour by first char of the line. */
static void scan_diff( FILE * const out, const char * const line,
                       const int len )
  {
  if( len <= 0 ) return;
  if( len >= 3 && ( memcmp( line, "+++", 3 ) == 0 ||
                    memcmp( line, "---", 3 ) == 0 ) )
    { emit( out, C_KEYWORD, line, len ); return; }
  if( len >= 2 && memcmp( line, "@@", 2 ) == 0 )
    { emit( out, C_HUNK, line, len ); return; }
  if( len >= 5 && memcmp( line, "diff ", 5 ) == 0 )
    { emit( out, C_KEYWORD, line, len ); return; }
  if( line[0] == '+' ) { emit( out, C_ADD, line, len ); return; }
  if( line[0] == '-' ) { emit( out, C_DEL, line, len ); return; }
  fwrite( line, 1, len, out );
  }


static void scan_asm( FILE * const out, const char * const line,
                      const int len )
  {
  int i = 0;
  while( i < len )
    {
    const unsigned char ch = line[i];
    if( ch == ';' || ch == '#' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '/' && i + 1 < len && line[i+1] == '/' )
      { emit( out, C_COMMENT, line + i, len - i ); return; }
    if( ch == '"' || ch == '\'' )
      {
      const int n = scan_quoted( line + i, len - i, ch, true );
      emit( out, C_STRING, line + i, n );
      i += n; continue;
      }
    if( isdigit( ch ) )
      {
      const int n = scan_number( line + i, len - i );
      emit( out, C_NUMBER, line + i, n );
      i += n; continue;
      }
    if( ch == '%' || ch == '$' )
      {				/* register or immediate */
      int j = i + 1;
      while( j < len && ( is_ident_cont( (unsigned char) line[j] ) ||
                          line[j] == '.' ) ) ++j;
      emit( out, C_TYPE, line + i, j - i );
      i = j; continue;
      }
    if( is_ident_start( ch ) || ch == '.' )
      {
      int j = i;
      if( ch == '.' ) ++j;
      while( j < len && is_ident_cont( (unsigned char) line[j] ) ) ++j;
      const int n = j - i;
      emit_word( out, line + i, n, asm_keywords, 0, true );
      i = j; continue;
      }
    putc( ch, out );
    ++i;
    }
  }


void highlight_line( FILE * out, const char * p, int len,
                     enum Highlight_lang lang )
  {
  if( len <= 0 ) return;
  switch( lang )
    {
    case HL_C:        scan_c       ( out, p, len ); break;
    case HL_HASH:     scan_hash    ( out, p, len ); break;
    case HL_LISP:     scan_lisp    ( out, p, len ); break;
    case HL_ML:       scan_ml      ( out, p, len ); break;
    case HL_SQL:      scan_sql     ( out, p, len ); break;
    case HL_MARKUP:   scan_markup  ( out, p, len ); break;
    case HL_MARKDOWN: scan_markdown( out, p, len ); break;
    case HL_DIFF:     scan_diff    ( out, p, len ); break;
    case HL_ASM:      scan_asm     ( out, p, len ); break;
    case HL_PLAIN:
    default:          fwrite( p, 1, len, out ); break;
    }
  }


bool highlight_enabled( void )
  {
  static int cached = -1;		/* -1 unknown, 0 off, 1 on */
  if( cached < 0 )
    cached = ( isatty( 1 ) && !scripted() ) ? 1 : 0;
  return cached == 1;
  }
