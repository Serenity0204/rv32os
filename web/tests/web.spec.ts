import { describe, expect, it } from "vitest";
import { RunStatus } from "../src/sim/driver";
import { bootDriver, checkSpecs, newDriver, runToEnd, spec, type TestCase } from "./helpers";

describe("run_tests.sh cases", () =>
{
    for (const test of spec.tests as TestCase[])
    {
        // wall clock allowance is 3x the native timeout
        it(test.name, async () =>
        {
            const driver = await newDriver();
            bootDriver(driver, test.programs);
            const uart: string[] = [];
            const status = runToEnd(driver, test, uart);
            expect(status).toBe(RunStatus.PoweredOff);
            const output = uart.join("") + driver.result().exitReport;
            expect(checkSpecs(output, test.specs)).toEqual([]);
        }, test.timeoutSeconds * 3000);
    }

    it(spec.stdinIdle.name, async () =>
    {
        const idle = spec.stdinIdle;
        const driver = await newDriver();
        bootDriver(driver, idle.programs);
        let uart = "";
        let status = RunStatus.Running;
        const deadline = Date.now() + idle.timeoutSeconds * 3000;
        // no input and no eof until test10 has finished
        while (!uart.includes(idle.waitFor) && Date.now() < deadline)
        {
            status = driver.run({ maxMillis: 50 });
            uart += driver.takeOutputText();
            if (status === RunStatus.PoweredOff) break;
        }
        expect(uart).toContain(idle.waitFor);
        expect(uart).not.toContain(idle.absentBefore);
        expect(status).not.toBe(RunStatus.PoweredOff);

        driver.pushInput(idle.sendAfter);
        driver.eof();
        status = driver.run({ maxMillis: idle.timeoutSeconds * 3000 });
        uart += driver.takeOutputText();
        expect(status).toBe(RunStatus.PoweredOff);
        expect(checkSpecs(uart + driver.result().exitReport, idle.specs)).toEqual([]);
    }, spec.stdinIdle.timeoutSeconds * 3000);

    it("test4 waits for input, then powers off on exit", async () =>
    {
        const driver = await newDriver();
        bootDriver(driver, ["programs/test4.elf"]);
        let status = driver.run({ maxMillis: 5000 });
        expect(status).toBe(RunStatus.WaitingInput);
        let uart = driver.takeOutputText();
        expect(uart).toContain("Mini Shell> ");
        // still waiting, nothing lost by running again
        expect(driver.run({ maxMillis: 100 })).toBe(RunStatus.WaitingInput);

        driver.pushInput("exit\n");
        status = driver.run({ maxMillis: 5000 });
        uart += driver.takeOutputText();
        expect(status).toBe(RunStatus.PoweredOff);
        expect(uart).toContain("Bye!");
        expect(driver.result().exitReport).toContain("terminated with code 2026");
    });

    describe("multi-hart", () =>
    {
        const test20 = (spec.tests as TestCase[]).find((t) => t.name === "test20")!;

        it("test20 at 4 cores reports per-hart counters", async () =>
        {
            const driver = await newDriver();
            bootDriver(driver, test20.programs, true, 4);
            expect(runToEnd(driver, test20, [])).toBe(RunStatus.PoweredOff);
            const result = driver.result();
            expect(result.cores).toBe(4);
            expect(result.harts.length).toBe(4);
            for (const hart of result.harts) expect(hart.instret).toBeGreaterThan(100000);
            expect(result.harts.reduce((sum, hart) => sum + hart.instret, 0)).toBe(result.instret);
            expect(result.harts.reduce((sum, hart) => sum + hart.kernelInstret, 0)).toBe(result.kernelInstret);
        }, test20.timeoutSeconds * 3000);

        it("samples harts and mtime mid-run", async () =>
        {
            const driver = await newDriver();
            bootDriver(driver, test20.programs, true, 4);
            expect(driver.run({ maxInstructions: 2_000_000 })).toBe(RunStatus.Running);
            const first = driver.harts();
            const time = driver.mtime();
            expect(first.length).toBe(4);
            for (const hart of first) expect(["user", "kernel", "idle"]).toContain(hart.state);
            expect(driver.run({ maxInstructions: 2_000_000 })).toBe(RunStatus.Running);
            const second = driver.harts();
            expect(driver.mtime()).toBeGreaterThan(time);
            const active = second.some((hart, i) => hart.state === "user" || hart.instret > first[i].instret);
            expect(active).toBe(true);
        });
    });
});
