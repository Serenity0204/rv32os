import { KeyLatch, padKeys } from "./keyLatch";
import { KEY_ALT, KEY_CTRL, KEY_DOWN, KEY_ENTER, KEY_ESCAPE, KEY_LEFT, KEY_RIGHT, KEY_SHIFT, KEY_UP } from "./keymap";

// data-key values in the markup; any other value is the character it types
const NAMED: Record<string, number> = {
    fire: KEY_CTRL,
    use: " ".charCodeAt(0),
    strafe: KEY_ALT,
    run: KEY_SHIFT,
    esc: KEY_ESCAPE,
    enter: KEY_ENTER,
};

const DIRECTIONS: Record<string, number> = { up: KEY_UP, down: KEY_DOWN, left: KEY_LEFT, right: KEY_RIGHT };

// on-screen controls for touch devices
export class TouchPad
{
    private latch: KeyLatch;
    private resets: (() => void)[] = [];

    constructor(root: HTMLElement, onKey: (code: number, pressed: boolean) => void)
    {
        this.latch = new KeyLatch(onKey);
        root.addEventListener("contextmenu", (e) => e.preventDefault());
        this.dpad(root.querySelector<HTMLElement>(".touch-dpad")!);
        for (const button of Array.from(root.querySelectorAll<HTMLElement>("button[data-key]")))
        {
            const name = button.dataset.key!;
            const code = NAMED[name] ?? name.charCodeAt(0);
            if (name === "run") this.toggle(button, code);
            else this.button(button, code);
        }
        document.addEventListener("visibilitychange", () =>
        {
            if (document.visibilityState === "hidden") this.clear();
        });
    }

    frame(): void
    {
        this.latch.frame();
    }

    clear(): void
    {
        this.latch.releaseAll();
        for (const reset of this.resets) reset();
    }

    private dpad(pad: HTMLElement): void
    {
        let held: number[] = [];
        const arrows = Array.from(pad.querySelectorAll<HTMLElement>("[data-dir]"));
        const set = (next: number[]) =>
        {
            for (const code of held) if (!next.includes(code)) this.latch.release(code);
            for (const code of next) if (!held.includes(code)) this.latch.press(code);
            held = next;
            for (const arrow of arrows) arrow.classList.toggle("on", held.includes(DIRECTIONS[arrow.dataset.dir!]));
        };
        const steer = (e: PointerEvent) =>
        {
            const box = pad.getBoundingClientRect();
            set(padKeys(e.clientX - box.left - box.width / 2, e.clientY - box.top - box.height / 2, box.width / 2));
        };
        this.track(pad, steer, steer, () => set([]));
    }

    private button(node: HTMLElement, code: number): void
    {
        this.track(
            node,
            () =>
            {
                node.classList.add("on");
                this.latch.press(code);
            },
            undefined,
            () =>
            {
                node.classList.remove("on");
                this.latch.release(code);
            },
        );
    }

    private toggle(node: HTMLElement, code: number): void
    {
        const set = (on: boolean) => node.setAttribute("aria-pressed", String(on));
        this.track(node, () =>
        {
            const on = node.getAttribute("aria-pressed") !== "true";
            set(on);
            if (on) this.latch.press(code);
            else this.latch.release(code);
        });
        this.resets.push(() => set(false));
    }

    // follows one pointer per control
    private track(node: HTMLElement, down: (e: PointerEvent) => void, move?: (e: PointerEvent) => void, up?: () => void): void
    {
        let pointer: number | null = null;
        node.addEventListener("pointerdown", (e) =>
        {
            e.preventDefault();
            if (pointer !== null || e.button !== 0) return;
            pointer = e.pointerId;
            node.setPointerCapture(pointer);
            down(e);
        });
        node.addEventListener("pointermove", (e) =>
        {
            if (e.pointerId === pointer) move?.(e);
        });
        const end = (e: PointerEvent) =>
        {
            if (e.pointerId !== pointer) return;
            pointer = null;
            up?.();
        };
        node.addEventListener("pointerup", end);
        node.addEventListener("pointercancel", end);
        node.addEventListener("lostpointercapture", end);
        this.resets.push(() =>
        {
            pointer = null;
            up?.();
        });
    }
}
