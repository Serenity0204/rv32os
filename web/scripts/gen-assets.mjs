// writes kernel.elf, disk.img.gz and programs.json into public/os/ from the native build
import { existsSync, mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { gzipSync } from "node:zlib";

const root = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const out = join(root, "web", "public", "os");

const INTERACTIVE = /\b(?:getline|getchar)\s*\(|\bread\s*\(\s*(?:STDIN|STDIN_FILENO|0)\b/;
const SPAWN = /create_process\(\s*"(?:programs\/)?([^"\\]+?)(?:\.elf)?"/g;

function need(path)
{
    if (!existsSync(path))
    {
        console.error(`missing ${path}; run \`bash build.sh\` first`);
        process.exit(1);
    }
    return path;
}

function describe(source)
{
    const first = source.split("\n", 1)[0];
    const m = /^\/\/\s*(.*\S)\s*$/.exec(first);
    return m ? m[1] : "";
}

function ramOf(source)
{
    const m = /^\/\/\s*ram:\s*(\d+)\s*$/m.exec(source.split("\n", 5).join("\n"));
    return m ? Number(m[1]) : null;
}

function programs()
{
    const dir = join(root, "user", "programs");
    const sources = readdirSync(dir)
        .filter((f) => f.endsWith(".c"))
        .map((f) => [f.slice(0, -2), join(dir, f)]);
    sources.push(["doom", join(root, "user", "doom", "doomgeneric_rv32os.c")]); // built only after scripts/fetch_doom.sh
    const list = [];
    for (const [name, file] of sources)
    {
        const elf = join(root, "programs", `${name}.elf`);
        if (!existsSync(elf))
        {
            console.warn(`skipping ${name}: programs/${name}.elf not built`);
            continue;
        }
        const source = readFileSync(file, "utf8");
        const ram = ramOf(source);
        list.push({
            name,
            path: `programs/${name}.elf`,
            size: statSync(elf).size,
            description: describe(source),
            interactive: INTERACTIVE.test(source),
            spawns: [...new Set([...source.matchAll(SPAWN)].map((m) => m[1]))],
            ...(ram === null ? {} : { ram }),
        });
    }
    return list.sort((a, b) => a.name.localeCompare(b.name, "en", { numeric: true }));
}

mkdirSync(out, { recursive: true });
const kernel = readFileSync(need(join(root, "build", "kernel.elf")));
const disk = readFileSync(need(join(root, "build", "disk.img")));
writeFileSync(join(out, "kernel.elf"), kernel);
writeFileSync(join(out, "disk.img.gz"), gzipSync(disk, { level: 9 }));
const list = programs();
writeFileSync(join(out, "programs.json"), JSON.stringify(list, null, 2) + "\n");
console.log(`assets: kernel ${kernel.length} B, disk.img.gz, ${list.length} programs`);
