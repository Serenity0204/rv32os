import { el } from "../lib/dom";
import { formatCount, formatSeconds } from "../lib/format";
import { shortName } from "../lib/parseStats";
import type { RunResult } from "../sim/protocol";
import { views, type View } from "../views/registry";
import { Tabs } from "./tabs";

export function programList(paths: string[]): string
{
    const names = paths.map(shortName);
    return names.length > 3 ? `${names.slice(0, 3).join(", ")} +${names.length - 3}` : names.join(", ");
}

export function statusLine(r: RunResult): { text: string; tone: "ok" | "warn" | "bad" }
{
    if (r.status === "stopped") return { text: "stopped", tone: "warn" };
    if (r.status === "error") return { text: `error: ${r.error || "machine fault"}`, tone: "bad" };
    return { text: `exit ${r.exitCode}`, tone: "ok" };
}

export class Results
{
    private empty: HTMLElement;
    private running = el("div", "results-running");
    private content = el("div", "results-content");
    private runLine = el("div", "run-line");
    private banner = el("div", "panic-banner");
    private note = el("p", "note results-note");
    private tabs = new Tabs((id) => this.show(id));
    private head: HTMLElement;
    private busy = el("span", "busy", "running…");
    private result: RunResult | null = null;
    private available: View[] = [];
    private selected = "";

    constructor(private root: HTMLElement)
    {
        this.empty = root.querySelector(".results-empty") as HTMLElement;
        this.head = root.querySelector(".card-head") as HTMLElement;
        this.busy.hidden = true;
        this.head.append(this.busy);
        this.running.append(el("p", "", "Running…"), el("div", "skeleton"), el("div", "skeleton short"));
        this.banner.setAttribute("role", "alert");
        this.content.append(this.runLine, this.banner, this.note, this.tabs.list, this.tabs.panel);
        root.append(this.running, this.content);
        this.set("idle", false);
    }

    clear(): void
    {
        this.result = null;
        this.set("idle", false);
    }

    // the previous result stays, greyed out, until the new one arrives
    setRunning(): void
    {
        this.set("running", this.result !== null);
    }

    abort(): void
    {
        this.set(this.result ? "done" : "idle", this.result !== null);
    }

    setResult(r: RunResult): void
    {
        this.result = r;
        this.available = views.filter((v) => v.isAvailable(r));
        if (!this.available.some((v) => v.id === this.selected)) this.selected = this.available[0]?.id ?? "";

        const status = statusLine(r);
        const mips = r.simMs > 0 ? r.instret / r.simMs / 1000 : 0;
        this.runLine.replaceChildren();
        const parts: [string, string][] = [
            [programList(r.programs) || "no programs", "programs"],
            [status.text, `status ${status.tone}`],
            [`${formatCount(r.instret)} instr`, ""],
            [formatSeconds(r.simMs), ""],
            [`${mips.toFixed(1)} MIPS`, ""],
        ];
        for (const [text, cls] of parts) this.runLine.append(el("span", `run-part ${cls}`, text));

        const panic = r.panic.trim();
        this.banner.hidden = panic === "";
        this.banner.replaceChildren();
        if (panic)
        {
            this.banner.append(el("strong", "", "Kernel panic"), el("pre", "", panic));
        }
        const hasStats = r.processStats.trim() !== "" || r.summary.trim() !== "";
        this.note.hidden = hasStats;
        this.note.textContent = hasStats ? "" : "The kernel did not report statistics; the run ended before it printed them. Counters below come from the machine.";

        this.tabs.set(this.available.map((v) => ({ id: v.id, title: v.title })), this.selected);
        this.show(this.selected);
        this.set("done", true);
    }

    private show(id: string): void
    {
        this.selected = id;
        const view = this.available.find((v) => v.id === id);
        const panel = this.tabs.panel;
        panel.replaceChildren();
        if (!view || !this.result) return;
        try
        {
            view.render(this.result, panel);
        }
        catch (e)
        {
            panel.replaceChildren(el("div", "view-empty", `Could not render this view: ${e instanceof Error ? e.message : e}`));
        }
    }

    private set(state: "idle" | "running" | "done", hasContent: boolean): void
    {
        this.root.dataset.state = state;
        this.empty.hidden = state !== "idle";
        this.running.hidden = !(state === "running" && !hasContent);
        this.content.hidden = !hasContent;
        this.content.toggleAttribute("inert", state === "running");
        this.content.classList.toggle("stale", state === "running");
        this.busy.hidden = !(state === "running" && hasContent);
    }
}
