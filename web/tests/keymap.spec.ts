import { describe, expect, it } from "vitest";
import { guestKey } from "../src/ui/keymap";

const key = (code: string, k = "") => guestKey({ code, key: k });

describe("guestKey", () =>
{
    it("maps letters and digits to unshifted ASCII", () =>
    {
        expect(key("KeyA", "A")).toBe(97);
        expect(key("Digit1", "!")).toBe(49);
        expect(key("Space", " ")).toBe(32);
        expect(key("Slash", "?")).toBe(47);
    });

    it("maps specials", () =>
    {
        expect(key("ArrowUp")).toBe(0x80);
        expect(key("Enter")).toBe(13);
        expect(key("Escape")).toBe(27);
        expect(key("Backspace")).toBe(8);
        expect(key("F1")).toBe(0x90);
        expect(key("F12")).toBe(0x9b);
        expect(key("ShiftRight")).toBe(0x85);
        expect(key("ControlLeft")).toBe(0x84);
        expect(key("AltLeft")).toBe(0x86);
    });

    it("ignores unknown keys", () =>
    {
        expect(key("F13")).toBe(0);
        expect(key("MetaLeft")).toBe(0);
    });
});
