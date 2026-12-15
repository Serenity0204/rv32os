import { el } from "../lib/dom";
import { formatExact, formatMetric } from "../lib/format";
import { findMetric, parseResult, type Metric, type Parsed } from "../lib/parseStats";
import type { View } from "./registry";

const HERO = ["Total Instructions", "User Instructions", "Kernel Instructions"];
// shown by the split bar instead of a tile
const SKIP = new Set(["Kernel Share"]);

export interface Tiles
{
    hero: Metric[];
    rest: Metric[];
    // instruction split, when the machine summary is present
    split: { user: number; kernel: number } | null;
}

export function collectTiles(parsed: Parsed): Tiles
{
    const all = new Map<string, Metric>();
    for (const m of [...parsed.summary, ...parsed.machine]) all.set(m.label, m);
    const hero = HERO.filter((l) => all.has(l)).map((l) => all.get(l)!);
    const rest = [...all.values()].filter((m) => !HERO.includes(m.label) && !SKIP.has(m.label));
    const total = findMetric(parsed.machine, "Total Instructions");
    const kernel = findMetric(parsed.machine, "Kernel Instructions");
    const split = total !== undefined && kernel !== undefined && total > 0 ? { user: total - kernel, kernel } : null;
    return { hero, rest, split };
}

function tile(m: Metric, big = false): HTMLElement
{
    const t = el("div", big ? "tile big" : "tile");
    const value = el("div", "tile-value", formatMetric(m.value, m.unit));
    value.title = formatExact(m.value, m.unit);
    t.append(el("div", "tile-label", m.label), value);
    return t;
}

function splitBar(split: NonNullable<Tiles["split"]>): HTMLElement
{
    const total = split.user + split.kernel;
    const box = el("div", "split");
    const bar = el("div", "split-bar");
    bar.setAttribute("role", "img");
    const pct = (v: number) => ((v / total) * 100).toFixed(1);
    bar.setAttribute("aria-label", `${pct(split.user)}% user, ${pct(split.kernel)}% kernel`);
    const legend = el("div", "split-legend");
    for (const [name, v, cls] of [["User", split.user, "user"], ["Kernel", split.kernel, "kernel"]] as const)
    {
        const seg = el("div", `split-seg ${cls}`);
        seg.style.flexGrow = String(v);
        seg.title = `${name}: ${formatExact(v)} instructions`;
        bar.append(seg);
        const item = el("span", "split-item");
        item.append(el("span", `swatch ${cls}`), `${name} ${pct(v)}% · ${formatMetric(v)}`);
        legend.append(item);
    }
    box.append(bar, legend);
    return box;
}

function render(result: Parameters<View["render"]>[0], root: HTMLElement): void
{
    const { hero, rest, split } = collectTiles(parseResult(result));
    const wrap = el("div", "stats");
    if (hero.length > 0)
    {
        const row = el("div", "tiles hero");
        for (const m of hero) row.append(tile(m, true));
        wrap.append(row);
    }
    if (split) wrap.append(splitBar(split));
    const grid = el("div", "tiles");
    for (const m of rest) grid.append(tile(m));
    wrap.append(grid);
    root.append(wrap);
}

export const machineStats: View = {
    id: "machine",
    title: "Machine stats",
    isAvailable(r)
    {
        const p = parseResult(r);
        return p.summary.length + p.machine.length > 0;
    },
    render,
};
