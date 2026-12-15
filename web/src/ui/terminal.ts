import { FitAddon } from "@xterm/addon-fit";
import { Terminal } from "@xterm/xterm";
import "@xterm/xterm/css/xterm.css";

const THEME = {
    background: "#080d19",
    foreground: "#d6deeb",
    cursor: "#2dd4bf",
    cursorAccent: "#080d19",
    selectionBackground: "#2dd4bf33",
    black: "#1b2338",
    red: "#f87171",
    green: "#4ade80",
    yellow: "#fbbf24",
    blue: "#60a5fa",
    magenta: "#c084fc",
    cyan: "#2dd4bf",
    white: "#d6deeb",
    brightBlack: "#5b6784",
    brightRed: "#fca5a5",
    brightGreen: "#86efac",
    brightYellow: "#fde047",
    brightBlue: "#93c5fd",
    brightMagenta: "#d8b4fe",
    brightCyan: "#5eead4",
    brightWhite: "#f8fafc",
};

export class Term
{
    private term = new Terminal({
        convertEol: true,
        cursorBlink: true,
        scrollback: 5000,
        fontSize: 13,
        lineHeight: 1.25,
        fontFamily: 'ui-monospace, "SF Mono", "JetBrains Mono", Menlo, Consolas, "Liberation Mono", monospace',
        theme: THEME,
    });
    private fit = new FitAddon();

    constructor(host: HTMLElement)
    {
        this.term.loadAddon(this.fit);
        this.term.open(host);
        new ResizeObserver(() => this.fit.fit()).observe(host);
        this.fit.fit();
    }

    onData(handler: (data: string) => void): void
    {
        this.term.onData(handler);
    }

    write(data: string | Uint8Array, done?: () => void): void
    {
        this.term.write(data, done);
    }

    // one dim line, starting on a fresh row
    summary(text: string): void
    {
        const fresh = this.term.buffer.active.cursorX === 0 ? "" : "\r\n";
        this.term.write(`${fresh}\x1b[2m— ${text}\x1b[0m\r\n`);
    }

    error(text: string): void
    {
        this.term.write(`\r\n\x1b[31m${text}\x1b[0m\r\n`);
    }

    reset(): void
    {
        this.term.reset();
    }

    focus(): void
    {
        this.term.focus();
    }
}
