import { el } from "../lib/dom";
import type { View } from "./registry";

async function copy(text: string): Promise<void>
{
    try
    {
        await navigator.clipboard.writeText(text);
    }
    catch
    {
        const area = el("textarea");
        area.value = text;
        document.body.append(area);
        area.select();
        document.execCommand("copy");
        area.remove();
    }
}

export const cliReport: View = {
    id: "report",
    title: "CLI report",
    isAvailable: (r) => r.exitReport.length > 0,
    render(result, root)
    {
        const bar = el("div", "report-bar");
        bar.append(el("span", "note", "Same text the native rv32os prints at exit."));
        const button = el("button", "button small", "Copy");
        button.type = "button";
        const live = el("span", "sr-only");
        live.setAttribute("aria-live", "polite");
        let timer = 0;
        button.addEventListener("click", async () =>
        {
            await copy(result.exitReport);
            button.textContent = "Copied";
            live.textContent = "Report copied to clipboard";
            clearTimeout(timer);
            timer = window.setTimeout(() =>
            {
                button.textContent = "Copy";
                live.textContent = "";
            }, 1600);
        });
        bar.append(button, live);
        const pre = el("pre", "report");
        pre.tabIndex = 0;
        pre.textContent = result.exitReport;
        root.append(bar, pre);
    },
};
