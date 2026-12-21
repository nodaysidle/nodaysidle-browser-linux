import QtQuick
import QtTest
import QtWebEngine
import "../../src"

Item {
    width: 720
    height: 480
    QtObject {
        id: fake
        property int state: WebEngineWebAuthUxRequest.WebAuthUxState.NotStarted
        property string relyingPartyId: "example.test"
        property var userNames: ["alice", "bob"]
        property var pinRequest: ({ reason: WebEngineWebAuthUxRequest.PinEntryReason.Challenge,
                                    error: WebEngineWebAuthUxRequest.PinEntryError.NoError, minPinLength: 4 })
        property int cancellations: 0
        property int submittedLength: 0
        function cancel() { cancellations++; }
        function setPin(value) { submittedLength = value.length; }
    }
    SecurityKeyPrompt { id: prompt }

    TestCase {
        name: "SecurityKey"
        when: windowShown
        function init() {
            fake.cancellations = 0;
            fake.submittedLength = 0;
            fake.state = WebEngineWebAuthUxRequest.WebAuthUxState.Discovery;
            prompt.begin(fake);
            tryCompare(prompt, "opened", true);
        }
        function cleanup() {
            prompt.cancel();
        }
        function test_escapeCancelsOnce() {
            keyClick(Qt.Key_Escape);
            tryCompare(prompt, "visible", false);
            compare(fake.cancellations, 1);
            compare(prompt.request, null);
        }
        function test_accountPinAndCompletion() {
            fake.state = WebEngineWebAuthUxRequest.WebAuthUxState.SelectAccount;
            verify(prompt.choosing);
            fake.state = WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin;
            verify(prompt.collecting);
            const field = findChild(prompt.contentItem, "securityKeyPin");
            verify(field !== null);
            tryCompare(field, "activeFocus", true);
            keyClick(Qt.Key_1);
            keyClick(Qt.Key_2);
            keyClick(Qt.Key_3);
            keyClick(Qt.Key_4);
            compare(field.length, 4);
            keyClick(Qt.Key_Return);
            compare(fake.submittedLength, 4);
            fake.state = WebEngineWebAuthUxRequest.WebAuthUxState.Completed;
            tryCompare(prompt, "visible", false);
            compare(prompt.request, null);
            compare(fake.cancellations, 0);
        }
    }
}
