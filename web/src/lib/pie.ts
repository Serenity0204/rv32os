// donut geometry; angles run clockwise from 12 o'clock
export const TAU = Math.PI * 2;

export interface Segment
{
    start: number;
    end: number;
    // share of the total before the minimum-size floor
    fraction: number;
    path: string;
}

const n = (v: number) => Number(v.toFixed(3));

export function polar(cx: number, cy: number, r: number, angle: number): [number, number]
{
    return [n(cx + r * Math.sin(angle)), n(cy - r * Math.cos(angle))];
}

// a full turn cannot be one arc, so it becomes two half rings; draw with fill-rule evenodd
export function arcPath(cx: number, cy: number, ro: number, ri: number, a0: number, a1: number): string
{
    if (a1 - a0 >= TAU - 1e-6)
    {
        return `M${cx},${n(cy - ro)}A${ro},${ro} 0 1 1 ${cx},${n(cy + ro)}A${ro},${ro} 0 1 1 ${cx},${n(cy - ro)}Z`
            + `M${cx},${n(cy - ri)}A${ri},${ri} 0 1 0 ${cx},${n(cy + ri)}A${ri},${ri} 0 1 0 ${cx},${n(cy - ri)}Z`;
    }
    const large = a1 - a0 > Math.PI ? 1 : 0;
    const [x0, y0] = polar(cx, cy, ro, a0);
    const [x1, y1] = polar(cx, cy, ro, a1);
    const [x2, y2] = polar(cx, cy, ri, a1);
    const [x3, y3] = polar(cx, cy, ri, a0);
    return `M${x0},${y0}A${ro},${ro} 0 ${large} 1 ${x1},${y1}L${x2},${y2}A${ri},${ri} 0 ${large} 0 ${x3},${y3}Z`;
}

// positive values get at least minFraction of the circle so slivers stay visible
export function sliceFractions(values: number[], minFraction = 0.008): number[]
{
    const total = values.reduce((s, v) => s + Math.max(v, 0), 0);
    if (total <= 0) return values.map(() => 0);
    const floored = values.map((v) => (v > 0 ? Math.max(v / total, minFraction) : 0));
    const sum = floored.reduce((s, v) => s + v, 0);
    return floored.map((v) => v / sum);
}

export function donutSegments(values: number[], cx: number, cy: number, ro: number, ri: number, minFraction = 0.008): Segment[]
{
    const total = values.reduce((s, v) => s + Math.max(v, 0), 0);
    let angle = 0;
    return sliceFractions(values, minFraction).map((f, i) =>
    {
        const start = angle;
        angle += f * TAU;
        return { start, end: angle, fraction: total > 0 ? Math.max(values[i], 0) / total : 0, path: f > 0 ? arcPath(cx, cy, ro, ri, start, angle) : "" };
    });
}
