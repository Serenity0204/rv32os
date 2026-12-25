import { describe, expect, it } from "vitest";
import type { RunResult, UiMessage, WorkerMessage } from "../src/sim/protocol";
import { Runner } from "../src/sim/runner";
import { disk, kernel, newDriver } from "./helpers";

const decoder = new TextDecoder();
const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

// stands in for the worker: a UI that acks every output message asynchronously
async function harness()
{
    const messages: WorkerMessage[] = [];
    let text = "";
    const runner: Runner = new Runner(await newDriver(), kernel, disk, {
        post: (m) =>
        {
            messages.push(m);
            if (m.type === "output")
            {
                text += decoder.decode(m.data, { stream: true });
                setImmediate(() => runner.handle({ type: "ack", seq: m.seq }));
            }
        },
        schedule: (fn) => void setImmediate(fn),
        now: () => performance.now(),
    });
    const send = (m: UiMessage) => runner.handle(m);
    const type = (s: string) => send({ type: "input", bytes: new TextEncoder().encode(s) });
    const waitFor = async (pred: () => boolean, ms = 30000) =>
    {
        const end = Date.now() + ms;
        while (!pred() && Date.now() < end) await sleep(2);
        expect(pred()).toBe(true);
    };
    const results = () => messages.filter((m): m is Extract<WorkerMessage, { type: "result" }> => m.type === "result");
    const result = (n = 1): RunResult => results()[n - 1].result;
    const states = () => messages.flatMap((m) => (m.type === "status" ? [m.state] : []));
    const clearText = () => { text = ""; };
    return { send, type, waitFor, results, result, states, text: () => text, clearText, messages };
}

describe("runner", () =>
{
    it("test4 echoes a line then exits on 'exit'", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test4.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.text().includes("Mini Shell> "));
        await h.waitFor(() => h.states().includes("waiting"));
        h.type("hi\n");
        await h.waitFor(() => h.text().includes("Echo: hi"));
        h.type("exit\n");
        await h.waitFor(() => h.results().length === 1);
        expect(h.text()).toContain("Bye!");
        expect(h.result().status).toBe("exited");
        expect(h.result().instret).toBeGreaterThan(0);
        expect(h.result().exitReport).toContain("MACHINE STATISTICS");
    });

    it("test4 ends on eof without Bye!", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test4.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.states().includes("waiting"));
        h.send({ type: "eof" });
        await h.waitFor(() => h.results().length === 1);
        expect(h.text()).not.toContain("Bye!");
        expect(h.result().status).toBe("exited");
    });

    it("test10 streams while test4 waits", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test4.elf", "programs/test10.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.text().includes("[Main] SUCCESS."));
        expect(h.results()).toHaveLength(0);
        await h.waitFor(() => h.states().at(-1) === "waiting");
        h.send({ type: "eof" });
        await h.waitFor(() => h.results().length === 1);
    });

    it("stop halts a long run", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test16.elf"], logs: false, cores: 1, ram: 8 });
        await h.waitFor(() => h.states().includes("running"));
        await sleep(20);
        h.send({ type: "stop" });
        await h.waitFor(() => h.results().length === 1);
        expect(h.result().status).toBe("stopped");
        const at = h.result().instret;
        await sleep(100);
        expect(h.results()).toHaveLength(1);
        expect(h.result().instret).toBe(at);
    });

    it("reset allows a fresh run", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test16.elf"], logs: false, cores: 1, ram: 8 });
        await sleep(20);
        h.send({ type: "reset" });
        expect(h.states().at(-1)).toBe("ready");
        h.clearText();
        h.send({ type: "run", names: ["programs/test1.elf"], logs: true, cores: 1 });
        await h.waitFor(() => h.results().length === 1);
        expect(h.result().status).toBe("exited");
        expect(h.result().exitCode).toBe(0);
        expect(h.result().logs).toBe(true);
        expect(h.result().exitReport).toContain("Kernel Logs:");
    });

    it("a second run works without reset", async () =>
    {
        const h = await harness();
        for (let n = 1; n <= 2; ++n)
        {
            h.send({ type: "run", names: ["programs/test14.elf"], logs: false, cores: 1 });
            await h.waitFor(() => h.results().length === n);
            expect(h.result(n).exitCode).toBe(0);
        }
        expect(h.text().match(/\[CHILD\]/g)).toHaveLength(2);
    });

    it("caps output messages at 256KB", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test3.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.results().length === 1);
        for (const m of h.messages) if (m.type === "output") expect(m.data.length).toBeLessThanOrEqual(256 * 1024);
    });

    it("runs a sleeping guest on timers and stops it while asleep", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test34.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.results().length === 1);
        expect(h.text()).toContain("[Main] SUCCESS: sleep and yield.");

        h.send({ type: "run", names: ["programs/test34.elf long"], logs: false, cores: 1 });
        await sleep(100);
        h.send({ type: "stop" });
        await h.waitFor(() => h.results().length === 2, 1000);
        expect(h.result(2).status).toBe("stopped");
    });

    it("reports cores and live per-hart data", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test20.elf"], logs: false, cores: 4 });
        await h.waitFor(() => h.results().length === 1);
        expect(h.result().cores).toBe(4);
        expect(h.result().harts).toHaveLength(4);
        const live = h.messages.flatMap((m) => (m.type === "status" && m.harts.length === 4 ? [m.harts] : []));
        expect(live.length).toBeGreaterThan(0);
        for (const harts of live)
            for (const x of harts) expect(Math.abs(x.user + x.kernel + x.idle - 1)).toBeLessThan(1e-6);
        expect(live.some((harts) => harts.some((x) => x.user > 0 || x.pid !== null))).toBe(true);

        h.send({ type: "run", names: ["programs/test1.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.results().length === 2);
        expect(h.result(2).cores).toBe(1);
        expect(h.result(2).harts).toHaveLength(1);
    });
});

describe("display", () =>
{
    it("test22 posts 320x200 frames and the last is frame 2", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test22.elf"], logs: false, cores: 1 });
        await h.waitFor(() => h.results().length === 1);
        const frames = h.messages.filter((m): m is Extract<WorkerMessage, { type: "frame" }> => m.type === "frame");
        expect(frames.length).toBeGreaterThanOrEqual(1);
        const last = frames.at(-1)!;
        expect([last.width, last.height, last.pixels.byteLength]).toEqual([320, 200, 256000]);
        expect(Array.from(new Uint8Array(last.pixels, 0, 4))).toEqual([0, 0, 200, 255]);
        const first = h.messages.findIndex((m) => m.type === "frame");
        expect(first).toBeLessThan(h.messages.findIndex((m) => m.type === "result"));
    });

    it("a key pushed before the guest drains reaches it", async () =>
    {
        const h = await harness();
        h.send({ type: "run", names: ["programs/test22.elf"], logs: false, cores: 1 });
        h.send({ type: "key", code: 97, pressed: true });
        h.send({ type: "key", code: 97, pressed: false });
        await h.waitFor(() => h.results().length === 1);
        expect(h.text()).toContain("key a down");
        expect(h.text()).toContain("key a up");
    });
});
