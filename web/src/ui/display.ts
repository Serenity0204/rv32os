import { guestKey } from "./keymap";

// framebuffer canvas; forwards keys to the guest while focused
export class Display
{
    private ctx: CanvasRenderingContext2D;
    private held = new Set<number>();

    constructor(private card: HTMLElement, private canvas: HTMLCanvasElement, private onKey: (code: number, pressed: boolean) => void)
    {
        const ctx = canvas.getContext("2d");
        if (!ctx) throw new Error("no 2d canvas");
        this.ctx = ctx;
        canvas.addEventListener("click", () => canvas.focus());
        canvas.addEventListener("keydown", (e) => this.key(e, true));
        canvas.addEventListener("keyup", (e) => this.key(e, false));
        canvas.addEventListener("blur", () => this.releaseAll());
    }

    draw(width: number, height: number, pixels: ArrayBuffer): void
    {
        if (this.canvas.width !== width || this.canvas.height !== height)
        {
            this.canvas.width = width;
            this.canvas.height = height;
        }
        this.ctx.putImageData(new ImageData(new Uint8ClampedArray(pixels), width, height), 0, 0);
        this.card.hidden = false;
    }

    clear(): void
    {
        this.releaseAll();
        this.ctx.clearRect(0, 0, this.canvas.width, this.canvas.height);
        this.card.hidden = true;
    }

    private key(e: KeyboardEvent, pressed: boolean): void
    {
        const code = guestKey(e);
        if (code === 0) return;
        e.preventDefault();
        e.stopPropagation();
        if (e.repeat) return;
        if (pressed) this.held.add(code);
        else this.held.delete(code);
        this.onKey(code, pressed);
    }

    private releaseAll(): void
    {
        for (const code of this.held) this.onKey(code, false);
        this.held.clear();
    }
}
