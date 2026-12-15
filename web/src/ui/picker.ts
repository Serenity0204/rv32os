import { el } from "../lib/dom";
import { formatBytes } from "../lib/format";
import type { Program } from "../sim/programs";

export class Picker
{
    private programs: Program[] = [];

    constructor(private host: HTMLElement, private search: HTMLInputElement, private onPick: (name: string) => void)
    {
        search.addEventListener("input", () => this.render());
    }

    setPrograms(programs: Program[]): void
    {
        this.programs = programs;
        this.render();
    }

    fail(message: string): void
    {
        this.host.replaceChildren(el("p", "empty", message));
    }

    private render(): void
    {
        const query = this.search.value.trim().toLowerCase();
        const shown = this.programs.filter((p) => `${p.name} ${p.description}`.toLowerCase().includes(query));
        if (shown.length === 0)
        {
            this.host.replaceChildren(el("p", "empty", query ? `No program matches "${this.search.value.trim()}".` : "No programs found."));
            return;
        }
        this.host.replaceChildren(...shown.map((p) => this.card(p)));
    }

    private card(p: Program): HTMLElement
    {
        const card = el("button", "program");
        card.type = "button";
        card.title = `Add ${p.name} to the run queue`;
        const head = el("span", "program-head");
        head.append(el("span", "program-name", p.name), el("span", "program-size", formatBytes(p.size)));
        const badges = el("span", "badges");
        if (p.interactive) badges.append(el("span", "badge badge-accent", "interactive"));
        for (const child of p.spawns) badges.append(el("span", "badge", `spawns ${child}`));
        card.append(head, el("span", "program-desc", p.description || "No description."));
        if (badges.childElementCount > 0) card.append(badges);
        card.addEventListener("click", () => this.onPick(p.name));
        return card;
    }
}
