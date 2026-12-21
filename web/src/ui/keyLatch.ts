import { KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP } from "./keymap";

// Doom drains key events once per tic: a touch release waits for drawn frames so a quick tap is not lost
export const RELEASE_FRAMES = 2;
export const RELEASE_TIMEOUT_MS = 500;

interface HeldKey
{
    frames: number;
    timer?: ReturnType<typeof setTimeout>; // set while a release is pending
}

export class KeyLatch
{
    private held = new Map<number, HeldKey>();

    constructor(private onKey: (code: number, pressed: boolean) => void) {}

    press(code: number): void
    {
        const key = this.held.get(code);
        if (key)
        {
            if (key.timer === undefined) return;
            this.up(code);
        }
        this.held.set(code, { frames: 0 });
        this.onKey(code, true);
    }

    release(code: number): void
    {
        const key = this.held.get(code);
        if (!key || key.timer !== undefined) return;
        if (key.frames >= RELEASE_FRAMES) this.up(code);
        else key.timer = setTimeout(() => this.up(code), RELEASE_TIMEOUT_MS);
    }

    frame(): void
    {
        for (const [code, key] of this.held)
        {
            key.frames++;
            if (key.timer !== undefined && key.frames >= RELEASE_FRAMES) this.up(code);
        }
    }

    releaseAll(): void
    {
        for (const code of this.held.keys()) this.up(code);
    }

    private up(code: number): void
    {
        clearTimeout(this.held.get(code)?.timer);
        this.held.delete(code);
        this.onKey(code, false);
    }
}

const DEAD_ZONE = 0.25;

// clockwise from right, as +y is down
const SECTORS: number[][] = [
    [KEY_RIGHT],
    [KEY_DOWN, KEY_RIGHT],
    [KEY_DOWN],
    [KEY_DOWN, KEY_LEFT],
    [KEY_LEFT],
    [KEY_UP, KEY_LEFT],
    [KEY_UP],
    [KEY_UP, KEY_RIGHT],
];

// arrow keys held for a touch offset from the d-pad centre
export function padKeys(dx: number, dy: number, radius: number): number[]
{
    if (Math.hypot(dx, dy) < DEAD_ZONE * radius) return [];
    const sector = Math.round(Math.atan2(dy, dx) / (Math.PI / 4));
    return [...SECTORS[(sector + 8) % 8]];
}
