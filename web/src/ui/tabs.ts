import { el } from "../lib/dom";

export interface TabSpec
{
    id: string;
    title: string;
}

// WAI-ARIA tabs with automatic activation; the panel is owned by the caller
export class Tabs
{
    readonly list = el("div", "tabs");
    readonly panel = el("div", "tabpanel");
    private buttons = new Map<string, HTMLButtonElement>();
    private order: string[] = [];

    constructor(private onSelect: (id: string) => void)
    {
        this.list.setAttribute("role", "tablist");
        this.list.setAttribute("aria-label", "Result views");
        this.panel.setAttribute("role", "tabpanel");
        this.panel.id = "results-panel";
        this.list.addEventListener("keydown", (e) => this.key(e));
    }

    set(tabs: TabSpec[], selected: string): void
    {
        this.buttons.clear();
        this.order = tabs.map((t) => t.id);
        this.list.replaceChildren(...tabs.map((t) =>
        {
            const b = el("button", "tab", t.title);
            b.type = "button";
            b.id = `tab-${t.id}`;
            b.setAttribute("role", "tab");
            b.setAttribute("aria-controls", this.panel.id);
            b.addEventListener("click", () => this.select(t.id));
            this.buttons.set(t.id, b);
            return b;
        }));
        this.mark(selected);
    }

    select(id: string): void
    {
        this.mark(id);
        this.onSelect(id);
    }

    private mark(selected: string): void
    {
        for (const [id, b] of this.buttons)
        {
            b.setAttribute("aria-selected", String(id === selected));
            b.tabIndex = id === selected ? 0 : -1;
        }
        this.panel.setAttribute("aria-labelledby", `tab-${selected}`);
    }

    private key(e: KeyboardEvent): void
    {
        const at = this.order.findIndex((id) => this.buttons.get(id) === document.activeElement);
        if (at < 0) return;
        const last = this.order.length - 1;
        const next = e.key === "ArrowRight" ? (at + 1) % (last + 1)
            : e.key === "ArrowLeft" ? (at + last) % (last + 1)
            : e.key === "Home" ? 0
            : e.key === "End" ? last
            : -1;
        if (next < 0) return;
        e.preventDefault();
        this.buttons.get(this.order[next])!.focus();
        this.select(this.order[next]);
    }
}
