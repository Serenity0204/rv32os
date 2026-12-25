import { spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, symlinkSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { RunStatus } from "../src/sim/driver";
import { ROOT, bootDriver, newDriver, runToEnd, spec, type TestCase } from "./helpers";

// non-interactive tests plus test4 and test4_eof; the rest of the sim is the same code
const cases = (spec.tests as TestCase[]);

let cwd = "";

beforeAll(() =>
{
    // native writes process_stats.txt into its cwd, keep it out of the repo
    cwd = mkdtempSync(join(tmpdir(), "rv32os_parity_"));
    symlinkSync(join(ROOT, "build"), join(cwd, "build"));
    symlinkSync(join(ROOT, "programs"), join(cwd, "programs"));
});

afterAll(() =>
{
    rmSync(cwd, { recursive: true, force: true });
});

function parityCases(cores: number, tests: TestCase[], suffix: string)
{
    for (const test of tests)
    {
        it(test.name + suffix, async () =>
        {
            const args = cores > 1 ? ["-cores", String(cores)] : [];
            const native = spawnSync(join(ROOT, "rv32os"), [...test.programs, "-logs", "-ram", "8", ...args], {
                cwd,
                input: test.input ?? "",
                encoding: "utf8",
                timeout: test.timeoutSeconds * 3000,
                maxBuffer: 1 << 28,
            });
            expect(native.status).toBe(0);
            const nativeStats = readFileSync(join(cwd, "process_stats.txt"), "utf8");

            const driver = await newDriver();
            bootDriver(driver, test.programs, true, cores);
            const uart: string[] = [];
            expect(runToEnd(driver, test, uart)).toBe(RunStatus.PoweredOff);
            const result = driver.result();

            expect(result.processStats).toBe(nativeStats);
            expect(native.stdout.endsWith(result.summary + result.machineSummary)).toBe(true);
            // whole stdout: uart, logs, summary, machine summary
            expect(uart.join("") + result.exitReport).toBe(native.stdout + native.stderr);
        }, test.timeoutSeconds * 3000);
    }
}

describe("native parity", () =>
{
    parityCases(1, cases, "");
});

describe("native parity, 4 cores", () =>
{
    parityCases(4, cases.filter((test) => test.name === "test20" || test.name === "test10"), " x4");
});
