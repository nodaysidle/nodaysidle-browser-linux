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

    function test_mailAndPhoneLinksGiveTheirAddress() {
        compare(SafeText.contactFromLink("mailto:alice@example.com"), { kind: "email", text: "alice@example.com" });
        compare(SafeText.contactFromLink("MAILTO:alice@example.com?subject=Hi&body=x"), { kind: "email", text: "alice@example.com" });
        compare(SafeText.contactFromLink("mailto:a%40b.example,%20c@d.example"), { kind: "email", text: "a@b.example, c@d.example" });
        compare(SafeText.contactFromLink("tel:+1-555-0100"), { kind: "phone", text: "+1-555-0100" });
        compare(SafeText.contactFromLink("tel:%2B44%2020%207946%200000"), { kind: "phone", text: "+44 20 7946 0000" });
    }

    function test_noControlCharacterReachesTheClipboard() {
        // Decoding would put a line break (or a bidi override) on the clipboard: keep the escapes.
        compare(SafeText.contactFromLink("mailto:a@b.example%0Arm%20-rf%20~").text, "a@b.example%0Arm%20-rf%20~");
        compare(SafeText.contactFromLink("tel:123%E2%80%AE456").text, "123%E2%80%AE456");
        compare(SafeText.contactFromLink("mailto:%E0%A4%A").text, "%E0%A4%A", "a broken escape is copied as it is");
    }

    function test_otherLinksHaveNoContact() {
        compare(SafeText.contactFromLink("https://example.com/"), null);
        compare(SafeText.contactFromLink("javascript:alert(1)"), null);
        compare(SafeText.contactFromLink("data:text/plain,mailto:x@y"), null);
        compare(SafeText.contactFromLink("mailto:?subject=empty"), null);
        compare(SafeText.contactFromLink(""), null);
    }

    function test_cleanLabelKeepsText() {
        compare(SafeText.cleanLabel("https://example.com/a?b=c"), "https://example.com/a?b=c");
        compare(SafeText.cleanLabel(null), "");
    }
}
