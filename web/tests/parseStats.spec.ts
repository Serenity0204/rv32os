import { describe, expect, it } from "vitest";
import { groupShares, parseLog, parseMachineSummary, parseProcessStats, parseResult, parseSummary } from "../src/lib/parseStats";

const SUMMARY = `
============================================
            MACHINE STATISTICS
============================================
User Instructions        :    2026366
Total Syscalls           :         77
Disk Reads (4KB)         :         83
--------------------------------------------
 Paging Rate: 0.0038% (Faults/Instr)
============================================
`;

describe("parseProcessStats", () =>
{
    it("reads pid, name and percentage", () =>
    {
        expect(parseProcessStats("0 programs/test1.elf 99.77\n1 programs/test14.elf 0.02\n")).toEqual([
            { pid: 0, name: "programs/test1.elf", short: "test1", pct: 99.77 },
            { pid: 1, name: "programs/test14.elf", short: "test14", pct: 0.02 },
        ]);
    });
    it("tolerates empty, missing and junk input", () =>
    {
        expect(parseProcessStats("")).toEqual([]);
        expect(parseProcessStats(undefined)).toEqual([]);
        expect(parseProcessStats("not a stat line\n\n")).toEqual([]);
    });
});

describe("parseSummary / parseMachineSummary", () =>
{
    it("reads labelled numbers and percentages", () =>
    {
        expect(parseSummary(SUMMARY)).toEqual([
            { label: "User Instructions", value: 2026366 },
            { label: "Total Syscalls", value: 77 },
            { label: "Disk Reads (4KB)", value: 83 },
            { label: "Paging Rate", value: 0.0038, unit: "%" },
        ]);
    });
    it("reads the machine summary", () =>
    {
        const text = "Total Instructions       :    4639500\nKernel Instructions      :    2613134\n Kernel Share: 56.32% (Kernel/Total)\nPage Table Walks         :        155\n============================================\n";
        expect(parseMachineSummary(text).map((m) => [m.label, m.value, m.unit])).toEqual([
            ["Total Instructions", 4639500, undefined],
            ["Kernel Instructions", 2613134, undefined],
            ["Kernel Share", 56.32, "%"],
            ["Page Table Walks", 155, undefined],
        ]);
    });
    it("tolerates empty input", () =>
    {
        expect(parseSummary("")).toEqual([]);
        expect(parseMachineSummary(undefined)).toEqual([]);
    });
});

describe("parseLog", () =>
{
    it("splits tag, level and message", () =>
    {
        const log = parseLog("[KERNEL   ] Booting\n[VMM      ] WARN: low memory\n[SCHEDULER] ERROR: bad thread\n\nstray text\n");
        expect(log.map((e) => [e.source, e.level, e.message])).toEqual([
            ["KERNEL", "info", "Booting"],
            ["VMM", "warn", "low memory"],
            ["SCHEDULER", "error", "bad thread"],
            ["OTHER", "info", "stray text"],
        ]);
        expect(log[0].raw).toBe("[KERNEL   ] Booting");
    });
    it("tolerates empty input", () =>
    {
        expect(parseLog("")).toEqual([]);
        expect(parseLog(undefined)).toEqual([]);
    });
});

describe("parseResult", () =>
{
    it("handles a result with every channel empty", () =>
    {
        const p = parseResult({ processStats: "", summary: "", machineSummary: "", log: "" });
        expect(p).toMatchObject({ processes: [], summary: [], machine: [], log: [], userInstructions: 0 });
    });
    it("falls back to total minus kernel for user instructions", () =>
    {
        const p = parseResult({ processStats: "", summary: "", log: "", machineSummary: "Total Instructions : 100\nKernel Instructions : 30\n" });
        expect(p.userInstructions).toBe(70);
    });
});

describe("groupShares", () =>
{
    const procs = parseProcessStats("0 a.elf 60.00\n1 b.elf 1.50\n2 c.elf 38.00\n3 d.elf 0.50\n");
    it("merges small slices into other and keeps the total", () =>
    {
        const groups = groupShares(procs);
        expect(groups.map((g) => [g.label, g.pct])).toEqual([["a #0", 60], ["c #2", 38], ["Other (2)", 2]]);
        expect(groups.map((g) => g.slot)).toEqual([0, 1, -1]);
    });
    it("caps the colour slots", () =>
    {
        const many = Array.from({ length: 12 }, (_, i) => ({ pid: i, name: `p${i}`, short: `p${i}`, pct: 100 / 12 }));
        const groups = groupShares(many);
        expect(groups.length).toBe(9);
        expect(groups[8].indices.length).toBe(4);
    });
    it("a single process stays alone", () =>
    {
        expect(groupShares(parseProcessStats("0 a.elf 100.00"))).toHaveLength(1);
        expect(groupShares([])).toEqual([]);
    });
});
