// cooked-mode line editing; the guest never echoes, so it all happens here
export interface LineEffects
{
    // text for the terminal
    echo: string;
    // chunks for the guest stdin, one per line
    send: string[];
    eof: boolean;
    interrupt: boolean;
}

const ESC = "\x1b";

export class LineDiscipline
{
    private line: string[] = [];
    private locked = false;

    get isLocked(): boolean
    {
        return this.locked;
    }

    reset(): void
    {
        this.line = [];
        this.locked = false;
    }

    feed(data: string): LineEffects
    {
        const fx: LineEffects = { echo: "", send: [], eof: false, interrupt: false };
        const chars = Array.from(data);
        for (let i = 0; i < chars.length; ++i)
        {
            const ch = chars[i];
            if (ch === ESC)
            {
                i = skipEscape(chars, i);
                continue;
            }
            if (ch === "\x03")
            {
                fx.interrupt = true;
                if (!this.locked) fx.echo += "^C";
                this.line = [];
                continue;
            }
            if (this.locked) continue;

            if (ch === "\r" || ch === "\n")
            {
                if (ch === "\r" && chars[i + 1] === "\n") ++i;
                fx.echo += "\r\n";
                fx.send.push(this.line.join("") + "\n");
                this.line = [];
            }
            else if (ch === "\x7f" || ch === "\b")
            {
                if (this.line.pop() !== undefined) fx.echo += "\b \b";
            }
            else if (ch === "\x15")
            {
                fx.echo += "\b \b".repeat(this.line.length);
                this.line = [];
            }
            else if (ch === "\x04")
            {
                if (this.line.length === 0)
                {
                    fx.eof = true;
                    this.locked = true;
                }
                else
                {
                    fx.send.push(this.line.join(""));
                    this.line = [];
                }
            }
            else if (ch >= " ")
            {
                this.line.push(ch);
                fx.echo += ch;
            }
        }
        return fx;
    }
}

// returns the index of the last character of the sequence starting at chars[start]
function skipEscape(chars: string[], start: number): number
{
    let i = start + 1;
    if (chars[i] === "[" || chars[i] === "O")
    {
        ++i;
        while (i < chars.length && !/[@-~]/.test(chars[i])) ++i;
        return i;
    }
    return start;
}
