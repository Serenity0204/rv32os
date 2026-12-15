declare module "*/rv32os.mjs"
{
    import type { Rv32osModule } from "./sim/driver";
    const create: (options?: { locateFile?: (path: string) => string }) => Promise<Rv32osModule>;
    export default create;
}

declare module "*.wasm?url"
{
    const url: string;
    export default url;
}
