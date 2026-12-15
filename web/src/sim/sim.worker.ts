import createRv32os from "../generated/rv32os.mjs";
import wasmUrl from "../generated/rv32os.wasm?url";
import { SimDriver, type ModuleFactory } from "./driver";
import type { UiMessage, WorkerMessage } from "./protocol";
import { Runner } from "./runner";

const scope = self as unknown as {
    postMessage(message: WorkerMessage, transfer: Transferable[]): void;
    onmessage: ((event: MessageEvent<UiMessage>) => void) | null;
};
const channel = new MessageChannel();
const queue: Array<() => void> = [];
channel.port1.onmessage = () => queue.shift()?.();

let runner: Runner | null = null;

function post(message: WorkerMessage, transfer: Transferable[] = []): void
{
    scope.postMessage(message, transfer);
}

async function fetchBytes(url: string, gunzip: boolean): Promise<Uint8Array>
{
    const response = await fetch(url);
    if (!response.ok || !response.body) throw new Error(`${url}: HTTP ${response.status}`);
    const body = gunzip ? response.body.pipeThrough(new DecompressionStream("gzip")) : response.body;
    return new Uint8Array(await new Response(body).arrayBuffer());
}

async function init(assetBase: string): Promise<void>
{
    const [kernel, disk, driver] = await Promise.all([
        fetchBytes(new URL("kernel.elf", assetBase).href, false),
        fetchBytes(new URL("disk.img.gz", assetBase).href, true),
        SimDriver.create((() => createRv32os({ locateFile: () => wasmUrl })) as ModuleFactory),
    ]);
    runner = new Runner(driver, kernel, disk, {
        post,
        schedule: (fn) =>
        {
            queue.push(fn);
            channel.port2.postMessage(0);
        },
        now: () => performance.now(),
    });
    post({ type: "ready" });
}

scope.onmessage = (event) =>
{
    const message = event.data;
    if (message.type === "init")
    {
        init(message.assetBase).catch((e) => post({ type: "error", message: e instanceof Error ? e.message : String(e) }));
        return;
    }
    runner?.handle(message);
};
