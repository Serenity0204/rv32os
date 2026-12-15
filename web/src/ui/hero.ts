import type { UiState } from "../sim/protocol";

const CX = 300;
const CY = 65;
const HALF = 44;
const PITCH = 15;
const PINS = [-2, -1, 0, 1, 2];

interface Trace { d: string; tier: number; }

// traces are drawn from the pin outward so the pulse travels away from the die
function buildTraces(): Trace[]
{
    const out: Trace[] = [];
    for (const side of [-1, 1])
    {
        for (const k of PINS)
        {
            const y0 = CY + k * PITCH;
            const x0 = CX + side * (HALF + 8);
            const jog = Math.abs(k) * 17;
            const dy = Math.sign(k) * jog;
            const far = CX + side * 900;
            out.push({ d: `M${x0},${y0}h${side * 12}l${side * jog},${dy}H${far}`, tier: 0 });
        }
    }
    for (const side of [-1, 1])
    {
        for (const k of PINS)
        {
            const x0 = CX + k * PITCH;
            const y0 = CY + side * (HALF + 8);
            out.push({ d: `M${x0},${y0}v${side * 8}L${x0 + k * 46},${CY + side * 240}`, tier: 0 });
        }
    }
    out.forEach((t, i) => { t.tier = i % 5 === 0 ? 0 : i % 2 === 0 ? 1 : 2; });
    return out;
}

function buildSvg(): string
{
    const x1 = CX - HALF;
    const y1 = CY - HALF;
    const size = HALF * 2;
    const traces = buildTraces();
    const base = traces.map((t) => `<path d="${t.d}"/>`).join("");
    const pulses = traces.map((t, i) =>
    {
        const d = ((i * 0.37) % 2).toFixed(2);
        const di = ((i * 1.73) % 8).toFixed(2);
        const de = (0.06 * i).toFixed(2);
        return `<path class="p t${t.tier}" pathLength="100" d="${t.d}" style="--d:${d}s;--di:${di}s;--de:${de}s"/>`;
    }).join("");
    const pins: string[] = [];
    for (const k of PINS)
    {
        const o = k * PITCH;
        pins.push(`M${x1 - 8},${CY + o}h8M${x1 + size},${CY + o}h8M${CX + o},${y1 - 8}v8M${CX + o},${y1 + size}v8`);
    }
    return `<svg viewBox="0 0 600 130" preserveAspectRatio="xMidYMid meet" focusable="false">
<defs>
<linearGradient id="hg-edge" x1="0" y1="0" x2="1" y2="1"><stop offset="0" class="g1"/><stop offset="1" class="g2"/></linearGradient>
<linearGradient id="hg-die" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#16213a"/><stop offset="1" stop-color="#0b1222"/></linearGradient>
<linearGradient id="hg-text" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#e6ebf5"/><stop offset="1" stop-color="#93a0bb"/></linearGradient>
<linearGradient id="hg-scan" x1="0" y1="0" x2="0" y2="1"><stop offset="0" class="g1" stop-opacity="0"/><stop offset="0.5" class="g1" stop-opacity="0.5"/><stop offset="1" class="g1" stop-opacity="0"/></linearGradient>
<radialGradient id="hg-core"><stop offset="0" class="g1" stop-opacity="0.9"/><stop offset="0.55" class="g2" stop-opacity="0.28"/><stop offset="1" class="g2" stop-opacity="0"/></radialGradient>
<pattern id="hg-grid" width="8" height="8" patternUnits="userSpaceOnUse"><path d="M8,0H0V8" fill="none" stroke="#2c3a5a" stroke-width="0.5"/></pattern>
<linearGradient id="hg-vf" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#000"/><stop offset="0.2" stop-color="#fff"/><stop offset="0.8" stop-color="#fff"/><stop offset="1" stop-color="#000"/></linearGradient>
<mask id="hg-fade" maskUnits="userSpaceOnUse" x="-1000" y="0" width="2600" height="130"><rect x="-1000" y="0" width="2600" height="130" fill="url(#hg-vf)"/></mask>
<clipPath id="hg-clip"><rect x="${x1 + 8}" y="${y1 + 8}" width="${size - 16}" height="${size - 16}" rx="6"/></clipPath>
</defs>
<g mask="url(#hg-fade)"><g class="traces">${base}</g>
<g class="pulses">${pulses}</g></g>
<path class="pins" d="${pins.join("")}"/>
<rect x="${x1}" y="${y1}" width="${size}" height="${size}" rx="12" fill="#0d1526" stroke="url(#hg-edge)" stroke-width="1.5"/>
<rect x="${x1 + 8}" y="${y1 + 8}" width="${size - 16}" height="${size - 16}" rx="6" fill="url(#hg-die)" stroke="#2c3a5a" stroke-width="0.8"/>
<rect class="grid" x="${x1 + 8}" y="${y1 + 8}" width="${size - 16}" height="${size - 16}" rx="6" fill="url(#hg-grid)"/>
<circle class="core" cx="${CX}" cy="${CY}" r="34" fill="url(#hg-core)"/>
<g clip-path="url(#hg-clip)"><rect class="scan" x="${x1 + 8}" y="${y1 + 4}" width="${size - 16}" height="14" fill="url(#hg-scan)"/></g>
<text x="${CX}" y="${CY + 7.8}" text-anchor="middle" class="engrave-shadow">RV32</text>
<text x="${CX}" y="${CY + 7}" text-anchor="middle" class="engrave" fill="url(#hg-text)">RV32</text>
<circle cx="${x1 + 14}" cy="${y1 + 14}" r="1.8" class="mark"/>
</svg>`;
}

export class Hero
{
    constructor(private el: HTMLElement)
    {
        el.innerHTML = `<div class="hero-art"><div class="hero-glow"></div>${buildSvg()}</div>`
            + `<div class="hero-word">rv32os</div>`
            + `<p class="hero-tag">RV32IM · Sv32 paging · M/U-mode kernel · on a WebAssembly machine</p>`
            + `<div class="hero-sweep"></div>`;
        this.set("loading");
    }

    set(state: UiState): void
    {
        this.el.dataset.state = state;
    }
}
