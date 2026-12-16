import type { SimResult } from "../sim/driver";

export interface HartRow
{
    hart: number;
    instret: number;
    user: number;
    kernel: number;
    // shares of this hart's own instructions
    userPct: number;
    kernelPct: number;
    // instructions per machine tick; null without machine time
    busyPct: number | null;
}

type HartResult = Pick<SimResult, "harts" | "mtime">;

export function hartRows(r: HartResult): HartRow[]
{
    return r.harts.map((h, i) =>
    {
        const user = h.instret - h.kernelInstret;
        return {
            hart: i,
            instret: h.instret,
            user,
            kernel: h.kernelInstret,
            userPct: h.instret > 0 ? (user / h.instret) * 100 : 0,
            kernelPct: h.instret > 0 ? (h.kernelInstret / h.instret) * 100 : 0,
            busyPct: r.mtime > 0 ? (h.instret / r.mtime) * 100 : null,
        };
    });
}

// busy harts on average: total instructions over machine time
export function averageBusy(r: HartResult): number | null
{
    if (!(r.mtime > 0)) return null;
    return r.harts.reduce((sum, h) => sum + h.instret, 0) / r.mtime;
}
