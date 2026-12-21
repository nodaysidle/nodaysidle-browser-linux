import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtWebEngine
import "safetext.js" as SafeText

// The engine owns the request. The PIN goes directly to that request and is
// cleared on every transition, including cancellation and tab switches.
Popup {
    id: prompt
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(440, parent ? parent.width - 24 : 440)
    modal: true
    focus: true
    padding: 18
    closePolicy: Popup.CloseOnEscape
    property var request: null
    readonly property var states: WebEngineWebAuthUxRequest.WebAuthUxState
    readonly property int stage: request ? request.state : states.NotStarted
    readonly property bool collecting: stage === states.CollectPin
    readonly property bool choosing: stage === states.SelectAccount
    readonly property bool failed: stage === states.RequestFailed
    readonly property bool setting: collecting && request.pinRequest.reason !== WebEngineWebAuthUxRequest.PinEntryReason.Challenge

    function begin(next) {
        if (request && request !== next)
            cancel();
        request = next;
        updatePrompt();
    }

    function cancel() {
        const previous = request;
        request = null;
        if (previous)
            previous.cancel();
        close();
    }

    function updatePrompt() {
        pin.clear();
        repeatPin.clear();
        if (!request || request.state === states.Cancelled || request.state === states.Completed) {
            request = null;
            close();
            return;
        }
        open();
        // Visibility bindings on the fields settle after stateChanged returns.
        Qt.callLater(focusStep);
    }

    function focusStep() {
        if (visible && request) {
            if (collecting)
                pin.forceActiveFocus();
            else
                cancelButton.forceActiveFocus();
        }
    }

    function submit() {
        if (!collecting || !proceed.enabled)
            return;
        const value = pin.text;
        pin.clear();
        repeatPin.clear();
        request.setPin(value);
    }

    Connections {
        target: prompt.request
        function onStateChanged() { prompt.updatePrompt(); }
    }
    onRequestChanged: if (!request) close()
    onClosed: {
        pin.clear();
        repeatPin.clear();
        if (request)
            cancel();
    }
    background: Rectangle {
        color: theme.chrome
        radius: Math.min(10, theme.radius)
        border.color: theme.line
    }
    contentItem: ColumnLayout {
        spacing: 12
        Text {
            Layout.fillWidth: true
            color: theme.textStrong
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            text: "Security key · " + (prompt.request ? SafeText.cleanLabel(prompt.request.relyingPartyId) : "")
            font.pixelSize: 16
        }
        Text {
            Layout.fillWidth: true
            color: theme.text
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: {
                if (prompt.failed)
                    return "The key could not complete sign-in. Try again or choose another sign-in method on the site.";
                if (prompt.choosing)
                    return "Select an account to continue.";
                if (prompt.collecting) {
                    const info = prompt.request.pinRequest;
                    const error = info.error === WebEngineWebAuthUxRequest.PinEntryError.WrongPin
                        ? "Wrong PIN. Attempts remaining: " + info.remainingAttempts + ". " : "";
                    return error + (prompt.setting ? "Choose a new security key PIN." : "Enter your security key PIN.");
                }
                return "Connect your security key and touch it when prompted.";
            }
        }
        ComboBox {
            id: accounts
            Layout.fillWidth: true
            visible: prompt.choosing
            model: prompt.choosing ? prompt.request.userNames : []
            currentIndex: -1
            displayText: currentIndex < 0 ? "Choose account" : SafeText.cleanLabel(currentText)
            Accessible.name: "Security key account"
        }
        TextField {
            id: pin
            objectName: "securityKeyPin"
            Layout.fillWidth: true
            visible: prompt.collecting
            echoMode: TextInput.Password
            placeholderText: "Security key PIN"
            Accessible.name: placeholderText
            onAccepted: prompt.setting ? repeatPin.forceActiveFocus() : prompt.submit()
        }
        TextField {
            id: repeatPin
            Layout.fillWidth: true
            visible: prompt.setting
            echoMode: TextInput.Password
            placeholderText: "Confirm new PIN"
            Accessible.name: placeholderText
            onAccepted: prompt.submit()
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            IconButton {
                id: cancelButton
                label: "Cancel"
                onClicked: prompt.cancel()
            }
            IconButton {
                id: proceed
                visible: prompt.failed || prompt.choosing || prompt.collecting
                enabled: prompt.failed || (prompt.choosing && accounts.currentIndex >= 0)
                    || (prompt.collecting && pin.length > 0
                        && (!prompt.setting || (pin.length >= prompt.request.pinRequest.minPinLength && pin.text === repeatPin.text)))
                label: prompt.failed ? "Retry" : "Continue"
                active: true
                onClicked: {
                    if (prompt.failed)
                        prompt.request.retry();
                    else if (prompt.choosing)
                        prompt.request.setSelectedAccount(accounts.currentText);
                    else
                        prompt.submit();
                }
            }
        }
    }
}
