import { el } from "../lib/dom";
import type { HartLive } from "../sim/protocol";

export function hartStateText(h: Pick<HartLive, "state" | "pid">): string
{
    return h.state === "user" && h.pid !== null ? `PID ${h.pid}` : h.state;
}

interface Row
{
    state: HTMLElement;
    bar: HTMLElement;
    segs: Record<"user" | "kernel" | "idle", HTMLElement>;
}

// live per-hart board: state text and a user/kernel/idle bar per hart; stays, frozen, after the run
export class HartStrip
{
    private rows: Row[] = [];

    constructor(private root: HTMLElement) {}

    set(harts: HartLive[]): void
    {
        if (harts.length !== this.rows.length) this.build(harts.length);
        this.root.dataset.frozen = "false";
        this.root.hidden = false;
        harts.forEach((h, i) =>
        {
            const row = this.rows[i];
            row.state.textContent = hartStateText(h);
            row.state.dataset.state = h.state;
            const pct = (v: number) => (v * 100).toFixed(1);
            for (const k of ["user", "kernel", "idle"] as const) row.segs[k].style.width = `${pct(h[k])}%`;
            row.bar.setAttribute("aria-label", `${pct(h.user)}% user, ${pct(h.kernel)}% kernel, ${pct(h.idle)}% idle`);
        });
    }

    freeze(): void
    {
        this.root.dataset.frozen = "true";
    }

    clear(): void
    {
        this.rows = [];
        this.root.replaceChildren();
        this.root.hidden = true;
    }

    private build(n: number): void
    {
        const legend = el("div", "hart-legend");
        for (const k of ["user", "kernel", "idle"])
        {
            const item = el("span", "hart-key");
            item.append(el("span", `swatch hart-${k}`), k);
            legend.append(item);
        }
        this.root.replaceChildren(legend);
        this.rows = [];
        for (let i = 0; i < n; ++i)
        {
            const bar = el("div", "hart-bar");
            bar.setAttribute("role", "img");
            const segs = { user: el("span", "hart-user"), kernel: el("span", "hart-kernel"), idle: el("span", "hart-idle") };
            bar.append(segs.user, segs.kernel, segs.idle);
            const state = el("span", "hart-state");
            this.root.append(el("span", "hart-label", `Hart ${i}`), state, bar);
            this.rows.push({ state, bar, segs });
        }
    }
}
