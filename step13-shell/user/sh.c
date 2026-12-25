#include "user.h"

#define MAX_LINE 128
#define MAX_ARGS 16

// Reads one command line, without the newline. Returns -1 at end of input.
static int read_line(char *line)
{
    int n = read(0, line, MAX_LINE - 1);
    if (n <= 0)
    {
        return -1;
    }
    if (line[n - 1] == '\n')
    {
        n--;
    }
    else if (n == MAX_LINE - 1)
    {
        // Too long: throw the rest away rather than run it as a command.
        while ((n = read(0, line, MAX_LINE - 1)) > 0 && line[n - 1] != '\n')
        {
        }
        dprintf(2, "sh: line too long\n");
        n = 0;
    }
    line[n] = '\0';
    return 0;
}

// Cuts the line into words, in place. "> name" sets *outfile. Returns the
// number of words in argv, or -1 if the line makes no sense.
static int parse(char *line, char **argv, char **outfile)
{
    int argc = 0;
    int redirect = 0; // the next word is the file name
    *outfile = 0;

    char *p = line;
    while (*p != '\0')
    {
        if (*p == ' ')
        {
            *p++ = '\0';
            continue;
        }
        if (*p == '>')
        {
            *p++ = '\0';
            if (redirect)
            {
                return -1;
            }
            redirect = 1;
            continue;
        }

        if (redirect)
        {
            *outfile = p;
            redirect = 0;
        }
        else if (argc < MAX_ARGS)
        {
            argv[argc++] = p;
        }
        else
        {
            return -1;
        }
        while (*p != '\0' && *p != ' ' && *p != '>')
        {
            p++;
        }
    }
    argv[argc] = 0;
    return redirect ? -1 : argc;
}

// Runs in the child: sets up the output, then becomes the program.
static void run(char **argv, const char *outfile)
{
    if (outfile != 0)
    {
        close(1);
        // open takes the lowest free descriptor, which is now 1.
        if (open(outfile, O_WRITE) != 1)
        {
            dprintf(2, "sh: cannot write %s\n", outfile);
            exit(1);
        }
    }
    exec(argv[0], argv);
    dprintf(2, "sh: %s: unknown command\n", argv[0]);
    exit(1);
}

int main(void)
{
    char line[MAX_LINE];
    char *argv[MAX_ARGS + 1];
    char *outfile;

    while (1)
    {
        printf("$ ");
        if (read_line(line) < 0)
        {
            return 0; // Ctrl-D
        }

        int argc = parse(line, argv, &outfile);
        if (argc < 0)
        {
            dprintf(2, "sh: syntax error\n");
            continue;
        }
        if (argc == 0)
        {
            continue;
        }
        if (strcmp(argv[0], "exit") == 0)
        {
            return 0; // built in: a child cannot end its parent
        }

        int pid = fork();
        if (pid == 0)
        {
            run(argv, outfile);
        }
        if (pid < 0)
        {
            dprintf(2, "sh: cannot fork\n");
            continue;
        }
        wait(0);
    }
}
