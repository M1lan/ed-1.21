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
 *  line printing
 *
 *  Commit B delivers a pass-through implementation: output matches
 *  fwrite for every family.  Per-family scanners arrive in Commit C.
 * --------------------------------------------------------------------- */

void highlight_line( FILE * out, const char * p, int len,
                     enum Highlight_lang lang )
  {
  (void) lang;				/* not used yet */
  if( len > 0 ) fwrite( p, 1, len, out );
  }


bool highlight_enabled( void )
  {
  static int cached = -1;		/* -1 unknown, 0 off, 1 on */
  if( cached < 0 )
    cached = ( isatty( 1 ) && !scripted() ) ? 1 : 0;
  return cached == 1;
  }
