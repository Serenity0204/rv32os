// DOM-free driver around the wasm machine; runs in Node and in a Worker
export enum RunStatus
{
    Running = 0,
    WaitingInput = 1,
    PoweredOff = 2,
    Error = 3,
    Sleeping = 4,
}

export enum Channel
{
    Log = 0,
    ProcessStats = 1,
    Summary = 2,
    Panic = 3,
}

export interface RunLimits
{
    // total instruction budget for this call
    maxInstructions?: number;
    // wall clock limit in ms for this call
    maxMillis?: number;
    // instructions per web_run slice
    slice?: number;
}

export type HartState = "user" | "kernel" | "idle";

export interface HartSample
{
    state: HartState;
    asid: number;
    instret: number;
    kernelInstret: number;
}

export interface SimResult
{
    exitCode: number;
    instret: number;
    kernelInstret: number;
    cores: number;
    harts: { instret: number; kernelInstret: number }[];
    // machine time (CLINT mtime) at the end
    mtime: number;
    summary: string;
    processStats: string;
    log: string;
    panic: string;
    machineSummary: string;
    // what native prints after the UART output at exit
    exitReport: string;
}

export interface Rv32osModule
{
    HEAPU8: Uint8Array;
    _malloc(size: number): number;
    _free(ptr: number): void;
    _web_reset(): void;
    _web_load_disk(ptr: number, len: number): void;
    _web_boot(kernel: number, len: number, names: number, logs: number, cores: number, ramMB: number): number;
    _web_run(budget: number): number;
    _web_sleep_ms(): number;
    _web_push_input(ptr: number, len: number): void;
    _web_input_eof(): void;
    _web_output_ptr(): number;
    _web_output_len(): number;
    _web_output_clear(): void;
    _web_channel_ptr(channel: number): number;
    _web_channel_len(channel: number): number;
    _web_machine_summary(): number;
    _web_exit_report_ptr(): number;
    _web_exit_report_len(): number;
    _web_instret(): number;
    _web_kernel_instret(): number;
    _web_num_harts(): number;
    _web_hart_instret(h: number): number;
    _web_hart_kernel_instret(h: number): number;
    _web_hart_state(h: number): number;
    _web_hart_asid(h: number): number;
    _web_mtime(): number;
    _web_exit_code(): number;
    _web_last_error(): number;
    _web_fb_frames(): number;
    _web_fb_ptr(): number;
    _web_fb_width(): number;
    _web_fb_height(): number;
    _web_key_push(code: number, pressed: number): void;
}

export type ModuleFactory = () => Promise<Rv32osModule>;

const DEFAULT_SLICE = 65536;
const decoder = new TextDecoder();
const encoder = new TextEncoder();

export class SimDriver
{
    private rgba = new Uint8ClampedArray(0);

    private constructor(private mod: Rv32osModule) {}

    static async create(factory: ModuleFactory): Promise<SimDriver>
    {
        return new SimDriver(await factory());
    }

    loadDisk(disk: Uint8Array): void
    {
        this.withBytes(disk, (ptr) => this.mod._web_load_disk(ptr, disk.length));
    }

    // names are the disk paths of the programs, e.g. programs/test4.elf
    boot(kernel: Uint8Array, names: string[], logs: boolean, cores = 1, ramMB = 32): void
    {
        const list = encoder.encode(names.join("\n") + "\0");
        const rc = this.withBytes(kernel, (kernelPtr) =>
            this.withBytes(list, (namesPtr) => this.mod._web_boot(kernelPtr, kernel.length, namesPtr, logs ? 1 : 0, cores, ramMB)));
        if (rc !== 0) throw new Error(this.cString(this.mod._web_last_error()) || `boot failed (${rc})`);
    }

    // runs slices until the machine is not RUNNING or a limit is reached (then RUNNING is returned)
    run(limits: RunLimits = {}): RunStatus
    {
        const slice = limits.slice ?? DEFAULT_SLICE;
        const maxInstructions = limits.maxInstructions ?? Infinity;
        const deadline = limits.maxMillis === undefined ? Infinity : performance.now() + limits.maxMillis;
        let spent = 0;
        for (;;)
        {
            const budget = Math.min(slice, maxInstructions - spent);
            if (budget <= 0) return RunStatus.Running;
            const status = this.mod._web_run(budget) as RunStatus;
            spent += budget;
            if (status !== RunStatus.Running) return status;
            if (performance.now() >= deadline) return RunStatus.Running;
        }
    }

    // how long the guest sleeps, after run returned Sleeping
    sleepMs(): number
    {
        return this.mod._web_sleep_ms();
    }

    pushInput(data: string | Uint8Array): void
    {
        const bytes = typeof data === "string" ? encoder.encode(data) : data;
        if (bytes.length === 0) return;
        this.withBytes(bytes, (ptr) => this.mod._web_push_input(ptr, bytes.length));
    }

    eof(): void
    {
        this.mod._web_input_eof();
    }

    // UART bytes produced since the last call
    takeOutput(): Uint8Array
    {
        const len = this.mod._web_output_len();
        const ptr = this.mod._web_output_ptr();
        const out = this.mod.HEAPU8.slice(ptr, ptr + len);
        this.mod._web_output_clear();
        return out;
    }

    takeOutputText(): string
    {
        return decoder.decode(this.takeOutput());
    }

    channel(channel: Channel): string
    {
        const len = this.mod._web_channel_len(channel);
        if (len === 0) return "";
        const ptr = this.mod._web_channel_ptr(channel);
        return decoder.decode(this.mod.HEAPU8.subarray(ptr, ptr + len));
    }

    result(): SimResult
    {
        const reportPtr = this.mod._web_exit_report_ptr();
        const reportLen = this.mod._web_exit_report_len();
        return {
            exitCode: this.mod._web_exit_code(),
            instret: this.mod._web_instret(),
            kernelInstret: this.mod._web_kernel_instret(),
            cores: this.mod._web_num_harts(),
            harts: this.harts().map(({ instret, kernelInstret }) => ({ instret, kernelInstret })),
            mtime: this.mod._web_mtime(),
            summary: this.channel(Channel.Summary),
            processStats: this.channel(Channel.ProcessStats),
            log: this.channel(Channel.Log),
            panic: this.channel(Channel.Panic),
            machineSummary: this.cString(this.mod._web_machine_summary()),
            exitReport: decoder.decode(this.mod.HEAPU8.subarray(reportPtr, reportPtr + reportLen)),
        };
    }

    instret(): number
    {
        return this.mod._web_instret();
    }

    harts(): HartSample[]
    {
        const states: HartState[] = ["user", "kernel", "idle"];
        const samples: HartSample[] = [];
        for (let h = 0; h < this.mod._web_num_harts(); ++h)
        {
            samples.push({
                state: states[this.mod._web_hart_state(h)] ?? "user",
                asid: this.mod._web_hart_asid(h),
                instret: this.mod._web_hart_instret(h),
                kernelInstret: this.mod._web_hart_kernel_instret(h),
            });
        }
        return samples;
    }

    // machine time (CLINT mtime)
    mtime(): number
    {
        return this.mod._web_mtime();
    }

    frameCount(): number
    {
        return this.mod._web_fb_frames();
    }

    width(): number
    {
        return this.mod._web_fb_width();
    }

    height(): number
    {
        return this.mod._web_fb_height();
    }

    // RGBA converted from the XRGB VRAM into one reused buffer
    framePixels(): Uint8ClampedArray
    {
        const count = this.mod._web_fb_width() * this.mod._web_fb_height();
        if (this.rgba.length !== count * 4) this.rgba = new Uint8ClampedArray(count * 4);
        const ptr = this.mod._web_fb_ptr();
        if (ptr === 0) return this.rgba;
        const src = this.mod.HEAPU8;
        const dst = this.rgba;
        for (let i = 0; i < count; ++i)
        {
            const s = ptr + i * 4;
            const d = i * 4;
            dst[d] = src[s + 2];
            dst[d + 1] = src[s + 1];
            dst[d + 2] = src[s];
            dst[d + 3] = 255;
        }
        return dst;
    }

    pushKey(code: number, pressed: boolean): void
    {
        this.mod._web_key_push(code, pressed ? 1 : 0);
    }

    lastError(): string
    {
        return this.cString(this.mod._web_last_error());
    }

    reset(): void
    {
        this.mod._web_reset();
    }

    private cString(ptr: number): string
    {
        const heap = this.mod.HEAPU8;
        let end = ptr;
        while (heap[end] !== 0) ++end;
        return decoder.decode(heap.subarray(ptr, end));
    }

    // the heap can move when the module grows memory, so the copy happens after malloc
    private withBytes<T>(bytes: Uint8Array, use: (ptr: number) => T): T
    {
        const ptr = this.mod._malloc(bytes.length || 1);
        this.mod.HEAPU8.set(bytes, ptr);
        try
        {
            return use(ptr);
        }
        finally
        {
            this.mod._free(ptr);
        }
    }
}
