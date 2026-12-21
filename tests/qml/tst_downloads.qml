import QtQuick
import QtTest
import "../../src"

Item {
    width: 800
    height: 500
    Downloads { id: shelf; entries: [] }
    TestCase {
        name: "Downloads"
        when: windowShown

        function test_searchNewestFirst() {
            const rows = [
                { origin: "https://a.test", req: { downloadFileName: "Report.pdf" } },
                { origin: "https://b.test", req: { downloadFileName: "report.csv" } }
            ];
            compare(shelf.search(rows, " REPORT ")[0].req.downloadFileName, "report.csv");
            compare(shelf.search(rows, "A.TEST").length, 1);
            compare(shelf.search(rows, "pdf").length, 1);
            compare(shelf.search(rows, "missing").length, 0);
            compare(rows[0].req.downloadFileName, "Report.pdf");
        }

        function test_emptyWindowCanOpenAndClose() {
            shelf.toggle();
            tryCompare(shelf, "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(shelf, "opened", false);
        }
    }
}
