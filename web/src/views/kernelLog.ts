import { el } from "../lib/dom";
import { parseResult, type LogEntry } from "../lib/parseStats";
import type { View } from "./registry";

const ROW = 20;
const OVERSCAN = 12;

// counts per source tag, in first-seen order
export function countSources(log: LogEntry[]): Map<string, number>
{
    const counts = new Map<string, number>();
    for (const e of log) counts.set(e.source, (counts.get(e.source) ?? 0) + 1);
    return counts;
}

export function filterLog(log: LogEntry[], enabled: Set<string>, query: string): LogEntry[]
{
    const q = query.trim().toLowerCase();
    return log.filter((e) => enabled.has(e.source) && (q === "" || e.raw.toLowerCase().includes(q)));
}

function emptyState(text: string): HTMLElement
{
    return el("div", "view-empty", text);
}

function render(result: Parameters<View["render"]>[0], root: HTMLElement): void
{
    const log = parseResult(result).log;
    if (log.length === 0)
    {
        root.append(emptyState(result.logs
            ? "The kernel produced no log lines."
            : "Kernel logs were off for this run — enable them and run again"));
        return;
    }

    const counts = countSources(log);
    const enabled = new Set(counts.keys());
    let query = "";
    let shown: LogEntry[] = log;

    const chips = el("div", "chips");
    chips.setAttribute("role", "group");
    chips.setAttribute("aria-label", "Filter by source");
    for (const [source, count] of counts)
    {
        const chip = el("button", "chip-filter");
        chip.type = "button";
        chip.setAttribute("aria-pressed", "true");
        chip.append(source, el("span", "chip-count", String(count)));
        chip.addEventListener("click", () =>
        {
            const on = !enabled.has(source);
            if (on) enabled.add(source);
            else enabled.delete(source);
            chip.setAttribute("aria-pressed", String(on));
            refresh();
        });
        chips.append(chip);
    }
    const search = el("input", "search");
    search.type = "search";
    search.placeholder = "Search log";
    search.autocomplete = "off";
    search.setAttribute("aria-label", "Search kernel log");
    let debounce = 0;
    search.addEventListener("input", () =>
    {
        clearTimeout(debounce);
        debounce = window.setTimeout(() =>
        {
            query = search.value;
            refresh();
        }, 120);
    });
    const tools = el("div", "log-tools");
    const meta = el("span", "note");
    meta.setAttribute("aria-live", "polite");
    tools.append(search, meta);

    // fixed-height rows, only the visible window is in the DOM
    const scroll = el("div", "log-scroll");
    scroll.tabIndex = 0;
    scroll.setAttribute("role", "region");
    scroll.setAttribute("aria-label", "Kernel log lines");
    const spacer = el("div", "log-spacer");
    const rows = el("div", "log-rows");
    spacer.append(rows);
    scroll.append(spacer);
    const none = emptyState("No lines match the filter.");

    const draw = () =>
    {
        const height = scroll.clientHeight || 360;
        const first = Math.max(0, Math.floor(scroll.scrollTop / ROW) - OVERSCAN);
        const last = Math.min(shown.length, Math.ceil((scroll.scrollTop + height) / ROW) + OVERSCAN);
        rows.style.transform = `translateY(${first * ROW}px)`;
        const frag = document.createDocumentFragment();
        for (let i = first; i < last; ++i)
        {
            const e = shown[i];
            const cut = e.raw.indexOf("]") + 1;
            const row = el("div", `log-row ${e.level}`);
            if (cut > 0 && e.source !== "OTHER") row.append(el("span", "log-tag", e.raw.slice(0, cut)), e.raw.slice(cut));
            else row.append(e.raw);
            frag.append(row);
        }
        rows.replaceChildren(frag);
    };
    let pending = 0;
    scroll.addEventListener("scroll", () =>
    {
        if (pending) return;
        pending = requestAnimationFrame(() =>
        {
            pending = 0;
            draw();
        });
    });

    const refresh = () =>
    {
        shown = filterLog(log, enabled, query);
        spacer.style.height = `${shown.length * ROW}px`;
        scroll.scrollTop = 0;
        none.hidden = shown.length > 0;
        meta.textContent = `${shown.length.toLocaleString("en-US")} of ${log.length.toLocaleString("en-US")} lines`;
        draw();
    };

    root.append(chips, tools, scroll, none);
    refresh();
}

export const kernelLog: View = {
    id: "log",
    title: "Kernel log",
    isAvailable: () => true,
    render,
};
