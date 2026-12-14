#ifndef SHELL_H
#define SHELL_H

/*
 * Command shell on the console: the console task in main.c hands every typed line to shell_run().
 * The first word is the command, the rest its arguments, separated by spaces or tabs:
 *
 *   help                          the commands with their usage
 *   tasks                         every task: priority, state, stack use
 *   led <yellow|blue|red> <on|off>
 *   leds [mask|sweep]             bench 16-LED bank (hex mask, or chase)
 *   fault <undef|invstate|div0>   a UsageFault from this task (board only)
 *   errors [clear]                receive error counters of the console UART
 *   status                        the message counters and stack report now
 *   eth                           link, static IP, MAC, RX/TX, HTTP hits (ping + http://.61/)
 *   coverage                      PC + COVERAGE=1 only: write .gcda (board: host Dump board)
 *   reset                         start over (board: system reset; PC: the program runs again)
 *
 * Answers are log lines tagged "shell", starting with the command echoed back:
 *   00:00:12.345 I shell  : > led red on
 * Implemented in src/app/shell.c.
 *
 * Docs: docs/guides/console.md "Typing"; src/walkthrough.md "3. What the tasks do".
 */

#define SHELL_MAX_WORDS	6	//command plus up to 5 arguments; more is refused

//Runs one line (NUL-terminated, changed in place). Blank lines do nothing. Call from a task:
//commands log, take the status mutex and may not return (fault, reset).
void shell_run(char *line);

//Splits line in place at spaces and tabs: each word gets a '\0' after it and a pointer in words.
//Returns the number of words, or max + 1 when there were more than max (words then holds the first max).
int shell_split(char *line, char *words[], int max);

#endif // SHELL_H
