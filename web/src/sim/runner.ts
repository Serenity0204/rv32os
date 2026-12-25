// DOM-free run loop shared by the worker and the Node tests
import { RunStatus, type HartSample, type SimDriver } from "./driver";
import type { HartLive, RunResult, UiMessage, WorkerMessage, WorkerState } from "./protocol";

export interface RunnerHost
{
    post(message: WorkerMessage, transfer?: Transferable[]): void;
    // runs fn soon, after pending messages
    schedule(fn: () => void): void;
    now(): number;
}

const PUMP_MS = 12;
const MAX_MESSAGE = 256 * 1024;
const HIGH_WATER = 1024 * 1024;
const STATUS_MS = 100;
const FRAME_MS = 16;

const clamp01 = (x: number) => Math.min(1, Math.max(0, x));

export class Runner
{
    private state: WorkerState = "ready";
    private active = false;
    private scheduled = false;
    private timer: ReturnType<typeof setTimeout> | null = null;
    private paused = false;
    private finishing: RunResult["status"] | null = null;
    private names: string[] = [];
    private logs = false;
    private cores = 1;
    private chunks: Uint8Array[] = [];
    private pending = 0;
    private seq = 0;
    private inFlight = 0;
    private execMs = 0;
    private lastStatusAt = 0;
    private lastStatusInstret = 0;
    private lastStatusExec = 0;
    private prevHarts: HartSample[] = [];
    private prevMtime = 0;
    private lastFrames = 0;
    private lastFrameAt = 0;
    private frameDirty = false;

    constructor(private driver: SimDriver, private kernel: Uint8Array, private disk: Uint8Array, private host: RunnerHost) {}

    handle(message: UiMessage): void
    {
        switch (message.type)
        {
            case "run": return this.run(message.names, message.logs, message.cores, message.ram ?? 32);
            case "input": return this.feed(() => this.driver.pushInput(message.bytes));
            case "eof": return this.feed(() => this.driver.eof());
            case "key": return this.feed(() => this.driver.pushKey(message.code, message.pressed));
            case "stop": return this.stop();
            case "reset": return this.reset();
            case "ack": return this.ack(message.seq);
            default: return;
        }
    }

    private run(names: string[], logs: boolean, cores: number, ram: number): void
    {
        if (this.active) return;
        this.clear();
        this.setState("booting");
        try
        {
            this.driver.loadDisk(this.disk);
            this.driver.boot(this.kernel, names, logs, cores, ram);
        }
        catch (e)
        {
            this.setState("ready");
            this.host.post({ type: "error", message: e instanceof Error ? e.message : String(e) });
            return;
        }
        this.names = names;
        this.logs = logs;
        this.cores = cores;
        this.active = true;
        this.setState("running");
        this.kick();
    }

    // input only matters while a run is live; it wakes an idle machine
    private feed(push: () => void): void
    {
        if (!this.active || this.finishing) return;
        push();
        if (this.state === "waiting")
        {
            this.setState("running");
            this.kick();
        }
        // a sleeping guest looks at what came in at once
        else if (this.cancelSleep()) this.kick();
    }

    private stop(): void
    {
        if (!this.active || this.finishing) return;
        this.collect();
        this.finish("stopped");
    }

    private reset(): void
    {
        this.clear();
        this.driver.reset();
        this.setState("ready");
    }

    private clear(): void
    {
        this.cancelSleep();
        this.active = false;
        this.finishing = null;
        this.paused = false;
        this.chunks = [];
        this.pending = 0;
        this.inFlight = 0;
        this.execMs = 0;
        this.lastStatusAt = this.host.now();
        this.lastStatusInstret = 0;
        this.lastStatusExec = 0;
        this.prevHarts = [];
        this.prevMtime = 0;
        this.lastFrames = 0;
        this.lastFrameAt = 0;
        this.frameDirty = false;
    }

    private kick(): void
    {
        if (this.scheduled) return;
        this.scheduled = true;
        this.host.schedule(() =>
        {
            this.scheduled = false;
            this.pump();
        });
    }

    private pump(): void
    {
        if (!this.active || this.finishing || this.state !== "running") return;
        this.cancelSleep();
        if (this.pending >= HIGH_WATER)
        {
            this.paused = true;
            return;
        }
        const start = this.host.now();
        const status = this.driver.run({ maxMillis: PUMP_MS });
        this.execMs += this.host.now() - start;
        this.collect();
        this.postFrame(status !== RunStatus.Running);
        this.postStatus(false);

        if (status === RunStatus.PoweredOff) this.finish("exited");
        else if (status === RunStatus.Error) this.finish("error");
        else if (status === RunStatus.WaitingInput) this.setState("waiting");
        else if (status === RunStatus.Sleeping) this.sleep(this.driver.sleepMs());
        else this.kick();
    }

    private sleep(ms: number): void
    {
        this.timer = setTimeout(() =>
        {
            this.timer = null;
            this.kick();
        }, ms);
    }

    private cancelSleep(): boolean
    {
        if (this.timer === null) return false;
        clearTimeout(this.timer);
        this.timer = null;
        return true;
    }

    // throttled to ~60 fps; force posts a pending frame
    private postFrame(force: boolean): void
    {
        const frames = this.driver.frameCount();
        if (frames !== this.lastFrames)
        {
            this.lastFrames = frames;
            this.frameDirty = true;
        }
        if (!this.frameDirty) return;
        const now = this.host.now();
        if (!force && now - this.lastFrameAt < FRAME_MS) return;
        const pixels = this.driver.framePixels().slice().buffer;
        this.frameDirty = false;
        this.lastFrameAt = now;
        this.host.post({ type: "frame", width: this.driver.width(), height: this.driver.height(), pixels }, [pixels]);
    }

    private collect(): void
    {
        const out = this.driver.takeOutput();
        if (out.length === 0) return;
        this.chunks.push(out);
        this.pending += out.length;
        this.flush();
    }

    // one message in flight; the next waits for its ack
    private flush(): void
    {
        if (this.inFlight !== 0 || this.pending === 0)
        {
            this.tryResult();
            return;
        }
        const size = Math.min(this.pending, MAX_MESSAGE);
        const data = new Uint8Array(size);
        let filled = 0;
        while (filled < size)
        {
            const head = this.chunks[0];
            const take = Math.min(head.length, size - filled);
            data.set(head.subarray(0, take), filled);
            filled += take;
            if (take === head.length) this.chunks.shift();
            else this.chunks[0] = head.subarray(take);
        }
        this.pending -= size;
        this.inFlight = ++this.seq;
        this.host.post({ type: "output", seq: this.inFlight, data }, [data.buffer]);
    }

    private ack(seq: number): void
    {
        if (seq !== this.inFlight) return;
        this.inFlight = 0;
        this.flush();
        if (this.paused && this.pending < HIGH_WATER)
        {
            this.paused = false;
            this.kick();
        }
    }

    private finish(status: RunResult["status"]): void
    {
        this.cancelSleep();
        this.postFrame(true);
        this.finishing = status;
        this.flush();
    }

    // the result goes out once every output byte has been delivered
    private tryResult(): void
    {
        if (!this.finishing || this.pending !== 0 || this.inFlight !== 0) return;
        const status = this.finishing;
        this.finishing = null;
        this.active = false;
        const result: RunResult = {
            ...this.driver.result(),
            status,
            error: status === "error" ? this.driver.lastError() : "",
            simMs: this.execMs,
            programs: this.names,
            logs: this.logs,
        };
        this.state = "ready";
        this.host.post({ type: "result", result });
    }

    private setState(state: WorkerState): void
    {
        this.state = state;
        this.postStatus(true);
    }

    private postStatus(force: boolean): void
    {
        const now = this.host.now();
        if (!force && now - this.lastStatusAt < STATUS_MS) return;
        const instret = this.driver.instret();
        const execDelta = this.execMs - this.lastStatusExec;
        const mips = execDelta > 0 ? (instret - this.lastStatusInstret) / execDelta / 1000 : 0;
        if (execDelta > 0)
        {
            this.lastStatusInstret = instret;
            this.lastStatusExec = this.execMs;
        }
        this.lastStatusAt = now;
        this.host.post({ type: "status", state: this.state, instret, mips, harts: this.liveHarts() });
    }

    // no machine exists outside a live run, so the stale board of a previous run is not sampled
    private liveHarts(): HartLive[]
    {
        if (!this.active) return [];
        const samples = this.driver.harts();
        const mtime = this.driver.mtime();
        const dt = mtime - this.prevMtime;
        const live = samples.map((s, h): HartLive =>
        {
            const prev = this.prevHarts[h] ?? { instret: 0, kernelInstret: 0 };
            let user = 0;
            let kernel = 0;
            let idle = 1;
            if (dt > 0)
            {
                kernel = clamp01((s.kernelInstret - prev.kernelInstret) / dt);
                user = clamp01((s.instret - s.kernelInstret - (prev.instret - prev.kernelInstret)) / dt);
                const sum = user + kernel;
                if (sum > 1)
                {
                    user /= sum;
                    kernel /= sum;
                }
                idle = clamp01(1 - user - kernel);
            }
            else if (s.state === "user") [user, idle] = [1, 0];
            else if (s.state === "kernel") [kernel, idle] = [1, 0];
            return { state: s.state, pid: s.state === "user" ? s.asid : null, user, kernel, idle };
        });
        this.prevHarts = samples;
        this.prevMtime = mtime;
        return live;
    }
}
