#ifndef PRINT_COLOUR_H
#define PRINT_COLOUR_H

/*
 * ANSI SGR escape codes for coloured terminal output, used by log.c (see there for what gets which
 * colour). Each code sets the foreground colour, and the non-bold ones also start with 0 (reset), so
 * they clear a bold that came before. A terminal (gtkterm, screen, ./build.sh uart) shows them as colours; COLOUR=0
 * leaves them out of the log, for tools that would show the raw codes.
 *
 * Docs: https://en.wikipedia.org/wiki/ANSI_escape_code#SGR
 */

//RESET_COLOUR ends a coloured span
#define RESET_COLOUR      "\x1b[0m"
#define BLACK_COLOUR      "\x1b[0;30m"
#define RED_COLOUR        "\x1b[0;31m"
#define GREEN_COLOUR      "\x1b[0;32m"
#define YELLOW_COLOUR     "\x1b[0;33m"
#define BLUE_COLOUR       "\x1b[0;34m"
#define PURPLE_COLOUR     "\x1b[0;35m"
#define TEAL_COLOUR       "\x1b[0;36m"
#define LIGHT_GRAY_COLOUR "\x1b[0;37m"
#define DARK_GRAY_COLOUR  "\x1b[0;90m"
#define WHITE_COLOUR      "\x1b[0;97m"
#define BRIGHT_BLUE       "\x1b[0;94m"
#define BRIGHT_PURPLE     "\x1b[0;95m"
#define BRIGHT_TEAL       "\x1b[0;96m"
#define BOLD_RED          "\x1b[1;31m"
#define BOLD_GREEN        "\x1b[1;32m"
#define BOLD_YELLOW       "\x1b[1;33m"
#define BOLD_BLUE         "\x1b[1;34m"
#define BOLD_PURPLE       "\x1b[1;35m"
#define BOLD_TEAL         "\x1b[1;36m"
#define BOLD_WHITE        "\x1b[1;97m"
#define WHITE_ON_YELLOW   "\x1b[0;1;97;43m"	//bold white text on a yellow background

#endif // PRINT_COLOUR_H
