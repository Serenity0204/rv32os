import type { HartState, SimResult } from "./driver";

export type WorkerState = "ready" | "booting" | "running" | "waiting";
export type EndStatus = "exited" | "stopped" | "error";
export type UiState = WorkerState | "loading" | EndStatus;

export interface HartLive
{
    state: HartState;
    // address space of the running process; null unless the hart is in user mode
    pid: number | null;
    // fractions of machine time since the previous status message
    user: number;
    kernel: number;
    idle: number;
}

export interface RunResult extends SimResult
{
    status: EndStatus;
    error: string;
    // wall time spent executing the machine
    simMs: number;
    programs: string[];
    logs: boolean;
}

export type UiMessage =
    | { type: "init"; assetBase: string }
    | { type: "run"; names: string[]; logs: boolean; cores: number; ram?: number }
    | { type: "input"; bytes: Uint8Array }
    | { type: "eof" }
    | { type: "key"; code: number; pressed: boolean }
    | { type: "stop" }
    | { type: "reset" }
    | { type: "ack"; seq: number };

export type WorkerMessage =
    | { type: "ready" }
    | { type: "output"; seq: number; data: Uint8Array }
    | { type: "status"; state: WorkerState; instret: number; mips: number; harts: HartLive[] }
    | { type: "frame"; width: number; height: number; pixels: ArrayBuffer }
    | { type: "result"; result: RunResult }
    | { type: "error"; message: string; fatal?: boolean };
