/*
  MIT License

  Copyright (c) 2026 notweerdmonk

  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files (the "Software"), to deal
  in the Software without restriction, including without limitation the rights
  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  SOFTWARE.
*/

/**
 * @file logverifier.c
 * @brief POSIX C regular-expression-based log verifier.
 * @author gpt-5.6-luna
 *
 * The verifier supports line-buffered and streaming input modes. Input is
 * verified one complete line at a time, even when streaming mode reads the
 * input one byte at a time.
 *
 * The default accepted form is:
 *
 *     09-17-2026:13:01:01: file.c:000100: <SGR>CRITICAL<SGR> Thanks...
 *
 * For example, the actual bytes may be:
 *
 *     09-17-2026:13:01:01: file.c:000100: \x1b[1;31mCRITICAL\x1b[0m Thanks...
 *
 * The optional command-line program is enabled by defining
 * @c LOGVERIFIER_MAIN during compilation.
 *
 * Compile:
 *
 *     cc -std=c11 -Wall -Wextra -pedantic \
 *         -DLOGVERIFIER_MAIN logverifier.c -o logverifier
 *
 * POSIX regular expressions are required. Long command-line options use
 * getopt_long(), which is commonly available on POSIX-compatible systems.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <regex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>


/**
 * @brief Input-processing mode.
 */
typedef enum {
    /** Read input using getline(). */
    LV_LINE_BUFFERED = 0,

    /** Read input one byte at a time and assemble complete lines. */
    LV_STREAMING = 1
} LVMode;


/**
 * @brief Log verifier state.
 *
 * The verifier always has at least one regular expression after a successful
 * call to lv_init(). The default regular expression is installed initially.
 *
 * Additional expressions may be installed with the internal
 * lv_add_regex() function. A line matches if it matches any configured
 * expression.
 */
typedef struct {
    /** Input-processing mode. */
    LVMode mode;

    /** Input stream. The caller retains ownership of this FILE pointer. */
    FILE *stream;

    /** Dynamically allocated regular expressions. */
    regex_t *regexes;

    /** Number of initialized expressions in regexes. */
    size_t regex_count;

    /** Allocated capacity of regexes. */
    size_t regex_cap;

    /**
     * Used only by streaming mode.
     */
    char *line;

    /** Number of characters currently stored in line. */
    size_t line_len;

    /** Allocated capacity of line. */
    size_t line_cap;
} LVVerifier;


/**
 * @brief CSI / SGR regular-expression fragment.
 *
 * This expression recognizes sequences of the general form:
 *
 *     ESC [ parameters m
 *
 * Examples include:
 *
 *     \x1b[31m
 *     \x1b[1;31m
 *     \x1b[0m
 *
 * The expression also permits other CSI final bytes. The parameter portion
 * may be empty or may contain numeric, semicolon, and question-mark
 * characters.
 *
 * The ESC character must be written as \033 in a C string. The expression
 * below uses \033 followed by a separately escaped left bracket.
 */


/**
 * @brief Default log expression.
 *
 * The expression accepts log records in this form:
 *
 *     MM-DD-YYYY:HH:MM:SS: filename.c/cpp:line: SGR(CRITICAL) message
 *
 * The message portion may contain any character except carriage return or
 * newline.
 */
static const char DEFAULT_REGEX[] =
    "^"
    /*
     * Optional CSI/SGR sequences before the timestamp.
     */
    "(\033\\[[0-9;?]*[ -/]*[@-~])*"

    /*
     * Either a calendar timestamp or a Unix epoch timestamp.
     */
    "("
        "[0-9]{2}-[0-9]{2}-[0-9]{4}:"
        "[0-9]{2}:[0-9]{2}:[0-9]{2}"
        "|"
        "[0-9]+"
    ")"
    "[[:space:]]*[-:][[:space:]]*"

    /*
     * Source filename and line number.
     */
    "[^-:[:space:]]+\\.(c|cc|.cpp|.h|.hpp)"
    "[[:space:]]*[-:][[:space:]]*"
    "[0-9]+"
    "[[:space:]]*[-:][[:space:]]*"

    /*
     * Optional CSI/SGR sequences before and after the log level.
     */
    "(\033\\[[0-9;?]*[ -/]*[@-~])*"
    "[A-Za-z0-9_-]+"
    "(\033\\[[0-9;?]*[ -/]*[@-~])*"

    /*
     * Separator and message.
     */
    "[[:space:]]*[-:][[:space:]]*"
    "[^\r\n]*"
    "$";

/**
 * @brief Free all compiled regular expressions in a verifier.
 *
 * @param[in,out] v Verifier whose expressions should be freed.
 */
static void lv_free_regexes(LVVerifier *v)
{
    size_t i;

    if (v == NULL)
        return;

    for (i = 0; i < v->regex_count; ++i)
        regfree(&v->regexes[i]);

    free(v->regexes);

    v->regexes = NULL;
    v->regex_count = 0;
    v->regex_cap = 0;
}


/**
 * @brief Add a regular expression to a verifier.
 *
 * The expression is compiled internally. The caller retains ownership of
 * the pattern string.
 *
 * @param[in,out] v       Verifier to modify.
 * @param[in]     pattern POSIX extended regular-expression pattern.
 *
 * @return 0 on success, EINVAL for invalid arguments, ENOMEM for an
 *         allocation failure, or a regcomp() error code.
 */
static int lv_add_regex(LVVerifier *v, const char *pattern)
{
    regex_t compiled;
    regex_t *new_regexes;
    size_t new_cap;
    int rc;

    if (v == NULL || pattern == NULL)
        return EINVAL;

    rc = regcomp(&compiled, pattern, REG_EXTENDED);
    if (rc != 0)
        return rc;

    if (v->regex_count == v->regex_cap) {
        new_cap = v->regex_cap ? v->regex_cap * 2 : 4;

        if (new_cap < v->regex_cap ||
            new_cap > SIZE_MAX / sizeof(*v->regexes)) {
            regfree(&compiled);
            return ENOMEM;
        }

        new_regexes = realloc(v->regexes,
                              new_cap * sizeof(*v->regexes));
        if (new_regexes == NULL) {
            regfree(&compiled);
            return ENOMEM;
        }

        v->regexes = new_regexes;
        v->regex_cap = new_cap;
    }

    v->regexes[v->regex_count++] = compiled;

    return 0;
}


/**
 * @brief Initialize a verifier with the default configuration.
 *
 * The initial configuration is:
 *
 * - mode: LV_LINE_BUFFERED
 * - stream: stdout
 * - regular expression: DEFAULT_REGEX
 *
 * The command-line example program changes the stream to stdin after
 * initialization.
 *
 * @param[out] v Verifier to initialize.
 *
 * @return 0 on success, EINVAL for an invalid argument, or a regular
 *         expression/allocation error.
 */
int lv_init(LVVerifier *v)
{
    int rc;

    if (v == NULL)
        return EINVAL;

    memset(v, 0, sizeof(*v));

    v->mode = LV_LINE_BUFFERED;
    v->stream = stdout;

    rc = lv_add_regex(v, DEFAULT_REGEX);
    if (rc != 0)
        lv_free_regexes(v);

    return rc;
}


/**
 * @brief Set the input-processing mode.
 *
 * @param[in,out] v    Verifier to modify.
 * @param[in]     mode LV_LINE_BUFFERED or LV_STREAMING.
 *
 * @return 0 on success or EINVAL for an invalid argument.
 */
int lv_set_mode(LVVerifier *v, LVMode mode)
{
    if (v == NULL)
        return EINVAL;

    if (mode != LV_LINE_BUFFERED && mode != LV_STREAMING)
        return EINVAL;

    v->mode = mode;

    return 0;
}


/**
 * @brief Set the FILE stream used as input.
 *
 * Passing NULL restores stdout, preserving the original API behavior.
 * The caller retains ownership of the FILE pointer.
 *
 * @param[in,out] v      Verifier to modify.
 * @param[in]     stream Input stream, or NULL.
 *
 * @return 0 on success or EINVAL for an invalid verifier.
 */
int lv_set_stream(LVVerifier *v, FILE *stream)
{
    if (v == NULL)
        return EINVAL;

    v->stream = stream ? stream : stdout;

    return 0;
}


/**
 * @brief Replace all configured regular expressions with one expression.
 *
 * This function preserves the original lv_set_regex() behavior. Unlike the
 * command-line -r/--regex option, this function replaces the existing
 * expressions rather than adding an alternative expression.
 *
 * The expression uses POSIX extended regular-expression syntax. The caller
 * retains ownership of pattern; it is compiled internally.
 *
 * @param[in,out] v       Verifier to modify.
 * @param[in]     pattern POSIX extended regular-expression pattern.
 *
 * @return 0 on success, EINVAL for invalid arguments, ENOMEM for an
 *         allocation failure, or a regcomp() error code.
 */
int lv_set_regex(LVVerifier *v, const char *pattern)
{
    regex_t compiled;
    regex_t *new_regexes;
    int rc;

    if (v == NULL || pattern == NULL)
        return EINVAL;

    rc = regcomp(&compiled, pattern, REG_EXTENDED);
    if (rc != 0)
        return rc;

    new_regexes = malloc(sizeof(*new_regexes));
    if (new_regexes == NULL) {
        regfree(&compiled);
        return ENOMEM;
    }

    new_regexes[0] = compiled;

    lv_free_regexes(v);

    v->regexes = new_regexes;
    v->regex_count = 1;
    v->regex_cap = 1;

    return 0;
}


/**
 * @brief Test one complete line against all configured expressions.
 *
 * A line matches if any configured regular expression matches it.
 *
 * @param[in] v    Configured verifier.
 * @param[in] line NUL-terminated line without its trailing newline.
 *
 * @return 1 if the line matches, 0 if it does not match, or -1 if regex
 *         execution fails.
 */
static int lv_match(LVVerifier *v, const char *line)
{
    size_t i;

    for (i = 0; i < v->regex_count; ++i) {
        int rc;

        rc = regexec(&v->regexes[i], line, 0, NULL, 0);

        if (rc == 0)
            return 1;

        if (rc != REG_NOMATCH)
            return -1;
    }

    return 0;
}


/**
 * @brief Ensure the streaming line buffer has enough capacity.
 *
 * The buffer is made large enough for at least needed characters plus a
 * terminating NUL byte.
 *
 * @param[in,out] v      Verifier whose buffer should be enlarged.
 * @param[in]     needed Required number of characters, including space
 *                       reserved for the terminating NUL.
 *
 * @return 0 on success or ENOMEM on allocation overflow/failure.
 */
static int lv_reserve(LVVerifier *v, size_t needed)
{
    size_t new_cap;
    char *p;

    if (needed <= v->line_cap)
        return 0;

    new_cap = v->line_cap ? v->line_cap : 256;

    while (new_cap < needed) {
        if (new_cap > SIZE_MAX / 2)
            return ENOMEM;

        new_cap *= 2;
    }

    p = realloc(v->line, new_cap);
    if (p == NULL)
        return ENOMEM;

    v->line = p;
    v->line_cap = new_cap;

    return 0;
}


/**
 * @brief Verify input in streaming mode.
 *
 * Input is consumed one byte at a time, but regular-expression matching is
 * still performed one complete line at a time.
 *
 * This allows a log record to arrive in arbitrary-sized chunks, such as:
 *
 *     "09-17-"
 *     "2026:13:"
 *     "01:01: file.c..."
 *
 * Carriage returns are discarded so CRLF input is handled as well.
 *
 * @param[in,out] v Configured verifier.
 *
 * @return 1 if every line matched, 0 if at least one line failed, or -1
 *         on I/O, memory, or regular-expression failure.
 */
static int lv_verify_streaming(LVVerifier *v)
{
    int ch;
    int result = 1;

    v->line_len = 0;

    while ((ch = fgetc(v->stream)) != EOF) {
        /*
         * Ignore CR in CRLF input. Removing it here also handles Windows
         * line endings when the input stream is processed byte by byte.
         */
        if (ch == '\r')
            continue;

        if (ch == '\n') {
            int matched;

            if (lv_reserve(v, v->line_len + 1) != 0)
                return -1;

            v->line[v->line_len] = '\0';

            matched = lv_match(v, v->line);

            if (matched < 0)
                return -1;

            if (!matched)
                result = 0;

            v->line_len = 0;
            continue;
        }

        if (lv_reserve(v, v->line_len + 2) != 0)
            return -1;

        v->line[v->line_len++] = (char)ch;
        v->line[v->line_len] = '\0';
    }

    if (ferror(v->stream))
        return -1;

    /*
     * Also verify a final line that does not end with '\n'.
     */
    if (v->line_len != 0) {
        int matched;

        matched = lv_match(v, v->line);

        if (matched < 0)
            return -1;

        if (!matched)
            result = 0;
    }

    return result;
}


/**
 * @brief Verify input in line-buffered mode.
 *
 * getline() is used to avoid imposing an arbitrary maximum line length.
 * Trailing carriage-return and newline characters are removed before
 * matching.
 *
 * @param[in,out] v Configured verifier.
 *
 * @return 1 if every line matched, 0 if at least one line failed, or -1
 *         on I/O, memory, or regular-expression failure.
 */
static int lv_verify_line_buffered(LVVerifier *v)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    int result = 1;

    while ((n = getline(&line, &cap, v->stream)) != -1) {
        int matched;

        /*
         * Remove trailing CR/LF characters before matching.
         */
        while (n > 0 &&
               (line[n - 1] == '\n' || line[n - 1] == '\r')) {
            line[--n] = '\0';
        }

        matched = lv_match(v, line);

        if (matched < 0) {
            free(line);
            return -1;
        }

        if (!matched) {
            fprintf(stderr, "%s\n", line);
            result = 0;
        }
    }

    free(line);

    if (ferror(v->stream))
        return -1;

    return result;
}


/**
 * @brief Verify the configured input stream.
 *
 * @param[in,out] v Configured verifier.
 *
 * @return 1 if every input line matched, 0 if at least one line failed,
 *         or -1 on I/O, memory, or regular-expression failure.
 */
int lv_verify(LVVerifier *v)
{
    if (v == NULL ||
        v->stream == NULL ||
        v->regex_count == 0) {
        return -1;
    }

    if (v->mode == LV_STREAMING)
        return lv_verify_streaming(v);

    return lv_verify_line_buffered(v);
}


/**
 * @brief Destroy verifier resources.
 *
 * The FILE pointer supplied to lv_set_stream() is not closed because the
 * caller retains ownership of the stream.
 *
 * @param[in,out] v Verifier to destroy.
 */
void lv_destroy(LVVerifier *v)
{
    if (v == NULL)
        return;

    lv_free_regexes(v);

    free(v->line);

    v->line = NULL;
    v->line_len = 0;
    v->line_cap = 0;
}


/**
 * @brief Print command-line usage information.
 *
 * @param[in] program_name Program name to display.
 */
#ifdef LOGVERIFIER_MAIN
static void print_usage(const char *program_name)
{
    printf("Usage: %s [OPTIONS]\n", program_name);
    printf("\n");
    printf("Verify log records read from standard input.\n");
    printf("\n");
    printf("Options:\n");
    printf("  -s, --streaming          "
           "read input one byte at a time\n");
    printf("  -r, --regex REGEX        "
           "add an alternative POSIX ERE\n");
    printf("  -h, --help               "
           "display this help message\n");
}
#endif


/**
 * @brief Command-line example program.
 *
 * The default regular expression remains enabled when -r or --regex is
 * supplied. Each additional expression is treated as an alternative:
 * a line is accepted when it matches the default expression or any
 * additional expression.
 *
 * Examples:
 *
 *     ./logverifier --streaming < logfile
 *
 *     ./logverifier -s -r '^INFO:.*$' -r '^DEBUG:.*$' < logfile
 *
 * @param[in] argc Argument count.
 * @param[in] argv Argument vector.
 *
 * @return EXIT_SUCCESS if every line matched; otherwise EXIT_FAILURE.
 */
#ifdef LOGVERIFIER_MAIN
int main(int argc, char **argv)
{
    LVVerifier verifier;
    int option;
    int rc;

    static const struct option long_options[] = {
        { "streaming", no_argument,      NULL, 's' },
        { "regex",     required_argument, NULL, 'r' },
        { "help",      no_argument,      NULL, 'h' },
        { NULL,        0,                NULL,  0  }
    };

    rc = lv_init(&verifier);
    if (rc != 0) {
        fprintf(stderr, "lv_init failed: %d\n", rc);
        return EXIT_FAILURE;
    }

    while ((option = getopt_long(argc, argv, "sr:h",
                                 long_options, NULL)) != -1) {
        switch (option) {
        case 's':
            rc = lv_set_mode(&verifier, LV_STREAMING);
            if (rc != 0) {
                fprintf(stderr, "lv_set_mode failed: %d\n", rc);
                lv_destroy(&verifier);
                return EXIT_FAILURE;
            }
            break;

        case 'r':
            /*
             * Add an alternative expression. The default expression and
             * any expressions supplied by earlier -r options remain active.
             */
            rc = lv_add_regex(&verifier, optarg);
            if (rc != 0) {
                char error_message[256];

                if (rc == ENOMEM) {
                    fprintf(stderr,
                            "unable to add regex: out of memory\n");
                } else {
                    regerror(rc, NULL, error_message,
                             sizeof(error_message));

                    fprintf(stderr,
                            "invalid regex \"%s\": %s\n",
                            optarg,
                            error_message);
                }

                lv_destroy(&verifier);
                return EXIT_FAILURE;
            }
            break;

        case 'h':
            print_usage(argv[0]);
            lv_destroy(&verifier);
            return EXIT_SUCCESS;

        case '?':
        default:
            print_usage(argv[0]);
            lv_destroy(&verifier);
            return EXIT_FAILURE;
        }
    }

    if (optind != argc) {
        fprintf(stderr, "unexpected argument: %s\n", argv[optind]);
        print_usage(argv[0]);
        lv_destroy(&verifier);
        return EXIT_FAILURE;
    }

    /*
     * The public API defaults to stdout as requested. For the command-line
     * verifier, stdin is the useful input stream.
     */
    rc = lv_set_stream(&verifier, stdin);
    if (rc != 0) {
        fprintf(stderr, "lv_set_stream failed: %d\n", rc);
        lv_destroy(&verifier);
        return EXIT_FAILURE;
    }

    rc = lv_verify(&verifier);

    lv_destroy(&verifier);

    if (rc < 0) {
        perror("log verification");
        return EXIT_FAILURE;
    }

    /*
     * Exit successfully only if every input line matched at least one
     * configured regular expression.
     */
    return rc ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
