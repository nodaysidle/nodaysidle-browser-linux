import QtQuick
import QtTest
import "../../src/safetext.js" as SafeText

// Names a page chooses for a download, as the shelf shows them.
TestCase {
    name: "SafeText"

    function test_rightToLeftOverrideIsVisible() {
        // "photo_<RLO>gpj.exe" would read as "photo_exe.jpg".
        const shown = SafeText.displayFileName("photo_\u202egpj.exe");
        compare(shown, "photo_\ufffdgpj.exe");
        verify(shown.endsWith(".exe"));
    }

    function test_everyBidiAndInvisibleControlIsReplaced() {
        const controls = ["\u200e", "\u200f", "\u061c", "\u202a", "\u202b", "\u202c", "\u202d",
                          "\u2066", "\u2067", "\u2068", "\u2069", "\u200b", "\u200d", "\u2060",
                          "\ufeff", "\u00ad", "\u0000", "\u001b", "\u0085", "\u3164"];
        for (const c of controls) {
            const shown = SafeText.displayFileName("a" + c + "b.desktop");
            compare(shown, "a\ufffdb.desktop", "U+" + c.charCodeAt(0).toString(16));
        }
    }

    function test_paddingCannotHideTheEnding() {
        compare(SafeText.displayFileName("invoice.pdf" + " ".repeat(200) + ".desktop"), "invoice.pdf .desktop");
        compare(SafeText.displayFileName("a\u3000\u2003\u00a0b.sh"), "a b.sh");
        compare(SafeText.displayFileName("line\nbreak.sh"), "line\ufffdbreak.sh");
    }

    function test_ordinaryNamesAreUnchanged() {
        compare(SafeText.displayFileName("Report 2026 (final).pdf"), "Report 2026 (final).pdf");
        compare(SafeText.displayFileName("שלום.txt"), "שלום.txt");
        compare(SafeText.displayFileName("日本語.zip"), "日本語.zip");
    }

    function test_emptyNameGetsAPlaceholder() {
        compare(SafeText.displayFileName(""), "download");
        compare(SafeText.displayFileName(undefined), "download");
        compare(SafeText.displayFileName("\u202e   "), "\ufffd");
    }

    function test_cleanLabelKeepsText() {
        compare(SafeText.cleanLabel("https://example.com/a?b=c"), "https://example.com/a?b=c");
        compare(SafeText.cleanLabel(null), "");
    }
}
