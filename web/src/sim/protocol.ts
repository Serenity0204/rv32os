import type { SimResult } from "./driver";

export type WorkerState = "ready" | "booting" | "running" | "waiting";
export type EndStatus = "exited" | "stopped" | "error";
export type UiState = WorkerState | "loading" | EndStatus;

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
    | { type: "run"; names: string[]; logs: boolean }
    | { type: "input"; bytes: Uint8Array }
    | { type: "eof" }
    | { type: "stop" }
    | { type: "reset" }
    | { type: "ack"; seq: number };

export type WorkerMessage =
    | { type: "ready" }
    | { type: "output"; seq: number; data: Uint8Array }
    | { type: "status"; state: WorkerState; instret: number; mips: number }
    | { type: "result"; result: RunResult }
    | { type: "error"; message: string; fatal?: boolean };
