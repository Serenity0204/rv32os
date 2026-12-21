// browser key events to guest key codes; mirrors Display.cpp mapKey
const KEY_BACKSPACE = 8;
const KEY_TAB = 9;
export const KEY_ENTER = 13;
export const KEY_ESCAPE = 27;
export const KEY_UP = 0x80;
export const KEY_DOWN = 0x81;
export const KEY_LEFT = 0x82;
export const KEY_RIGHT = 0x83;
export const KEY_CTRL = 0x84;
export const KEY_SHIFT = 0x85;
export const KEY_ALT = 0x86;
const KEY_F1 = 0x90;

// physical keys, so Shift does not change the code
const PUNCTUATION: Record<string, string> = {
    Space: " ",
    Minus: "-",
    Equal: "=",
    BracketLeft: "[",
    BracketRight: "]",
    Backslash: "\\",
    Semicolon: ";",
    Quote: "'",
    Backquote: "`",
    Comma: ",",
    Period: ".",
    Slash: "/",
};

const SPECIAL: Record<string, number> = {
    Enter: KEY_ENTER,
    NumpadEnter: KEY_ENTER,
    Escape: KEY_ESCAPE,
    Tab: KEY_TAB,
    Backspace: KEY_BACKSPACE,
    ArrowUp: KEY_UP,
    ArrowDown: KEY_DOWN,
    ArrowLeft: KEY_LEFT,
    ArrowRight: KEY_RIGHT,
    ControlLeft: KEY_CTRL,
    ControlRight: KEY_CTRL,
    ShiftLeft: KEY_SHIFT,
    ShiftRight: KEY_SHIFT,
    AltLeft: KEY_ALT,
    AltRight: KEY_ALT,
};

// 0 for keys the guest does not know
export function guestKey(e: { code: string; key: string }): number
{
    const special = SPECIAL[e.code];
    if (special !== undefined) return special;
    const fn = /^F(\d+)$/.exec(e.code);
    if (fn && +fn[1] >= 1 && +fn[1] <= 12) return KEY_F1 + +fn[1] - 1;
    const letter = /^Key([A-Z])$/.exec(e.code);
    if (letter) return letter[1].toLowerCase().charCodeAt(0);
    const digit = /^Digit(\d)$/.exec(e.code);
    if (digit) return digit[1].charCodeAt(0);
    const punct = PUNCTUATION[e.code];
    if (punct) return punct.charCodeAt(0);
    return 0;
}
