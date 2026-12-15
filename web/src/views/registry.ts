import type { RunResult } from "../sim/protocol";
import { cliReport } from "./cliReport";
import { cpuShare } from "./cpuShare";
import { kernelLog } from "./kernelLog";
import { machineStats } from "./machineStats";

export interface View
{
    id: string;
    title: string;
    isAvailable(result: RunResult): boolean;
    render(result: RunResult, el: HTMLElement): void;
}

// tab order; a new view is one file plus one entry here
export const views: View[] = [cpuShare, machineStats, kernelLog, cliReport];
