import { describe, expect, it } from "vitest";
import { arcPath, donutSegments, polar, sliceFractions, TAU } from "../src/lib/pie";

describe("pie", () =>
{
    it("polar starts at 12 o'clock and runs clockwise", () =>
    {
        expect(polar(100, 100, 50, 0)).toEqual([100, 50]);
        expect(polar(100, 100, 50, Math.PI / 2)).toEqual([150, 100]);
    });
    it("segments are contiguous and cover the circle", () =>
    {
        const segs = donutSegments([50, 30, 20], 100, 100, 90, 60);
        expect(segs[0].start).toBe(0);
        expect(segs[2].end).toBeCloseTo(TAU, 9);
        for (let i = 1; i < segs.length; ++i) expect(segs[i].start).toBeCloseTo(segs[i - 1].end, 9);
        expect(segs[0].end - segs[0].start).toBeCloseTo(TAU / 2, 9);
    });
    it("a single value is a full ring", () =>
    {
        const [seg] = donutSegments([7], 100, 100, 90, 60);
        expect(seg.path.match(/M/g)).toHaveLength(2);
        expect(seg.path).toBe(arcPath(100, 100, 90, 60, 0, TAU));
    });
    it("large arcs set the large-arc flag", () =>
    {
        expect(arcPath(0, 0, 10, 5, 0, Math.PI * 1.5)).toContain(" 0 1 1 ");
        expect(arcPath(0, 0, 10, 5, 0, Math.PI / 2)).toContain(" 0 0 1 ");
    });
    it("slivers get a minimum size without breaking the total", () =>
    {
        const f = sliceFractions([99.9, 0.1], 0.01);
        expect(f[1]).toBeGreaterThan(0.0095);
        expect(f[0] + f[1]).toBeCloseTo(1, 12);
    });
    it("zero and empty input draw nothing", () =>
    {
        expect(donutSegments([], 0, 0, 10, 5)).toEqual([]);
        expect(donutSegments([0, 0], 0, 0, 10, 5).map((s) => s.path)).toEqual(["", ""]);
        expect(donutSegments([0, 4], 0, 0, 10, 5)[0].path).toBe("");
    });
});
