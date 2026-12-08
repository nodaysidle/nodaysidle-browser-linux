.pragma library

// Text a page chose, made safe to show in the browser's own labels.

// C0/C1 controls, the soft hyphen, bidi controls (LRM, RLM, ALM, embeddings, overrides,
// isolates), zero-width and other invisible format characters, Hangul fillers, variation
// selectors and the byte-order mark. A page can use them to make a name read as something else:
// "photo_<RLO>gpj.exe" is shown as "photo_exe.jpg".
const INVISIBLE = /[\u0000-\u001f\u007f-\u009f\u00ad\u061c\u115f\u1160\u17b4\u17b5\u180b-\u180f\u200b-\u200f\u202a-\u202e\u2060-\u206f\u3164\ufe00-\ufe0f\ufeff\uffa0\ufff0-\ufff8]/g;

// Each invisible character becomes a visible U+FFFD, and runs of blank space become one space,
// so padding cannot push the real ending out of a label.
function cleanLabel(text) {
    return String(text === undefined || text === null ? "" : text)
        .replace(INVISIBLE, "\ufffd")
        .replace(/\s+/g, " ")
        .trim();
}

// A downloaded file's name for the shelf. The caller shows it left to right and elided in the
// middle, so the real ending stays on screen.
function displayFileName(name) {
    const clean = cleanLabel(name);
    return clean.length > 0 ? clean : "download";
}
