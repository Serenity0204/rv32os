import { gzipSync } from "node:zlib";
import { describe, expect, it } from "vitest";
import { maybeGunzip } from "../src/sim/bytes";

describe("maybeGunzip", () =>
{
    const plain = new Uint8Array(Array.from({ length: 5000 }, (_, i) => i % 251));
    it("gunzips gzip bytes", async () =>
    {
        expect(await maybeGunzip(new Uint8Array(gzipSync(plain)))).toEqual(plain);
    });
    it("passes already-decompressed bytes through", async () =>
    {
        expect(await maybeGunzip(plain)).toBe(plain);
        const empty = new Uint8Array(0);
        expect(await maybeGunzip(empty)).toBe(empty);
    });
});
