import "./style.css";
import { byId } from "./lib/dom";
import { formatCount, formatSeconds } from "./lib/format";
import { SimClient } from "./sim/client";
import type { RunResult, UiState, WorkerMessage } from "./sim/protocol";
import { loadPrograms, type Program } from "./sim/programs";
import { Controls } from "./ui/controls";
import { Display } from "./ui/display";
import { HartStrip } from "./ui/hartStrip";
import { Hero } from "./ui/hero";
import { LineDiscipline } from "./ui/lineDiscipline";
import { Picker } from "./ui/picker";
import { Results } from "./ui/results";
import { Status } from "./ui/status";
import { Term } from "./ui/terminal";
import { TouchPad } from "./ui/touchPad";

const assetBase = new URL("os/", document.baseURI).href;
const encoder = new TextEncoder();

const term = new Term(byId("terminal"));
const status = new Status(byId("status"));
const hero = new Hero(byId("hero"));
const line = new LineDiscipline();
const results = new Results(byId("results"));
const strip = new HartStrip(byId("harts"));
const sendKey = (code: number, pressed: boolean) => client.send({ type: "key", code, pressed });
const display = new Display(byId("display-card"), byId("display"), sendKey);
const touchPad = new TouchPad(byId("touch-pad"), sendKey);
const emptyState = byId("terminal-empty");

let state: UiState = "loading";
let programs = new Map<string, Program>();
// after a reset request, worker messages are stale until it reports ready
let awaitingReset = false;

// cores of the current run, for the status pill
let runCores = 1;

let drawn = false; // the current run has shown a frame

const client = new SimClient(onWorkerMessage, (text) => fail(text, true));

const controls = new Controls(
    byId("queue"),
    byId("queue-count"),
    byId("logs"),
    byId("cores"),
    byId("run"),
    byId("stop"),
    byId("reset"),
    {
        run(names, logs, cores)
        {
            const paths = names.map((n) => programs.get(n)?.path ?? `programs/${n}.elf`);
            term.reset();
            line.reset();
            results.setRunning();
            display.clear();
            touchPad.clear();
            strip.clear();
            runCores = cores;
            drawn = false;
            emptyState.classList.add("hidden");
            document.body.classList.remove("drawer-open");
            setState("booting");
            const ram = Math.max(8, ...names.map((n) => programs.get(n)?.ram ?? 32));
            client.send({ type: "run", names: paths, logs, cores, ram });
            term.focus();
        },
        stop: () => client.send({ type: "stop" }),
        reset()
        {
            awaitingReset = true;
            term.reset();
            line.reset();
            results.clear();
            display.clear();
            touchPad.clear();
            strip.clear();
            emptyState.classList.remove("hidden");
            client.send({ type: "reset" });
        },
    },
);

const picker = new Picker(byId("picker"), byId("search"), (name) => controls.add(name));

function setState(next: UiState, detail = {}): void
{
    state = next;
    status.set(next, { cores: runCores, ...detail });
    hero.set(next);
    controls.setState(next);
}

function fail(message: string, fatal = false): void
{
    term.error(fatal ? `${message}\nThe simulator worker is not usable. Reload the page to try again.` : message);
    if (fatal) controls.setDead();
    results.abort();
    touchPad.clear();
    emptyState.classList.add("hidden");
    setState("error");
}

function summarize(result: RunResult): string
{
    const stats = `${formatCount(result.instret)} instructions · ${formatSeconds(result.simMs)}`;
    if (result.status === "stopped") return `stopped · ${stats}`;
    if (result.status === "error") return `error: ${result.error || "machine fault"} · ${stats}`;
    return `exited ${result.exitCode} · ${stats}`;
}

// touch devices: close the soft keyboard and bring the controls on screen
function showDisplay(): void
{
    if (!matchMedia("(pointer: coarse)").matches) return;
    const active = document.activeElement;
    if (active instanceof HTMLElement && byId("terminal").contains(active)) active.blur();
    byId("display-card").scrollIntoView();
}

function onWorkerMessage(message: WorkerMessage): void
{
    if (message.type === "ready")
    {
        setState("ready");
        return;
    }
    if (message.type === "error")
    {
        fail(message.message, message.fatal);
        return;
    }
    if (awaitingReset)
    {
        if (message.type === "status" && message.state === "ready")
        {
            awaitingReset = false;
            setState("ready");
        }
        return;
    }
    switch (message.type)
    {
        case "output":
            term.write(message.data, () => client.send({ type: "ack", seq: message.seq }));
            break;
        case "frame":
            display.draw(message.width, message.height, message.pixels);
            touchPad.frame();
            if (!drawn) showDisplay();
            drawn = true;
            break;
        case "status":
            // a status without harts (run over) keeps the last board
            if (message.harts.length > 0) strip.set(message.harts);
            setState(message.state, { instret: message.instret, mips: message.mips });
            break;
        case "result":
            if (message.result.panic.trim()) term.error(message.result.panic.trim());
            touchPad.clear();
            results.setResult(message.result);
            strip.freeze();
            term.summary(summarize(message.result));
            setState(message.result.status, { exitCode: message.result.exitCode });
            break;
    }
}

term.onData((data) =>
{
    if (state !== "booting" && state !== "running" && state !== "waiting") return;
    const fx = line.feed(data);
    if (fx.echo) term.write(fx.echo);
    for (const chunk of fx.send) client.send({ type: "input", bytes: encoder.encode(chunk) });
    if (fx.eof) client.send({ type: "eof" });
    if (fx.interrupt) client.send({ type: "stop" });
});

const toggleDrawer = (open: boolean) => document.body.classList.toggle("drawer-open", open);
byId("drawer-toggle").addEventListener("click", () => toggleDrawer(!document.body.classList.contains("drawer-open")));
byId("backdrop").addEventListener("click", () => toggleDrawer(false));

document.addEventListener("keydown", (e) =>
{
    if (e.key === "Enter" && (e.ctrlKey || e.metaKey))
    {
        e.preventDefault();
        controls.run();
    }
    else if (e.key === "Escape") toggleDrawer(false);
});

setState("loading");
client.send({ type: "init", assetBase });
loadPrograms(assetBase)
    .then((list) =>
    {
        programs = new Map(list.map((p) => [p.name, p]));
        picker.setPrograms(list);
    })
    .catch((e) => picker.fail(`Could not load the program list: ${e instanceof Error ? e.message : e}`));
