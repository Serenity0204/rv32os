// parsers for the text the kernel and the machine print; every one accepts empty input
import type { SimResult } from "../sim/driver";

export interface ProcessStat
{
    pid: number;
    name: string;
    short: string;
    pct: number;
}

export interface Metric
{
    label: string;
    value: number;
    unit?: "%";
}

export type LogLevel = "info" | "warn" | "error";

export interface LogEntry
{
    source: string;
    level: LogLevel;
    message: string;
    raw: string;
}

export interface Parsed
{
    processes: ProcessStat[];
    summary: Metric[];
    machine: Metric[];
    log: LogEntry[];
    userInstructions: number;
}

const PROCESS_LINE = /^(\d+)\s+(\S+)\s+(\d+(?:\.\d+)?)\s*$/;
const METRIC_LINE = /^\s*([A-Za-z][^:%]*?)\s*:\s*(\d+(?:\.\d+)?)(%?)(?:\s.*)?$/;
const LOG_LINE = /^\[([A-Z]+)\s*\]\s?(ERROR: |WARN: )?(.*)$/;

function lines(text: string | undefined): string[]
{
    return text ? text.split(/\r?\n/) : [];
}

export function shortName(path: string): string
{
    return path.replace(/^.*\//, "").replace(/\.elf$/, "");
}

export function parseProcessStats(text: string | undefined): ProcessStat[]
{
    const out: ProcessStat[] = [];
    for (const line of lines(text))
    {
        const m = PROCESS_LINE.exec(line);
        if (m) out.push({ pid: Number(m[1]), name: m[2], short: shortName(m[2]), pct: Number(m[3]) });
    }
    return out;
}

// "label : 123" and " Label: 1.25% (note)" lines; works for the SUMMARY channel and the machine summary
export function parseMetrics(text: string | undefined): Metric[]
{
    const out: Metric[] = [];
    for (const line of lines(text))
    {
        const m = METRIC_LINE.exec(line);
        if (m) out.push(m[3] ? { label: m[1], value: Number(m[2]), unit: "%" } : { label: m[1], value: Number(m[2]) });
    }
    return out;
}

export const parseSummary = parseMetrics;
export const parseMachineSummary = parseMetrics;

export function parseLog(text: string | undefined): LogEntry[]
{
    const out: LogEntry[] = [];
    for (const line of lines(text))
    {
        if (line === "") continue;
        const m = LOG_LINE.exec(line);
        if (!m) out.push({ source: "OTHER", level: "info", message: line, raw: line });
        else out.push({ source: m[1], level: m[2] === "ERROR: " ? "error" : m[2] === "WARN: " ? "warn" : "info", message: m[3], raw: line });
    }
    return out;
}

export function findMetric(metrics: Metric[], label: string): number | undefined
{
    return metrics.find((m) => m.label === label)?.value;
}

const cache = new WeakMap<object, Parsed>();

export function parseResult(r: Pick<SimResult, "processStats" | "summary" | "machineSummary" | "log">): Parsed
{
    const hit = cache.get(r);
    if (hit) return hit;
    const summary = parseSummary(r.summary);
    const machine = parseMachineSummary(r.machineSummary);
    const total = findMetric(machine, "Total Instructions");
    const kernel = findMetric(machine, "Kernel Instructions");
    const parsed: Parsed = {
        processes: parseProcessStats(r.processStats),
        summary,
        machine,
        log: parseLog(r.log),
        userInstructions: findMetric(summary, "User Instructions") ?? (total !== undefined && kernel !== undefined ? total - kernel : 0),
    };
    cache.set(r, parsed);
    return parsed;
}

export interface Group
{
    key: string;
    label: string;
    pct: number;
    // positions in the process list
    indices: number[];
    // categorical colour slot, -1 for "other"
    slot: number;
}

// slices below minPct, and anything past maxSlots colours, fold into one "other" group
export function groupShares(procs: ProcessStat[], minPct = 2, maxSlots = 8): Group[]
{
    const ranked = procs.map((_, i) => i).filter((i) => procs[i].pct >= minPct).sort((a, b) => procs[b].pct - procs[a].pct || a - b);
    const groups: Group[] = ranked.slice(0, maxSlots).map((i, slot) => ({
        key: `p${i}`,
        label: `${procs[i].short} #${procs[i].pid}`,
        pct: procs[i].pct,
        indices: [i],
        slot,
    }));
    const taken = new Set(groups.flatMap((g) => g.indices));
    const rest = procs.map((_, i) => i).filter((i) => !taken.has(i));
    if (rest.length > 0)
    {
        const pct = Math.round(rest.reduce((sum, i) => sum + procs[i].pct, 0) * 100) / 100;
        groups.push({ key: "other", label: `Other (${rest.length})`, pct, indices: rest, slot: -1 });
    }
    return groups;
}
