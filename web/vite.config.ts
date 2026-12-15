import { defineConfig, type Plugin } from "vite";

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
    worker: { format: "es", plugins: () => [stubNodeModule] },
});
