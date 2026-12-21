import QtQuick
import QtQuick.Layouts
import QtWebEngine
import "safetext.js" as SafeText

Rectangle {
    id: dlRow
    required property var modelData
    implicitHeight: 40
    signal dismissed()
    property bool managed: false
    readonly property int cornerRadius: Math.min(theme.radius, 8)

    function formatBytes(bytes) {
        if (!bytes || bytes <= 0)
            return "unknown size";
        if (bytes < 1024)
            return bytes + " B";
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB";
        if (bytes < 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024)).toFixed(1) + " MB";
        return (bytes / (1024 * 1024 * 1024)).toFixed(2) + " GB";
    }

    function acceptDownload(item) {
        item.req.downloadDirectory = backend.downloadDir();
        item.req.accept();
    }

    // Only an interrupted download that Chromium can still continue (isFinished false) is
    // retried, by resuming the same request. QtWebEngine's QML API has no way to start a URL
    // again as a download, and loading it in a tab would show the file instead of saving it,
    // so a download that cannot be continued keeps its failure on the shelf with Dismiss only.
    function canRetryDownload(req) {
        return !!req && req.state === WebEngineDownloadRequest.DownloadInterrupted && !req.isFinished;
    }

    // The reason is shown only when it is one QtWebEngine knows. For a Chromium reason outside
    // its list (a server that cut the body short, say) QtWebEngine's text is wrong: such a
    // download read "canceled by the user", which nobody did.
    function downloadFailureReason(req) {
        if (!req || !req.interruptReasonString)
            return "";
        const R = WebEngineDownloadRequest;
        const known = [R.FileFailed, R.FileAccessDenied, R.FileNoSpace, R.FileNameTooLong, R.FileTooLarge,
                       R.FileVirusInfected, R.FileTransientError, R.FileBlocked, R.FileSecurityCheckFailed,
                       R.FileTooShort, R.FileHashMismatch, R.NetworkFailed, R.NetworkTimeout,
                       R.NetworkDisconnected, R.NetworkServerDown, R.NetworkInvalidRequest, R.ServerFailed,
                       R.ServerBadContent, R.ServerUnauthorized, R.ServerCertProblem, R.ServerForbidden,
                       R.ServerUnreachable];
        if (known.indexOf(req.interruptReason) < 0 || /cancel/i.test(req.interruptReasonString))
            return "";
        return "  ·  " + req.interruptReasonString;
    }

    function retryDownload(item) {
        if (item && canRetryDownload(item.req))
            item.req.resume();
    }

    color: theme.surface
    border.color: theme.line

    readonly property var req: modelData.req
    readonly property int dlState: req.state
    readonly property bool pending: dlState === WebEngineDownloadRequest.DownloadRequested
    readonly property bool running: dlState === WebEngineDownloadRequest.DownloadInProgress
    readonly property bool done: dlState === WebEngineDownloadRequest.DownloadCompleted
    readonly property bool failed: dlState === WebEngineDownloadRequest.DownloadInterrupted
    // The page chose the name: shown without invisible or bidi characters, left
    // to right, elided in the middle, so its real ending is always on screen.
    readonly property string displayName: SafeText.displayFileName(req.downloadFileName)
    readonly property string savedPath: (req.downloadDirectory || backend.downloadDir()) + "/" + req.downloadFileName
    // Open is offered only for a file that cannot run code or launch anything,
    // judged from the saved file (see Backend::canOpenDownload).
    readonly property bool openable: done && backend.canOpenDownload(savedPath)
    readonly property string detail: {
        if (pending)
            return "from " + SafeText.cleanLabel(modelData.origin) + "  ·  " + dlRow.formatBytes(req.totalBytes);
        if (running && req.isPaused)
            return "paused";
        if (running) {
            if (req.totalBytes > 0)
                return "downloading  ·  " + (req.receivedBytes > 0 ? dlRow.formatBytes(req.receivedBytes) : "0 B") + " of " + dlRow.formatBytes(req.totalBytes);
            return req.receivedBytes > 0
                   ? "downloading  ·  " + dlRow.formatBytes(req.receivedBytes)
                   : "downloading  ·  starting…";
        }
        if (done)
            return openable ? "saved to Downloads" : "saved to Downloads  ·  it can run code, so open it from the folder";
        if (failed)
            return "download failed" + dlRow.downloadFailureReason(req);
        return "cancelled";
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        spacing: 8

        Text {
            id: dlName
            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth
            Layout.minimumWidth: Math.min(implicitWidth, dlRow.width / 4)
            elide: Text.ElideMiddle
            font.pixelSize: 14
            font.weight: Font.DemiBold
            color: theme.textStrong
            textFormat: Text.PlainText
            // A left-to-right mark first: the name is laid out left to right
            // whatever script it starts with.
            text: "\u200e" + dlRow.displayName
            Accessible.role: Accessible.StaticText
            Accessible.name: dlRow.displayName + ", " + dlRow.detail
        }

        Text {
            Layout.fillWidth: true
            elide: Text.ElideRight
            font.pixelSize: 14
            color: theme.mutedText
            textFormat: Text.PlainText
            text: dlRow.detail
            Accessible.ignored: true
        }

        IconButton {
            visible: dlRow.pending
            label: "Save"
            accessibleName: "Save this file to Downloads"
            cornerRadius: dlRow.cornerRadius
            onClicked: acceptDownload(dlRow.modelData)
        }

        IconButton {
            visible: dlRow.running
            label: dlRow.req.isPaused ? "Resume" : "Pause"
            onClicked: dlRow.req.isPaused ? dlRow.req.resume() : dlRow.req.pause()
        }
        IconButton {
            visible: dlRow.running
            label: "Cancel"
            accessibleName: "Cancel this download"
            cornerRadius: dlRow.cornerRadius
            onClicked: dlRow.req.cancel()
        }

        IconButton {
            visible: dlRow.openable
            label: "Open"
            accessibleName: "Open downloaded file " + dlRow.displayName
            cornerRadius: dlRow.cornerRadius
            onClicked: {
                if (!backend.openDownload(dlRow.savedPath))
                    backend.notice("Not opened: this file can run code. Open it from the Downloads folder.");
            }
        }

        IconButton {
            visible: dlRow.done
            label: "Folder"
            accessibleName: "Show the file in the Downloads folder"
            cornerRadius: dlRow.cornerRadius
            onClicked: backend.openPath(dlRow.req.downloadDirectory || backend.downloadDir())
        }

        IconButton {
            visible: dlRow.failed && dlRow.canRetryDownload(dlRow.req)
            label: "Retry"
            accessibleName: "Retry downloading " + dlRow.displayName
            cornerRadius: dlRow.cornerRadius
            onClicked: retryDownload(dlRow.modelData)
        }

        IconButton {
            icon: "close"
            buttonSize: 24
            visible: !dlRow.running
            accessibleName: dlRow.pending ? "Decline download" : (dlRow.managed ? "Remove from list" : "Dismiss download")
            cornerRadius: dlRow.cornerRadius
            onClicked: dlRow.dismissed()
        }
    }

    // Thin bottom progress hairline while a download is running
    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        height: 2
        visible: dlRow.running && dlRow.req.totalBytes > 0
        width: dlRow.req.totalBytes > 0
               ? parent.width * Math.max(0, Math.min(1, dlRow.req.receivedBytes / dlRow.req.totalBytes))
               : 0
        color: theme.accent
        Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
    }
}
