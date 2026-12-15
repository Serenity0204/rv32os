import { describe, expect, it } from "vitest";
import { LineDiscipline } from "../src/ui/lineDiscipline";

describe("LineDiscipline", () =>
{
    it("echoes and sends a line on Enter", () =>
    {
        const ld = new LineDiscipline();
        expect(ld.feed("hi")).toMatchObject({ echo: "hi", send: [] });
        expect(ld.feed("\r")).toMatchObject({ echo: "\r\n", send: ["hi\n"] });
    });

    it("erases with backspace and DEL", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("abc");
        expect(ld.feed("\x7f").echo).toBe("\b \b");
        expect(ld.feed("\b").echo).toBe("\b \b");
        expect(ld.feed("\r").send).toEqual(["a\n"]);
    });

    it("ignores backspace on an empty line", () =>
    {
        expect(new LineDiscipline().feed("\x7f").echo).toBe("");
    });

    it("kills the line with Ctrl-U", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("abc");
        expect(ld.feed("\x15").echo).toBe("\b \b\b \b\b \b");
        expect(ld.feed("\r").send).toEqual(["\n"]);
    });

    it("sends pasted lines one by one", () =>
    {
        const ld = new LineDiscipline();
        const fx = ld.feed("one\rtwo\r\nthree");
        expect(fx.send).toEqual(["one\n", "two\n"]);
        expect(fx.echo).toBe("one\r\ntwo\r\nthree");
        expect(ld.feed("\r").send).toEqual(["three\n"]);
    });

    it("Ctrl-D on an empty line is EOF and locks input", () =>
    {
        const ld = new LineDiscipline();
        expect(ld.feed("\x04").eof).toBe(true);
        expect(ld.isLocked).toBe(true);
        expect(ld.feed("abc\r")).toMatchObject({ echo: "", send: [] });
        ld.reset();
        expect(ld.feed("a").echo).toBe("a");
    });

    it("Ctrl-D mid-line sends the partial line without a newline", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("abc");
        const fx = ld.feed("\x04");
        expect(fx).toMatchObject({ send: ["abc"], eof: false });
        expect(ld.isLocked).toBe(false);
        expect(ld.feed("\r").send).toEqual(["\n"]);
    });

    it("Ctrl-C interrupts and drops the line", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("abc");
        expect(ld.feed("\x03")).toMatchObject({ interrupt: true, echo: "^C" });
        expect(ld.feed("\r").send).toEqual(["\n"]);
    });

    it("still interrupts after EOF", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("\x04");
        expect(ld.feed("\x03").interrupt).toBe(true);
    });

    it("ignores escape sequences such as arrow keys", () =>
    {
        const ld = new LineDiscipline();
        const fx = ld.feed("a\x1b[Ab\x1b[1;5Cc\r");
        expect(fx.send).toEqual(["abc\n"]);
    });

    it("handles non-ASCII characters", () =>
    {
        const ld = new LineDiscipline();
        ld.feed("é猫");
        expect(ld.feed("\x7f").echo).toBe("\b \b");
        expect(ld.feed("\r").send).toEqual(["é\n"]);
    });
});
