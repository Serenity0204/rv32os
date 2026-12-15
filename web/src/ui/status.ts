import { formatCount } from "../lib/format";
import type { UiState } from "../sim/protocol";

export interface StatusDetail
{
    instret?: number;
    mips?: number;
    exitCode?: number;
}

export function statusText(state: UiState, d: StatusDetail = {}): string
{
    switch (state)
    {
        case "loading": return "Loading";
        case "ready": return "Ready";
        case "booting": return "Booting";
        case "running": return `Running · ${(d.mips ?? 0).toFixed(1)} MIPS · ${formatCount(d.instret ?? 0)} instr`;
        case "waiting": return "Waiting for input";
        case "exited": return `Exited (${d.exitCode ?? 0})`;
        case "stopped": return "Stopped";
        case "error": return "Error";
    }
}

export class Status
{
    constructor(private pill: HTMLElement) {}

    set(state: UiState, detail: StatusDetail = {}): void
    {
        this.pill.dataset.state = state;
        const label = this.pill.querySelector(".pill-text");
        if (label) label.textContent = statusText(state, detail);
    }
}
