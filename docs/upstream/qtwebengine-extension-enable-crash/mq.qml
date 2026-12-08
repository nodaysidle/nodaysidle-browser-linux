import QtQuick
import QtWebEngine
Window {
    visible: true; width: 400; height: 300
    WebEngineProfile { id: prof; storageName: "miniq"; offTheRecord: false }
    WebEngineView { anchors.fill: parent; profile: prof; url: "about:blank" }
    Connections {
        target: prof.extensionManager
        function onInstallFinished(info) {
            console.log("MINIQ installed", info.name, info.isEnabled, info.error)
            prof.extensionManager.setExtensionEnabled(info, true)
            console.log("MINIQ enable returned")
        }
    }
    Timer { interval: 3000; running: true; onTriggered: { console.log("MINIQ install", prof.extensionManager.installPath); prof.extensionManager.installExtension(extPath) } }
}
