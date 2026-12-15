import type { UiMessage, WorkerMessage } from "./protocol";

export class SimClient
{
    private worker = new Worker(new URL("./sim.worker.ts", import.meta.url), { type: "module" });

    constructor(onMessage: (message: WorkerMessage) => void, onCrash: (text: string) => void)
    {
        this.worker.onmessage = (event: MessageEvent<WorkerMessage>) => onMessage(event.data);
        this.worker.onerror = (event) => onCrash(event.message || "worker crashed");
    }

    send(message: UiMessage): void
    {
        this.worker.postMessage(message);
    }
}
