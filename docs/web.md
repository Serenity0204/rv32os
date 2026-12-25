# The browser version

The web demo runs the same emulator sources, compiled to WebAssembly, with the same kernel and programs as the native build. A page lets you queue programs, choose 1 to 4 cores, type into a terminal, see the framebuffer and read statistics after the run. Everything runs in the browser; there is no server side. The published copy is at https://serenity0204.github.io/rv32os/.

## Structure

```mermaid
flowchart LR
    subgraph PAGE["Page (main thread)"]
        UI["src/ui + src/views"] --- MAIN["main.ts"]
        MAIN --- CL["SimClient"]
    end
    subgraph WK["Web worker"]
        W["sim.worker.ts"] --- RN["Runner"] --- DR["SimDriver"]
    end
    subgraph WASM["WebAssembly"]
        WM["WebMachine.cpp"] --- EMU["rv32vm + devices"]
        HIO["HostIO.cpp"] --- EMU
    end
    CL <-- "messages" --> W
    DR -- "web_* calls" --> WM
    AS["public/os: kernel.elf,<br/>disk.img.gz, programs.json"] --> W
    AS --> MAIN
```

## WebAssembly side ([web/wasm/](../web/wasm/))

| File | Role |
|---|---|
| [WebMachine.cpp](../web/wasm/WebMachine.cpp) | replaces `main.cpp`: builds the board, writes the device tree, loads the kernel from memory, exports `web_*` functions |
| [HostIO.cpp](../web/wasm/HostIO.cpp), [HostIO.hpp](../web/wasm/HostIO.hpp) | replace host stdin and stdout with in-memory queues |
| [build.sh](../web/wasm/build.sh) | compiles with `em++` into `web/src/generated/rv32os.{mjs,wasm}` |
| [EMSDK_VERSION](../web/wasm/EMSDK_VERSION) | the required Emscripten version; the script refuses others |

`main.cpp` and `Display.cpp` are not compiled in. Parts of `main.cpp` are copied in `WebMachine.cpp`, so a change to board wiring or the exit report must be made in both.

The machine cannot block inside a browser. The linker wraps `poll`, `read` and `write`, so the unchanged UART code talks to `HostIO`. `web_run(budget)` runs a number of rounds and returns a status:

| Status | Meaning |
|---|---|
| running | budget used up, call again |
| waiting for input | the guest would block on stdin (`poll` threw) |
| sleeping | the guest waits for the RTC alarm; `web_sleep_ms` says how long |
| powered off | the guest wrote to SysCon |
| error | a C++ exception |

## JavaScript side

| File | Role |
|---|---|
| [driver.ts](../web/src/sim/driver.ts) | typed wrapper around the wasm module; runs in a worker or in Node |
| [runner.ts](../web/src/sim/runner.ts) | run loop: slices of about 12 ms, sleeping, waiting, output flow control, frames, status |
| [protocol.ts](../web/src/sim/protocol.ts) | message types between page and worker |
| [sim.worker.ts](../web/src/sim/sim.worker.ts) | fetches kernel and disk, creates the driver and runner |
| [client.ts](../web/src/sim/client.ts) | the page's handle on the worker |
| [programs.ts](../web/src/sim/programs.ts), [bytes.ts](../web/src/sim/bytes.ts) | program list, gunzip |
| [main.ts](../web/src/main.ts) | connects the UI to the worker |

The worker sends one output message at a time and waits for an `ack` before the next, at most 256 KB each. The machine pauses when more than 1 MB is waiting. Status is posted about every 100 ms and frames at most about 60 per second.

```mermaid
sequenceDiagram
    participant P as Page
    participant W as Worker
    P->>W: init
    W-->>P: ready
    P->>W: run (names, logs, cores, ram)
    loop while running
        W-->>P: output / frame / status
        P->>W: ack, input, key
    end
    W-->>P: result
```

Every run boots a fresh machine from the same disk image, so nothing a guest writes is kept.

## The page

| Card or control | What it does | Code |
|---|---|---|
| Programs | searchable list from `programs.json` | [picker.ts](../web/src/ui/picker.ts) |
| Run queue | up to 8 programs, kernel logs switch, cores 1-4, Run/Stop/Reset | [controls.ts](../web/src/ui/controls.ts) |
| Banner | animated header that follows the state | [hero.ts](../web/src/ui/hero.ts) |
| Display | the framebuffer on a canvas, shown after the first frame; click it to send keys | [display.ts](../web/src/ui/display.ts), [keymap.ts](../web/src/ui/keymap.ts) |
| Touch controls | direction pad and buttons for touch devices | [touchPad.ts](../web/src/ui/touchPad.ts), [keyLatch.ts](../web/src/ui/keyLatch.ts) |
| Terminal | xterm.js console | [terminal.ts](../web/src/ui/terminal.ts), [lineDiscipline.ts](../web/src/ui/lineDiscipline.ts) |
| Hart strip and status | live state and user/kernel/idle share of each hart, MIPS | [hartStrip.ts](../web/src/ui/hartStrip.ts), [status.ts](../web/src/ui/status.ts) |
| Results | tabs shown after a run | [results.ts](../web/src/ui/results.ts), [tabs.ts](../web/src/ui/tabs.ts) |

The guest does not echo input, so the line discipline edits the line in the page: Backspace, Ctrl-U (erase line), Ctrl-D (send without newline, or end of input on an empty line), Ctrl-C (stop the run). Ctrl/Cmd+Enter starts a run.

Result tabs are listed in [registry.ts](../web/src/views/registry.ts): [CPU share per process](../web/src/views/cpuShare.ts), [machine statistics](../web/src/views/machineStats.ts), [harts](../web/src/views/harts.ts), [kernel log](../web/src/views/kernelLog.ts) and [the text the native binary would print](../web/src/views/cliReport.ts). Their numbers are parsed from that text by [parseStats.ts](../web/src/lib/parseStats.ts).

## Assets

[gen-assets.mjs](../web/scripts/gen-assets.mjs) (`npm run assets`) takes the native build output and writes `web/public/os/`: `kernel.elf`, `disk.img.gz` and `programs.json`. It lists every program in `user/programs/`, and Doom, that has a built ELF. It reads from the source:

* the description, from a `//` comment on the first line,
* the RAM need, from a `// ram: N` line in the first five lines,
* whether the program reads input, and which programs it spawns.

## Build and run

Needs the native toolchain from the [README](../README.md), Emscripten (the version in `web/wasm/EMSDK_VERSION`, with `EMSDK` set or installed in `~/emsdk`) and Node.js.

```bash
bash scripts/fetch_doom.sh      # optional: adds Doom
bash build.sh                   # native simulator, kernel, programs, disk
bash web/wasm/build.sh          # WebAssembly module
cd web
npm ci
npm run assets
npm run dev                     # development server
npm test                        # tests
npm run build                   # type check, then the site in web/dist
npm run preview                 # serve the built site
```

## Tests

The tests are in [web/tests/](../web/tests/) and run with Vitest in Node. They need the wasm module and the native build.

* [web.spec.ts](../web/tests/web.spec.ts) runs cases of [run_tests.sh](../scripts/run_tests.sh) in WebAssembly. [extract-tests.mjs](../web/scripts/extract-tests.mjs) parses the script, so a new plain `run_test` line is picked up.
* [parity.spec.ts](../web/tests/parity.spec.ts) runs the same cases natively and in WebAssembly and requires identical output and process statistics, plus two cases on 4 cores.
* [worker.spec.ts](../web/tests/worker.spec.ts) tests the runner: input, stop, reset, output limits, sleeping, frames, keys.
* The remaining files test UI helpers and parsers.

Cases written differently in the script (framebuffer test, deadlock, sleep, Doom, SMP) are not extracted. The swap counter check of `test16` is a shell array, which the parser does not expand.

## Deployment

[pages.yml](../.github/workflows/pages.yml) runs on pushes and pull requests to `master`, and by hand. It fetches Doom, builds natively and to WebAssembly, generates the assets, runs the tests and builds the site. Only a push or manual run on `master` deploys to GitHub Pages.

## Limits

* No `-persist`, `-shuffle`, `-keys`, `-fbdump`, `-hwlogs` or `-raw` in the browser.
* RAM is chosen from the queued programs' `ram` hints (32 MB for a program without one).
* A program reaches the page only after `bash build.sh` and `npm run assets`.
