import type { Plugin } from "vite";
import { defineConfig } from "vitest/config";

// the Emscripten glue imports node:module on a Node-only path; keep it out of the browser build
const stubNodeModule: Plugin = {
    name: "stub-node-module",
    enforce: "pre",
    resolveId: (id) => (id === "node:module" ? "\0node-module-stub" : null),
    load: (id) => (id === "\0node-module-stub" ? "export const createRequire = undefined;" : null),
};

export default defineConfig({
    base: "./",
    plugins: [stubNodeModule],
    build: { target: "es2022", assetsInlineLimit: 0 },
    // CI machines are slower than a laptop; the default 5 s is tight for the worker tests
    test: { testTimeout: 30000 },
    worker: { format: "es", plugins: () => [stubNodeModule] },
});
