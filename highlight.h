/* highlight.h: syntax highlighting for the ed line editor. */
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

/* ed's built-in, dependency-free syntax highlighter.

   The highlighter classifies files into ten lexical families and runs a
   small single-pass scanner for each.  Family coverage is intentionally
   coarse: we do not try to distinguish Rust from Go at the token level,
   because they share comment and string syntax.  Per-language keyword
   tables disambiguate the common cases, and the remainder is "best
   effort" -- acceptable losses for a line editor print command.

   Detection is performed once per loaded file, by file name, by file
   extension, by shebang line, and by first-line heuristics, in that
   order of precedence.  Highlighting is only emitted when stdout is a
   terminal and scripted mode is off, so piped and -s output remain byte
   identical to the unhighlighted print.
*/

#include <stdbool.h>
#include <stdio.h>

enum Highlight_lang
  {
  HL_PLAIN = 0,		/* no highlighting */
  HL_C,			/* C, C++, ObjC, Java, C#, JS/TS, Rust, Go, Swift, ... */
  HL_HASH,		/* Python, Ruby, Perl, Shell, TOML, YAML, Make, ... */
  HL_LISP,		/* Lisp, Scheme, Racket, Clojure, Emacs Lisp */
  HL_ML,		/* OCaml, Haskell, F#, SML */
  HL_SQL,		/* SQL dialects (case-insensitive keywords) */
  HL_MARKUP,		/* HTML, XML, SVG, XSL, ... */
  HL_MARKDOWN,		/* Markdown, AsciiDoc (best-effort) */
  HL_DIFF,		/* unified/context diffs and patches */
  HL_ASM		/* assembly (x86, ARM, ...) */
  };


/* Return the best-guess family for the given file.
   filename may be null or empty.  first_line may be null or empty and
   first_line_len is ignored when first_line is null.  Never fails; on
   inability to classify, returns HL_PLAIN. */
enum Highlight_lang highlight_detect( const char * filename,
                                      const char * first_line,
                                      int first_line_len );


/* Write one line of text to out, colorized for the given family.
   The output has no trailing newline.  The function never writes ANSI
   escapes for HL_PLAIN; output is byte-identical to fwrite in that case. */
void highlight_line( FILE * out, const char * p, int len,
                     enum Highlight_lang lang );


/* True when ANSI coloring should be emitted on the default print path:
   stdout is a tty and ed is not in scripted mode.  Cached after the
   first call. */
bool highlight_enabled( void );
