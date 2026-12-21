import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { KeyLatch, padKeys, RELEASE_TIMEOUT_MS } from "../src/ui/keyLatch";
import { KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP } from "../src/ui/keymap";

describe("KeyLatch", () =>
{
    let sent: [number, boolean][];
    let latch: KeyLatch;

    beforeEach(() =>
    {
        vi.useFakeTimers();
        sent = [];
        latch = new KeyLatch((code, pressed) => sent.push([code, pressed]));
    });

    afterEach(() =>
    {
        vi.useRealTimers();
    });

    it("releases a short tap on the 2nd frame", () =>
    {
        latch.press(1);
        latch.release(1);
        latch.frame();
        expect(sent).toEqual([[1, true]]);
        latch.frame();
        expect(sent).toEqual([[1, true], [1, false]]);
    });

    it("releases a long hold immediately", () =>
    {
        latch.press(1);
        latch.frame();
        latch.frame();
        latch.release(1);
        expect(sent).toEqual([[1, true], [1, false]]);
        expect(vi.getTimerCount()).toBe(0);
    });

    it("releases after a timeout if no frames come", () =>
    {
        latch.press(1);
        latch.release(1);
        vi.advanceTimersByTime(RELEASE_TIMEOUT_MS - 1);
        expect(sent).toEqual([[1, true]]);
        vi.advanceTimersByTime(1);
        expect(sent).toEqual([[1, true], [1, false]]);
    });

    it("does not release twice", () =>
    {
        latch.press(1);
        latch.release(1);
        latch.release(1);
        latch.frame();
        latch.frame();
        latch.release(1);
        vi.advanceTimersByTime(RELEASE_TIMEOUT_MS);
        expect(sent).toEqual([[1, true], [1, false]]);
        expect(vi.getTimerCount()).toBe(0);
    });

    it("sends both taps of a double tap", () =>
    {
        latch.press(1);
        latch.release(1);
        latch.press(1);
        expect(sent).toEqual([[1, true], [1, false], [1, true]]);
        expect(vi.getTimerCount()).toBe(0);
        latch.frame();
        latch.release(1);
        expect(sent).toHaveLength(3);
        latch.frame();
        expect(sent).toEqual([[1, true], [1, false], [1, true], [1, false]]);
    });

    it("ignores a repeated press", () =>
    {
        latch.press(1);
        latch.press(1);
        expect(sent).toEqual([[1, true]]);
    });

    it("keeps keys independent", () =>
    {
        latch.press(1);
        latch.frame();
        latch.frame();
        latch.press(2);
        latch.release(2);
        latch.release(1);
        expect(sent).toEqual([[1, true], [2, true], [1, false]]);
        latch.frame();
        latch.frame();
        expect(sent).toEqual([[1, true], [2, true], [1, false], [2, false]]);
    });

    it("releaseAll sends held and pending keys once", () =>
    {
        latch.press(1);
        latch.press(2);
        latch.release(2);
        latch.releaseAll();
        latch.releaseAll();
        latch.release(1);
        latch.frame();
        latch.frame();
        expect(sent).toEqual([[1, true], [2, true], [1, false], [2, false]]);
        expect(vi.getTimerCount()).toBe(0);
    });
});

describe("padKeys", () =>
{
    it("maps 8 directions", () =>
    {
        expect(padKeys(50, 0, 100)).toEqual([KEY_RIGHT]);
        expect(padKeys(50, 50, 100)).toEqual([KEY_DOWN, KEY_RIGHT]);
        expect(padKeys(0, 50, 100)).toEqual([KEY_DOWN]);
        expect(padKeys(-50, 50, 100)).toEqual([KEY_DOWN, KEY_LEFT]);
        expect(padKeys(-50, 0, 100)).toEqual([KEY_LEFT]);
        expect(padKeys(-50, -50, 100)).toEqual([KEY_UP, KEY_LEFT]);
        expect(padKeys(0, -50, 100)).toEqual([KEY_UP]);
        expect(padKeys(50, -50, 100)).toEqual([KEY_UP, KEY_RIGHT]);
    });

    it("splits sectors at 22.5 degrees", () =>
    {
        expect(padKeys(100, 40, 100)).toEqual([KEY_RIGHT]);
        expect(padKeys(100, 43, 100)).toEqual([KEY_DOWN, KEY_RIGHT]);
    });

    it("has a dead zone", () =>
    {
        expect(padKeys(0, 0, 100)).toEqual([]);
        expect(padKeys(17, 17, 100)).toEqual([]);
        expect(padKeys(25, 0, 100)).toEqual([KEY_RIGHT]);
    });

    it("counts touches beyond the radius", () =>
    {
        expect(padKeys(0, -500, 100)).toEqual([KEY_UP]);
        expect(padKeys(-300, 300, 100)).toEqual([KEY_DOWN, KEY_LEFT]);
    });
});
