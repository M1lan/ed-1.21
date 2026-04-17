/* io.c: i/o routines for the ed line editor */
/* GNU ed - The GNU line editor.
   Copyright (C) 1993, 1994 Andrew L. Moore, Talke Studio
   Copyright (C) 2006-2025 Antonio Diaz Diaz.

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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ed.h"


static const line_t * unterminated_line = 0;	/* last line has no '\n' */
static int linenum_ = 0;			/* script line number */

int linenum( void ) { return linenum_; }

void reset_unterminated_line( void ) { unterminated_line = 0; }

void unmark_unterminated_line( const line_t * const lp )
  { if( unterminated_line == lp ) unterminated_line = 0; }

static bool unterminated_last_line( void )
  { return ( unterminated_line != 0 &&
             unterminated_line == search_line_node( last_addr() ) ); }


/* print text to stdout */
static void print_line( const char * p, int len, const int pflags )
  {
  const char escapes[] = "\a\b\f\n\r\t\v";
  const char escchars[] = "abfnrtv";
  int col = 0;

  if( pflags & pf_n ) { printf( "%d\t", current_addr() ); col = 8; }
  while( --len >= 0 )
    {
    const unsigned char ch = *p++;
    if( !( pflags & pf_l ) ) putchar( ch );
    else
      {
      if( ++col > window_columns() ) { col = 1; fputs( "\\\n", stdout ); }
      if( ch >= 32 && ch <= 126 )
        { if( ch == '$' || ch == '\\' ) { ++col; putchar('\\'); }
          putchar( ch ); }
      else
        {
        char * const p = strchr( escapes, ch );
        ++col; putchar('\\');
        if( ch && p ) putchar( escchars[p-escapes] );
        else
          {
          col += 2;
          putchar( ( ( ch >> 6 ) & 7 ) + '0' );
          putchar( ( ( ch >> 3 ) & 7 ) + '0' );
          putchar( ( ch & 7 ) + '0' );
          }
        }
      }
    }
  if( !traditional() && ( pflags & pf_l ) ) putchar('$');
  putchar('\n');
  }


/* extract file extension from filename, return pointer to ext (after the dot)
   or null if no extension found */
static const char * get_file_extension( const char * const filename )
  {
  if( !filename || !filename[0] ) return 0;
  const char * const dot = strrchr( filename, '.' );
  if( !dot || dot == filename ) return 0;
  /* make sure the dot is after the last path separator */
  const char * const slash = strrchr( filename, '/' );
  if( slash && dot < slash ) return 0;
  return dot + 1;
  }


/* --- Simple fallback syntax highlighting (used when bat is unavailable) --- */

/* ANSI color escape sequences */
#define C_RESET   "\033[0m"
#define C_COMMENT "\033[38;5;243m"      /* grey */
#define C_STRING  "\033[38;5;114m"      /* green */
#define C_NUMBER  "\033[38;5;141m"      /* purple */
#define C_KEYWORD "\033[38;5;203m"      /* red/orange */
#define C_PREPROC "\033[38;5;175m"      /* magenta/pink */
#define C_TYPE    "\033[38;5;81m"       /* cyan */

/* language families for keyword selection */
enum Lang_family { LF_NONE = 0, LF_C, LF_SCRIPT, LF_SHELL };

static enum Lang_family lang_family_from_ext( const char * ext )
  {
  /* C-family: c, h, cc, cpp, cxx, java, js, ts, cs, go, rs, swift, m */
  if( strcmp( ext, "c" ) == 0 || strcmp( ext, "h" ) == 0 ||
      strcmp( ext, "cc" ) == 0 || strcmp( ext, "cpp" ) == 0 ||
      strcmp( ext, "cxx" ) == 0 || strcmp( ext, "java" ) == 0 ||
      strcmp( ext, "js" ) == 0 || strcmp( ext, "ts" ) == 0 ||
      strcmp( ext, "jsx" ) == 0 || strcmp( ext, "tsx" ) == 0 ||
      strcmp( ext, "cs" ) == 0 || strcmp( ext, "go" ) == 0 ||
      strcmp( ext, "rs" ) == 0 || strcmp( ext, "swift" ) == 0 ||
      strcmp( ext, "m" ) == 0 || strcmp( ext, "mm" ) == 0 ||
      strcmp( ext, "kt" ) == 0 || strcmp( ext, "scala" ) == 0 ||
      strcmp( ext, "d" ) == 0 || strcmp( ext, "zig" ) == 0 )
    return LF_C;
  /* scripting: py, rb, pl, lua, r, jl, ex, exs, erl, hs, ml, el, lisp, clj */
  if( strcmp( ext, "py" ) == 0 || strcmp( ext, "rb" ) == 0 ||
      strcmp( ext, "pl" ) == 0 || strcmp( ext, "lua" ) == 0 ||
      strcmp( ext, "r" ) == 0 || strcmp( ext, "jl" ) == 0 ||
      strcmp( ext, "ex" ) == 0 || strcmp( ext, "exs" ) == 0 ||
      strcmp( ext, "erl" ) == 0 || strcmp( ext, "hs" ) == 0 ||
      strcmp( ext, "ml" ) == 0 || strcmp( ext, "el" ) == 0 ||
      strcmp( ext, "lisp" ) == 0 || strcmp( ext, "clj" ) == 0 ||
      strcmp( ext, "php" ) == 0 )
    return LF_SCRIPT;
  /* shell: sh, bash, zsh, fish, ksh, csh */
  if( strcmp( ext, "sh" ) == 0 || strcmp( ext, "bash" ) == 0 ||
      strcmp( ext, "zsh" ) == 0 || strcmp( ext, "fish" ) == 0 ||
      strcmp( ext, "ksh" ) == 0 || strcmp( ext, "csh" ) == 0 )
    return LF_SHELL;
  return LF_NONE;
  }

/* C-family keywords */
static const char * const c_keywords[] = {
  "auto", "break", "case", "catch", "class", "const", "continue",
  "default", "do", "else", "enum", "extern", "false", "final", "for",
  "goto", "if", "inline", "namespace", "new", "nil", "null", "private",
  "protected", "public", "return", "sizeof", "static", "struct",
  "switch", "template", "this", "throw", "true", "try", "typedef",
  "typeof", "union", "using", "virtual", "void", "volatile", "while",
  0 };

/* C-family type keywords */
static const char * const c_types[] = {
  "bool", "char", "double", "float", "int", "long", "short", "signed",
  "size_t", "string", "unsigned",
  0 };

/* scripting keywords */
static const char * const script_keywords[] = {
  "and", "as", "assert", "break", "class", "continue", "def", "del",
  "elif", "else", "end", "except", "false", "finally", "fn", "for",
  "from", "if", "import", "in", "is", "lambda", "let", "match", "nil",
  "none", "not", "or", "pass", "raise", "return", "self", "then",
  "true", "try", "unless", "until", "when", "while", "with", "yield",
  0 };

/* shell keywords */
static const char * const shell_keywords[] = {
  "case", "do", "done", "elif", "else", "esac", "fi", "for",
  "function", "if", "in", "local", "return", "select", "then",
  "until", "while",
  0 };

/* check if word matches any keyword in a null-terminated list */
static bool is_keyword( const char * word, int len, const char * const * list )
  {
  for( ; *list; ++list )
    {
    const char * kw = *list;
    const int kwlen = strlen( kw );
    if( kwlen == len && memcmp( word, kw, len ) == 0 ) return true;
    }
  return false;
  }

/* return true if character can appear in an identifier */
static bool is_ident( unsigned char ch )
  { return isalnum( ch ) || ch == '_'; }


/* print a single line with basic syntax highlighting to stdout.
   simple one-pass left-to-right scanner. */
static void print_line_highlighted( const char * p, int len,
                                    enum Lang_family lf )
  {
  const char * const end = p + len;
  bool line_start = true;          /* for detecting preprocessor lines */

  while( p < end )
    {
    const unsigned char ch = *p;

    /* single-line comment: // (C-family) or # (shell/script) */
    if( ( lf == LF_C && ch == '/' && p + 1 < end && p[1] == '/' ) ||
        ( ( lf == LF_SHELL || lf == LF_SCRIPT ) && ch == '#' ) )
      { fputs( C_COMMENT, stdout ); fwrite( p, 1, end - p, stdout );
        fputs( C_RESET, stdout ); return; }

    /* block comment start: only detect opening, print to end of line */
    if( lf == LF_C && ch == '/' && p + 1 < end && p[1] == '*' )
      { fputs( C_COMMENT, stdout ); fwrite( p, 1, end - p, stdout );
        fputs( C_RESET, stdout ); return; }

    /* preprocessor: # at start of line (after optional whitespace) for C */
    if( lf == LF_C && ch == '#' && line_start )
      { fputs( C_PREPROC, stdout ); fwrite( p, 1, end - p, stdout );
        fputs( C_RESET, stdout ); return; }

    /* strings: "..." or '...' with backslash escaping */
    if( ch == '"' || ch == '\'' )
      {
      const char quote = ch;
      const char * s = p + 1;
      while( s < end && *s != quote )
        { if( *s == '\\' && s + 1 < end ) ++s; ++s; }
      if( s < end ) ++s;        /* include closing quote */
      fputs( C_STRING, stdout ); fwrite( p, 1, s - p, stdout );
      fputs( C_RESET, stdout );
      p = s; line_start = false; continue;
      }

    /* numbers: digit optionally preceded by sign, includes hex 0x */
    if( isdigit( ch ) ||
        ( ( ch == '-' || ch == '+' ) && p + 1 < end && isdigit( (unsigned char)p[1] ) &&
          ( p == end - len || !is_ident( (unsigned char)p[-1] ) ) ) )
      {
      const char * s = p;
      if( ch == '-' || ch == '+' ) ++s;
      if( *s == '0' && s + 1 < end && ( s[1] == 'x' || s[1] == 'X' ) )
        { s += 2; while( s < end && isxdigit( (unsigned char)*s ) ) ++s; }
      else
        { while( s < end && ( isdigit( (unsigned char)*s ) || *s == '.' ) ) ++s; }
      /* optional suffix like UL, f, etc */
      while( s < end && isalpha( (unsigned char)*s ) ) ++s;
      fputs( C_NUMBER, stdout ); fwrite( p, 1, s - p, stdout );
      fputs( C_RESET, stdout );
      p = s; line_start = false; continue;
      }

    /* identifiers and keywords */
    if( isalpha( ch ) || ch == '_' )
      {
      const char * s = p;
      while( s < end && is_ident( (unsigned char)*s ) ) ++s;
      const int wlen = s - p;
      const char * const * kws = 0;
      const char * const * tys = 0;
      if( lf == LF_C ) { kws = c_keywords; tys = c_types; }
      else if( lf == LF_SCRIPT ) kws = script_keywords;
      else if( lf == LF_SHELL ) kws = shell_keywords;

      if( tys && is_keyword( p, wlen, tys ) )
        { fputs( C_TYPE, stdout ); fwrite( p, 1, wlen, stdout );
          fputs( C_RESET, stdout ); }
      else if( kws && is_keyword( p, wlen, kws ) )
        { fputs( C_KEYWORD, stdout ); fwrite( p, 1, wlen, stdout );
          fputs( C_RESET, stdout ); }
      else
        fwrite( p, 1, wlen, stdout );
      p = s; line_start = false; continue;
      }

    if( !isspace( ch ) ) line_start = false;
    putchar( ch );
    ++p;
    }
  }


/* print a range of lines to stdout */
bool print_lines( int from, const int to, const int pflags )
  {
  line_t * const ep = search_line_node( inc_addr( to ) );
  line_t * bp = search_line_node( from );

  if( !from ) { invalid_address(); return false; }
  while( bp != ep )
    {
    const char * const s = get_sbuf_line( bp );
    if( !s ) return false;
    set_current_addr( from++ );
    print_line( s, bp->len, pflags );
    bp = bp->q_forw;
    }
  return true;
  }


/* check if bat is available (cached after first call) */
static bool bat_available( void )
  {
  static int cached = -1;      /* -1 = unknown, 0 = no, 1 = yes */
  if( cached < 0 )
    cached = ( system( "command -v bat >/dev/null 2>&1" ) == 0 ) ? 1 : 0;
  return cached == 1;
  }


/* print a range of lines to stdout with syntax highlighting via bat */
bool print_lines_bat( int from, const int to )
  {
  line_t * const ep = search_line_node( inc_addr( to ) );
  line_t * bp = search_line_node( from );

  if( !from ) { invalid_address(); return false; }

  const char * const ext = get_file_extension( get_def_filename() );
  if( ext && bat_available() )
    {
    char cmd[256];
    snprintf( cmd, sizeof cmd, "bat -pp --color=always --language=%s", ext );
    FILE * const bat_fp = popen( cmd, "w" );
    if( bat_fp )
      {
      while( bp != ep )
        {
        const char * const s = get_sbuf_line( bp );
        if( !s ) { pclose( bat_fp ); return false; }
        set_current_addr( from++ );
        fwrite( s, 1, bp->len, bat_fp );
        fputc( '\n', bat_fp );
        bp = bp->q_forw;
        }
      pclose( bat_fp );
      return true;
      }
    }

  /* fallback: no extension or bat unavailable, use built-in highlighter */
  {
  const enum Lang_family lf = ext ? lang_family_from_ext( ext ) : LF_NONE;
  while( bp != ep )
    {
    const char * const s = get_sbuf_line( bp );
    if( !s ) return false;
    set_current_addr( from++ );
    if( lf != LF_NONE )
      { print_line_highlighted( s, bp->len, lf ); putchar( '\n' ); }
    else
      print_line( s, bp->len, pf_p );
    bp = bp->q_forw;
    }
  }
  return true;
  }


/* return the parity of escapes at the end of a string */
static bool trailing_escape( const char * const s, int len )
  {
  bool odd_escape = false;
  while( --len >= 0 && s[len] == '\\' ) odd_escape = !odd_escape;
  return odd_escape;
  }


/* If *ibufpp contains an escaped newline, get an extended line (one
   with escaped newlines) from stdin.
   The backslashes escaping the newlines are stripped.
   Return line length in *lenp, including the trailing newline.
*/
bool get_extended_line( const char ** const ibufpp, int * const lenp,
                        const bool strip_escaped_newlines )
  {
  static char * buf = 0;
  static int bufsz = 0;
  int len;

  for( len = 0; (*ibufpp)[len++] != '\n'; ) ;
  if( len < 2 || !trailing_escape( *ibufpp, len - 1 ) )
    { if( lenp ) *lenp = len; return true; }
  if( !resize_buffer( &buf, &bufsz, len + 1 ) ) return false;
  memcpy( buf, *ibufpp, len );
  --len; buf[len-1] = '\n';			/* strip trailing esc */
  if( strip_escaped_newlines ) --len;		/* strip newline */
  while( true )
    {
    int len2;
    const char * const s = get_stdin_line( &len2 );
    if( !s ) return false;			/* error */
    if( len2 <= 0 ) return false;		/* EOF */
    if( !resize_buffer( &buf, &bufsz, len + len2 + 1 ) ) return false;
    memcpy( buf + len, s, len2 );
    len += len2;
    if( len2 < 2 || !trailing_escape( buf, len - 1 ) ) break;
    --len; buf[len-1] = '\n';			/* strip trailing esc */
    if( strip_escaped_newlines ) --len;		/* strip newline */
    }
  buf[len] = 0;
  *ibufpp = buf;
  if( lenp ) *lenp = len;
  return true;
  }


/* Read a line of text from stdin.
   Incomplete lines (lacking the trailing newline) are discarded.
   Return pointer to buffer and line size (including trailing newline),
   or 0 if error, or *sizep = 0 if EOF.
*/
const char * get_stdin_line( int * const sizep )
  {
  static char * buf = 0;
  static int bufsz = 0;
  int i = 0;

  while( true )
    {
    const int c = getchar();
    if( !resize_buffer( &buf, &bufsz, i + 2 ) ) { *sizep = 0; return 0; }
    if( c == EOF )
      {
      if( ferror( stdin ) )
        {
        show_strerror( "stdin", errno );
        set_error_msg( "Cannot read stdin" );
        clearerr( stdin );
        *sizep = 0; return 0;
        }
      if( feof( stdin ) )
        {
        set_error_msg( "Unexpected end-of-file" );
        clearerr( stdin );
        buf[0] = 0; *sizep = 0; if( i > 0 ) ++linenum_;	/* discard line */
        return buf;
        }
      }
    else
      {
      buf[i++] = c; if( c == 0 ) set_binary(); if( c != '\n' ) continue;
      ++linenum_; buf[i] = 0; *sizep = i;
      return buf;
      }
    }
  }


/* Read a line of text from a stream.
   Return pointer to buffer and line size (including trailing newline
   if it exists and is not added now).
*/
static const char * read_stream_line( const char * const filename,
                                      FILE * const fp, int * const sizep,
                                      bool * const newline_addedp )
  {
  static char * buf = 0;
  static int bufsz = 0;
  int c, i = 0;

  while( true )
    {
    if( !resize_buffer( &buf, &bufsz, i + 2 ) ) return 0;
    c = getc( fp ); if( c == EOF ) break;
    buf[i++] = c;
    if( c == 0 ) set_binary();
    else if( c == '\n' )		/* remove CR only from CR/LF pairs */
      { if( strip_cr() && i > 1 && buf[i-2] == '\r' ) { buf[i-2] = '\n'; --i; }
        break; }
    }
  buf[i] = 0;
  if( c == EOF )
    {
    if( ferror( fp ) )
      {
      show_strerror( filename, errno );
      set_error_msg( "Cannot read input file" );
      return 0;
      }
    else if( i )
      {
      buf[i] = '\n'; buf[i+1] = 0; *newline_addedp = true;
      if( !isbinary() ) ++i;
      }
    }
  *sizep = i;
  return buf;
  }


/* Read a stream into the editor buffer.
   Return number of bytes read, or -1 if error.
*/
static long read_stream( const char * const filename, FILE * const fp,
                         const int addr )
  {
  line_t * lp = search_line_node( addr );
  undo_t * up = 0;
  long total_size = 0;		/* number of bytes read */
  const bool o_isbinary = isbinary();
  const bool appended = ( addr == last_addr() );
  const bool o_unterminated_last_line = unterminated_last_line();
  bool newline_added = false;

  set_current_addr( addr );
  while( true )
    {
    int size = 0;
    const char * const s =
      read_stream_line( filename, fp, &size, &newline_added );
    if( !s ) return -1;
    if( size <= 0 ) break;
    total_size += size;
    disable_interrupts();
    if( !put_sbuf_line( s, size + newline_added ) )
      { enable_interrupts(); return -1; }
    lp = lp->q_forw;
    if( up ) up->tail = lp;
    else
      {
      up = push_undo_atom( UADD, current_addr(), current_addr() );
      if( !up ) { enable_interrupts(); return -1; }
      }
    enable_interrupts();
    }
  if( !scripted() )
    { if( addr && appended && total_size && o_unterminated_last_line )
        fputs( "Newline inserted\n", stdout );		/* before stream */
      else if( newline_added && ( !appended || !isbinary() ) )
        fputs( "Newline appended\n", stdout ); }	/* after stream */
  if( !appended && isbinary() && !o_isbinary && newline_added )
    ++total_size;
  if( appended && isbinary() && ( newline_added || total_size == 0 ) )
    unterminated_line = search_line_node( last_addr() );
  return total_size;
  }


/* Read a named file/pipe into the buffer.
   Return line count, -1 if file not found, -2 if fatal error.
*/
int read_file( const char * const filename, const int addr,
               bool * const read_onlyp )
  {
  FILE * fp;
  int ret;

  if( *filename == '!' ) fp = popen( filename + 1, "r" );
  else if( !( fp = fopen( filename, "r+" ) ) && errno != ENOENT &&
           ( fp = fopen( filename, "r" ) ) && read_onlyp && !modified() )
    *read_onlyp = true;
  if( !fp )
    { show_strerror( filename, errno );
      set_error_msg( "Cannot open input file" ); return -1; }
  const long size = read_stream( filename, fp, addr );	/* file size in bytes */
  if( *filename == '!' ) ret = pclose( fp ); else ret = fclose( fp );
  if( size < 0 ) return -2;
  if( ret < 0 )
    { show_strerror( filename, errno );
      set_error_msg( "Cannot close input file" ); return -2; }
  if( !scripted() ) printf( "%lu\n", size );
  return current_addr() - addr;	/* current_addr updated by add_line_node */
  }


/* Write a range of lines to a stream.
   Return number of bytes written, or -1 if error.
*/
static long write_stream( const char * const filename, FILE * const fp,
                          int from, const int to )
  {
  line_t * lp = search_line_node( from );
  long size = 0;		/* number of bytes written */

  while( from && from <= to )
    {
    int len;
    char * p = get_sbuf_line( lp );
    if( !p ) return -1;
    len = lp->len;
    if( from != last_addr() || !isbinary() || !unterminated_last_line() )
      p[len++] = '\n';
    size += len;
    while( --len >= 0 )
      if( fputc( *p++, fp ) == EOF )
        {
        show_strerror( filename, errno );
        set_error_msg( "Cannot write file" );
        return -1;
        }
    ++from; lp = lp->q_forw;
    }
  return size;
  }


/* Write a range of lines to a named file/pipe.
   Return line count, or -1 if error.
*/
int write_file( const char * const filename, const char * const mode,
                const int from, const int to )
  {
  FILE * fp;
  int ret;

  if( *filename == '!' ) fp = popen( filename + 1, "w" );
  else fp = fopen( filename, mode );
  if( !fp )
    { show_strerror( filename, errno );
      set_error_msg( "Cannot open output file" ); return -1; }
  const long size = write_stream( filename, fp, from, to );	/* bytes written */
  if( *filename == '!' ) ret = pclose( fp ); else ret = fclose( fp );
  if( size < 0 ) return -1;
  if( ret < 0 )
    { show_strerror( filename, errno );
      set_error_msg( "Cannot close output file" ); return -1; }
  if( !scripted() ) printf( "%lu\n", size );
  return ( from && from <= to ) ? to - from + 1 : 0;
  }
