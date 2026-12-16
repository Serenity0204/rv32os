import { describe, expect, it } from "vitest";
import { averageBusy, hartRows } from "../src/lib/harts";
import { statusText } from "../src/ui/status";
import { hartStateText } from "../src/ui/hartStrip";
import { harts as hartsView } from "../src/views/harts";
import type { RunResult } from "../src/sim/protocol";

const result = {
    mtime: 1000,
    harts: [{ instret: 800, kernelInstret: 200 }, { instret: 500, kernelInstret: 0 }, { instret: 0, kernelInstret: 0 }],
};

describe("harts helpers", () =>
{
    it("derives per-hart rows", () =>
    {
        const rows = hartRows(result);
        expect(rows[0]).toMatchObject({ user: 600, kernel: 200, userPct: 75, kernelPct: 25, busyPct: 80 });
        expect(rows[1]).toMatchObject({ userPct: 100, kernelPct: 0, busyPct: 50 });
        expect(rows[2]).toMatchObject({ userPct: 0, kernelPct: 0, busyPct: 0 });
    });
    it("averages busy harts and tolerates missing machine time", () =>
    {
        expect(averageBusy(result)).toBeCloseTo(1.3);
        expect(averageBusy({ ...result, mtime: 0 })).toBeNull();
        expect(hartRows({ ...result, mtime: 0 }).every((r) => r.busyPct === null)).toBe(true);
    });
    it("is only a view for more than one hart", () =>
    {
        expect(hartsView.isAvailable({ harts: result.harts.slice(0, 1) } as RunResult)).toBe(false);
        expect(hartsView.isAvailable(result as RunResult)).toBe(true);
    });
    it("formats hart state and the pill", () =>
    {
        expect(hartStateText({ state: "user", pid: 3 })).toBe("PID 3");
        expect(hartStateText({ state: "kernel", pid: null })).toBe("kernel");
        expect(statusText("running", { cores: 4, mips: 1, instret: 5 })).toBe("Running · 4 harts · 1.0 MIPS · 5 instr");
        expect(statusText("running", { cores: 1, mips: 1, instret: 5 })).toBe("Running · 1.0 MIPS · 5 instr");
    });
});
