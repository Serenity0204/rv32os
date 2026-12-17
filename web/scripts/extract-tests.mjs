// parses scripts/run_tests.sh into the JSON the web tests consume
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..", "..");

function tokenize(text)
{
    const words = [];
    const re = /"((?:[^"\\]|\\.)*)"|(\S+)/gs;
    let m;
    while ((m = re.exec(text)) !== null) words.push(m[1] !== undefined ? m[1].replace(/\\(["\\$`])/g, "$1") : m[2]);
    return words;
}

export function extractTests(scriptPath = join(root, "scripts", "run_tests.sh"))
{
    const src = readFileSync(scriptPath, "utf8");

    const globalMatch = src.match(/^GLOBAL_SPECS=\((.*)\)$/m);
    const globalSpecs = tokenize(globalMatch[1]);

    // join the backslash continued lines of every run_test call
    const flat = src.replace(/\\\n\s*/g, " ");
    const tests = [];
    for (const line of flat.split("\n"))
    {
        if (!line.startsWith("run_test ")) continue;
        const words = tokenize(line.slice("run_test ".length));
        const [name, timeout, input, elfs, ...specs] = words;
        tests.push({
            name,
            timeoutSeconds: Number(timeout),
            // run_tests.sh: non-empty -> printf '%s\n' input, empty -> EOF at once
            input: input === "" ? null : input + "\n",
            // a ';' splits the entries instead of spaces, so an entry can carry arguments
            programs: (elfs.includes(";") ? elfs.split(";") : elfs.split(/\s+/)).filter(Boolean),
            specs: specs.map((s) => ({ kind: s[0], text: s.slice(1) })),
        });
    }

    // run_stdin_test: the scenario is spelled out in the function body
    const stdinBody = src.match(/run_stdin_test\(\) \{([\s\S]*?)\n\}/)[1];
    const limit = Number(stdinBody.match(/local limit=(\d+)/)[1]);
    const elfs = stdinBody.match(/\$BIN (.*?) -logs(?: \$CORES_ARG)?(?: \$RUN_ARGS)? < "\$fifo"/)[1].split(/\s+/);
    const finalSpecs = tokenize(stdinBody.match(/check_test "\$name" "\$limit" "\$out" "\$status" "\$elapsed" "\$reasons" \\\n([\s\S]*?)$/)[1].replace(/\\\n/g, " "));
    const waitFor = stdinBody.match(/grep -qF "([^"]+)" "\$out"/)[1];
    const absentBefore = stdinBody.match(/grep -qF "([^"]+)" "\$out" && reasons/)[1];
    const sent = stdinBody.match(/printf '([^']*)' >&3/)[1].replace(/\\n/g, "\n");
    const stdinIdle = {
        name: stdinBody.match(/local name="([^"]+)"/)[1],
        timeoutSeconds: limit,
        programs: elfs,
        waitFor,
        absentBefore,
        sendAfter: sent,
        specs: finalSpecs.map((s) => ({ kind: s[0], text: s.slice(1) })),
    };

    return { globalSpecs: globalSpecs.map((s) => ({ kind: s[0], text: s.slice(1) })), tests, stdinIdle };
}

if (process.argv[1] === fileURLToPath(import.meta.url))
{
    console.log(JSON.stringify(extractTests(), null, 2));
}
