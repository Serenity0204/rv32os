import { el } from "../lib/dom";
import { formatExact, formatMetric } from "../lib/format";
import { averageBusy, hartRows } from "../lib/harts";
import type { View } from "./registry";

const COLUMNS = ["Hart", "Instructions", "User", "Kernel", "User %", "Kernel %", "Busy %"];

function render(result: Parameters<View["render"]>[0], root: HTMLElement): void
{
    const rows = hartRows(result);
    const busy = averageBusy(result);
    const columns = busy === null ? COLUMNS.slice(0, -1) : COLUMNS;
    const wrap = el("div", "legend-wrap");
    if (busy !== null) wrap.append(el("p", "harts-summary", `Average busy harts: ${busy.toFixed(1)} / ${rows.length}`));
    const table = el("table", "legend");
    const head = el("tr");
    columns.forEach((c, i) => head.append(el("th", i > 0 ? "num" : "", c)));
    const thead = el("thead");
    thead.append(head);
    table.append(thead);
    const body = el("tbody");
    for (const r of rows)
    {
        const tr = el("tr");
        const cells: [string, string, number?][] = [
            [`Hart ${r.hart}`, ""],
            [formatMetric(r.instret), "num", r.instret],
            [formatMetric(r.user), "num", r.user],
            [formatMetric(r.kernel), "num", r.kernel],
            [`${r.userPct.toFixed(1)}%`, "num"],
            [`${r.kernelPct.toFixed(1)}%`, "num"],
        ];
        if (r.busyPct !== null) cells.push([`${r.busyPct.toFixed(1)}%`, "num"]);
        for (const [text, cls, exact] of cells)
        {
            const td = el("td", cls, text);
            if (exact !== undefined) td.title = formatExact(exact);
            tr.append(td);
        }
        body.append(tr);
    }
    table.append(body);
    wrap.append(table);
    root.append(wrap);
}

export const harts: View = {
    id: "harts",
    title: "Harts",
    isAvailable: (r) => (r.harts?.length ?? 0) > 1,
    render,
};
