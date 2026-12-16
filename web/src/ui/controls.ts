import { el } from "../lib/dom";
import type { UiState } from "../sim/protocol";

export const MAX_QUEUE = 8;

export interface ControlsEvents
{
    run(names: string[], logs: boolean, cores: number): void;
    stop(): void;
    reset(): void;
}

const LIVE: UiState[] = ["booting", "running", "waiting"];

export class Controls
{
    private queue: string[] = [];
    private state: UiState = "loading";
    private dead = false;

    constructor(
        private chips: HTMLElement,
        private count: HTMLElement,
        private logs: HTMLInputElement,
        private cores: HTMLElement,
        private runButton: HTMLButtonElement,
        private stopButton: HTMLButtonElement,
        private resetButton: HTMLButtonElement,
        private events: ControlsEvents,
    )
    {
        runButton.addEventListener("click", () => this.run());
        stopButton.addEventListener("click", () => events.stop());
        resetButton.addEventListener("click", () => events.reset());
        this.render();
    }

    add(name: string): void
    {
        if (this.queue.length >= MAX_QUEUE) return;
        this.queue.push(name);
        this.render();
    }

    run(): void
    {
        if (this.runButton.disabled) return;
        this.events.run([...this.queue], this.logs.checked, this.selectedCores());
    }

    selectedCores(): number
    {
        const picked = this.cores.querySelector<HTMLInputElement>("input:checked");
        return picked ? Number(picked.value) : 4;
    }

    setState(state: UiState): void
    {
        this.state = state;
        this.render();
    }

    // the worker cannot run anything any more; only a page reload helps
    setDead(): void
    {
        this.dead = true;
        this.render();
    }

    private render(): void
    {
        const live = LIVE.includes(this.state);
        this.runButton.disabled = this.dead || live || this.state === "loading" || this.queue.length === 0;
        this.stopButton.disabled = this.dead || !live;
        this.resetButton.disabled = this.dead || this.state === "loading";
        this.logs.disabled = live;
        this.cores.querySelectorAll("input").forEach((r) => r.disabled = live);
        this.count.textContent = `${this.queue.length}/${MAX_QUEUE}`;
        this.count.classList.toggle("full", this.queue.length >= MAX_QUEUE);

        if (this.queue.length === 0)
        {
            this.chips.replaceChildren(el("p", "empty", "Click a program to queue it."));
            return;
        }
        this.chips.replaceChildren(...this.queue.map((name, i) => this.chip(name, i)));
    }

    private chip(name: string, index: number): HTMLElement
    {
        const chip = el("span", "chip");
        const remove = el("button", "chip-remove", "×");
        remove.type = "button";
        remove.setAttribute("aria-label", `Remove ${name} (position ${index + 1})`);
        remove.addEventListener("click", () =>
        {
            this.queue.splice(index, 1);
            this.render();
        });
        chip.append(el("span", "chip-index", String(index + 1)), el("span", "", name), remove);
        return chip;
    }
}
