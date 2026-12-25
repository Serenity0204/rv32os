#include "kernel.h"

// The console input: what was typed and not yet read.
#define CONSOLE_BUF 256
#define CTRL_D 4 // ends the input

static char buf[CONSOLE_BUF];
// Positions only grow; the place in buf is position % CONSOLE_BUF.
// read_pos .. line_pos: finished lines. line_pos .. edit_pos: being typed.
static uint32_t read_pos, line_pos, edit_pos;

// Called by the UART interrupt for every character.
void console_input(char c)
{
    if (c == '\r')
    {
        c = '\n'; // the Enter key of a terminal
    }
    if (c == 0x7f || c == '\b') // Backspace
    {
        if (edit_pos != line_pos)
        {
            edit_pos--;
            uart_puts("\b \b"); // erase it on the screen
        }
        return;
    }

    int ends_line = c == '\n' || c == CTRL_D;
    // The last free place is only for the end of a line. Without that, a full
    // buffer with no line in it could never be read.
    uint32_t limit = ends_line ? CONSOLE_BUF : CONSOLE_BUF - 1;
    if (edit_pos - read_pos >= limit)
    {
        return; // full: the character is dropped
    }

    buf[edit_pos++ % CONSOLE_BUF] = c;
    if (c != CTRL_D)
    {
        uart_putc(c); // echo
    }
    if (ends_line)
    {
        line_pos = edit_pos;
        wakeup(&line_pos);
    }
}

// Waits for a line and copies up to n bytes of it to user memory. What does not
// fit stays for the next read.
int console_read(uint32_t *pagetable, uint32_t dst, uint32_t n)
{
    if (n == 0)
    {
        return 0;
    }
    while (read_pos == line_pos)
    {
        sleep(&line_pos);
    }

    uint32_t done = 0;
    while (done < n && read_pos != line_pos)
    {
        char c = buf[read_pos % CONSOLE_BUF];
        if (c == CTRL_D)
        {
            if (done == 0)
            {
                read_pos++; // this read returns 0: end of input
            }
            break;
        }
        if (copy_to_user(pagetable, dst + done, &c, 1) < 0)
        {
            return -1;
        }
        read_pos++;
        done++;
        if (c == '\n')
        {
            break;
        }
    }
    return done;
}
