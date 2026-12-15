import { el, svg } from "../lib/dom";
import { formatExact, formatMetric } from "../lib/format";
import { groupShares, parseResult } from "../lib/parseStats";
import { donutSegments } from "../lib/pie";
import type { View } from "./registry";

const SIZE = 200;
const MID = SIZE / 2;

function render(result: Parameters<View["render"]>[0], root: HTMLElement): void
{
    const parsed = parseResult(result);
    const procs = parsed.processes;
    const groups = groupShares(procs);
    const keyOf: string[] = [];
    for (const g of groups) for (const i of g.indices) keyOf[i] = g.key;
    const user = parsed.userInstructions;
    const colorOf = (slot: number) => (slot < 0 ? "var(--c-other)" : `var(--c${slot + 1})`);

    const wrap = el("div", "cpu");
    const chart = svg("svg", { viewBox: `0 0 ${SIZE} ${SIZE}`, class: "donut", role: "group", "aria-label": "Share of user instructions per process" });
    const segs = donutSegments(groups.map((g) => g.pct), MID, MID, 94, 64);
    const bigText = svg("text", { x: MID, y: MID + 2, class: "donut-big", "text-anchor": "middle" });
    const capText = svg("text", { x: MID, y: MID + 20, class: "donut-cap", "text-anchor": "middle" });
    const totalBig = user > 0 ? formatMetric(user) : "–";
    const setCenter = (big: string, cap: string) =>
    {
        bigText.textContent = big;
        capText.textContent = cap;
    };

    const marked: Element[] = [];
    const highlight = (key: string | null) =>
    {
        for (const node of marked)
        {
            const k = (node as HTMLElement | SVGElement).dataset.key;
            node.classList.toggle("on", key !== null && k === key);
            node.classList.toggle("dim", key !== null && k !== key);
        }
        const g = groups.find((x) => x.key === key);
        if (g) setCenter(`${g.pct}%`, g.label);
        else setCenter(totalBig, "user instructions");
    };
    const wire = (node: Element, key: string) =>
    {
        (node as HTMLElement).dataset.key = key;
        marked.push(node);
        node.addEventListener("pointerenter", () => highlight(key));
        node.addEventListener("pointerleave", () => highlight(null));
        node.addEventListener("focus", () => highlight(key));
        node.addEventListener("blur", () => highlight(null));
    };

    groups.forEach((g, i) =>
    {
        if (!segs[i].path) return;
        const path = svg("path", {
            d: segs[i].path,
            class: "slice",
            fill: colorOf(g.slot),
            "fill-rule": "evenodd",
            tabindex: 0,
            "aria-label": `${g.label}, ${g.pct}% of user instructions`,
        });
        if (groups.length > 1) path.setAttribute("stroke-width", "2");
        const tip = svg("title");
        tip.textContent = `${g.label}: ${g.pct}%`;
        path.append(tip);
        wire(path, g.key);
        chart.append(path);
    });
    chart.append(bigText, capText);
    setCenter(totalBig, "user instructions");

    const table = el("table", "legend");
    const head = el("tr");
    for (const [text, cls] of [["", "sw"], ["PID", "num"], ["Process", ""], ["Share", "num"], ["≈ Instr", "num"]])
    {
        const th = el("th", cls, text);
        th.scope = "col";
        if (!text) th.setAttribute("aria-label", "Colour");
        head.append(th);
    }
    table.createTHead().append(head);
    const body = table.createTBody();
    procs.forEach((p, i) =>
    {
        const group = groups.find((g) => g.key === keyOf[i])!;
        const row = el("tr");
        row.tabIndex = 0;
        const sw = el("td", "sw");
        const dot = el("span", `swatch${group.slot < 0 ? " other" : ""}`);
        dot.style.background = group.slot < 0 ? "" : colorOf(group.slot);
        sw.append(dot);
        const approx = Math.round((p.pct / 100) * user);
        const instr = el("td", "num", user > 0 ? formatMetric(approx) : "–");
        if (user > 0) instr.title = `≈ ${formatExact(approx)} instructions`;
        const name = el("td", "name", p.short);
        name.title = p.name;
        row.append(sw, el("td", "num", String(p.pid)), name, el("td", "num", `${p.pct.toFixed(2)}%`), instr);
        wire(row, group.key);
        body.append(row);
    });

    const note = el("p", "note", "Instruction counts are share × user instructions, so approximate.");
    if (groups.some((g) => g.slot < 0)) note.append(" Hatched rows are under 2% and drawn together as “other”.");
    const side = el("div", "legend-wrap");
    side.append(table, note);
    wrap.append(chart, side);
    root.append(wrap);
}

export const cpuShare: View = {
    id: "cpu",
    title: "CPU share",
    isAvailable: (r) => parseResult(r).processes.length > 0,
    render,
};
