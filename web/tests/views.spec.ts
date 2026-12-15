import { describe, expect, it } from "vitest";
import { RunStatus } from "../src/sim/driver";
import type { RunResult } from "../src/sim/protocol";
import { formatMetric } from "../src/lib/format";
import { groupShares, parseLog, parseResult } from "../src/lib/parseStats";
import { collectTiles } from "../src/views/machineStats";
import { countSources, filterLog } from "../src/views/kernelLog";
import { views } from "../src/views/registry";
import { bootDriver, newDriver } from "./helpers";

async function runProgram(name: string, logs: boolean): Promise<RunResult>
{
    const driver = await newDriver();
    bootDriver(driver, [`programs/${name}.elf`], logs);
    driver.eof();
    expect(driver.run({ maxMillis: 60000 })).toBe(RunStatus.PoweredOff);
    return { ...driver.result(), status: "exited", error: "", simMs: 1, programs: [`programs/${name}.elf`], logs };
}

// independent of parseStats: every "label : number" line of the native report
function reportNumbers(report: string): Map<string, number>
{
    const out = new Map<string, number>();
    for (const m of report.matchAll(/^([A-Za-z][A-Za-z ()0-9]*?)\s*:\s+(\d+)\s*$/gm)) out.set(m[1], Number(m[2]));
    return out;
}

describe("views data layer", () =>
{
    it("test17: legend, grouping and machine stats agree with the raw channels", async () =>
    {
        const r = await runProgram("test17", false);
        const p = parseResult(r);
        const lines = r.processStats.split("\n").filter((l) => l !== "");
        expect(lines.length).toBeGreaterThanOrEqual(13);
        expect(p.processes.map((x) => `${x.pid} ${x.name} ${x.pct.toFixed(2)}`)).toEqual(lines);

        const groups = groupShares(p.processes);
        const raw = p.processes.reduce((s, x) => s + x.pct, 0);
        expect(Math.abs(groups.reduce((s, g) => s + g.pct, 0) - raw)).toBeLessThan(0.01);
        expect(groups.flatMap((g) => g.indices).sort((a, b) => a - b)).toEqual(p.processes.map((_, i) => i));
        expect(groups.filter((g) => g.slot < 0)).toHaveLength(1);

        const tiles = collectTiles(p);
        const report = reportNumbers(r.exitReport);
        expect(report.size).toBeGreaterThan(8);
        for (const m of [...tiles.hero, ...tiles.rest].filter((x) => !x.unit))
        {
            expect(report.get(m.label), m.label).toBe(m.value);
            expect(formatMetric(m.value)).toMatch(/^[\d,]+$|^\d+\.\d\d[MG]$/);
        }
        const covered = [...report.keys()].filter((k) => !tiles.hero.concat(tiles.rest).some((m) => m.label === k));
        expect(covered).toEqual([]);
        expect(tiles.split!.user + tiles.split!.kernel).toBe(report.get("Total Instructions"));
        expect(tiles.split!.user).toBe(p.userInstructions);

        expect(views.filter((v) => v.isAvailable(r)).map((v) => v.id)).toEqual(["cpu", "machine", "log", "report"]);
        expect(parseLog(r.log)).toEqual([]);
    }, 60000);

    it("test1 with logs: LOADER entries and working filters", async () =>
    {
        const r = await runProgram("test1", true);
        const log = parseResult(r).log;
        const counts = countSources(log);
        expect(counts.get("LOADER")).toBeGreaterThan(0);
        expect(counts.has("MMU")).toBe(true);
        const only = filterLog(log, new Set(["LOADER"]), "");
        expect(only).toHaveLength(counts.get("LOADER")!);
        expect(filterLog(log, new Set(counts.keys()), "created process").every((e) => /created process/i.test(e.raw))).toBe(true);
        expect(filterLog(log, new Set(), "")).toEqual([]);
    }, 60000);

    it("test5 (a crash): every view's data layer works and no panic is reported", async () =>
    {
        const r = await runProgram("test5", true);
        const p = parseResult(r);
        expect(p.processes.length).toBeGreaterThan(0);
        expect(r.panic).toBe("");
        expect(() => collectTiles(p)).not.toThrow();
        expect(parseLog(r.log).some((e) => e.raw.includes("CRASHED"))).toBe(true);
        for (const v of views) expect(typeof v.isAvailable(r)).toBe("boolean");
    }, 60000);

    it("an empty result is handled", () =>
    {
        const empty: RunResult = { exitCode: 0, instret: 0, kernelInstret: 0, summary: "", processStats: "", log: "", panic: "", machineSummary: "", exitReport: "", status: "stopped", error: "", simMs: 0, programs: [], logs: false };
        expect(views.filter((v) => v.isAvailable(empty)).map((v) => v.id)).toEqual(["log"]);
        expect(collectTiles(parseResult(empty))).toEqual({ hero: [], rest: [], split: null });
    });
});
