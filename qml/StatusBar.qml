import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Na dole: komunikat (z cofnięciem), trwająca operacja, liczba plików i wolne miejsce.
Column {
    id: st
    property bool undoable: false
    function notify(kind, text, undo) { info.kind = kind; info.text = text; undoable = undo; info.visible = true; hide.restart() }
    function dismiss() { info.visible = false }
    Timer { id: hide; interval: 7000; onTriggered: info.visible = false }

    InfoBar {
        id: info
        visible: false
        width: st.width
        Button { visible: st.undoable && FileOps.undoText !== ""; text: qsTr("Cofnij"); onClicked: { info.visible = false; FileOps.undo() } }
        Button { kind: "subtle"; icon: "close"; tip: qsTr("Zamknij"); onClicked: info.visible = false }
    }
    // krótka operacja nie miga paskiem
    Timer { id: late; interval: 400; running: FileOps.busy }
    Rectangle {
        visible: FileOps.busy && !late.running
        width: st.width; height: 52
        color: Style.surface
        Rectangle { width: parent.width; height: 1; color: Style.line }
        Label { x: Style.s4; y: 8; width: parent.width - x - stop.width - 2 * Style.s4; wrapMode: Text.NoWrap; elide: Text.ElideMiddle; textFormat: Text.PlainText
                text: FileOps.title + (FileOps.detail !== "" ? ": " + FileOps.detail : "") }
        Rectangle {
            id: track
            x: Style.s4; y: 36; height: 4; width: parent.width - x - stop.width - 2 * Style.s4
            color: Style.controlPressed
            clip: true
            Rectangle {                         // postęp nieznany (archiwa) – wędrujący odcinek
                id: bit
                property real run: 0
                height: parent.height; color: Style.accentInk
                width: parent.width * (FileOps.progress < 0 ? 0.25 : FileOps.progress)
                x: FileOps.progress < 0 ? run * (track.width - width) : 0
                SequentialAnimation on run { running: FileOps.busy && FileOps.progress < 0; loops: Animation.Infinite
                    NumberAnimation { to: 1; duration: 900 } NumberAnimation { to: 0; duration: 900 } }
            }
        }
        Button { id: stop; anchors.right: parent.right; anchors.rightMargin: Style.s4; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Przerwij"); onClicked: FileOps.cancel() }
    }
    Rectangle {
        width: st.width; height: 28
        color: Style.nav
        Rectangle { width: parent.width; height: 1; color: Style.line }
        Label {
            x: Style.s4; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - free.width - 3 * Style.s4; wrapMode: Text.NoWrap; elide: Text.ElideRight
            level: "caption"; secondary: true
            text: win.folder.loading && !win.folder.count ? (win.folder.search !== "" ? qsTr("Szukanie…") : qsTr("Wczytywanie…"))
                : win.folder.selectedCount ? qsTr("Zaznaczono %1 z %2").arg(win.folder.selectedCount).arg(win.folder.count) + (win.folder.selectedSize > 0 ? " (" + Shell.sizeText(win.folder.selectedSize) + ")" : "")
                : qsTr("%n element", "", win.folder.count)
                  + (win.folder.search !== "" && win.folder.count >= 5000 ? qsTr(" – pokazuję pierwsze 5000") : win.folder.filter === "" && !win.choosing && win.folder.hiddenCount ? qsTr(", ukryte: %1").arg(win.folder.hiddenCount) : "")
        }
        Label {
            id: free
            anchors.right: parent.right; anchors.rightMargin: Style.s4; anchors.verticalCenter: parent.verticalCenter
            level: "caption"; secondary: true; wrapMode: Text.NoWrap
            text: win.folder.freeSpace >= 0 ? qsTr("Wolne: %1").arg(Shell.sizeText(win.folder.freeSpace)) : ""
        }
    }
}
