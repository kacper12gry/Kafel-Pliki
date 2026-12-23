import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Karty – widoczne, gdy są co najmniej dwie. Środkowy przycisk zamyka, upuszczone pliki trafiają do katalogu karty.
Item {
    id: tb
    visible: win.tabs.length > 1
    height: visible ? 36 : 0
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.line }
    readonly property real tabWidth: Math.min(220, (width - add.width) / Math.max(1, win.tabs.length))
    Row {
        id: row
        height: parent.height
        Repeater {
            model: win.tabs.length
            Item {
                id: t
                required property int index
                readonly property bool current: win.tab === index
                readonly property string path: current ? Folder.path : win.tabs[index] ? win.tabs[index].path : ""
                width: tb.tabWidth; height: tb.height
                Rectangle { anchors.fill: parent; anchors.bottomMargin: t.current ? 0 : 1
                            color: t.current ? Style.surface : ma.containsMouse || drop.containsDrag ? Style.controlHover : "transparent" }
                Rectangle { visible: t.current; width: parent.width; height: 2; color: Style.accent }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
                Label { x: Style.s3; width: parent.width - x - 30; anchors.verticalCenter: parent.verticalCenter; text: win.titleOf(t.path)
                        wrapMode: Text.NoWrap; elide: Text.ElideMiddle; textFormat: Text.PlainText; secondary: !t.current }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    onClicked: (m) => { if (m.button === Qt.MiddleButton) win.closeTab(t.index); else win.switchTab(t.index) }
                }
                Button { anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26
                         kind: "subtle"; icon: "close"; activeFocusOnTab: false; onClicked: win.closeTab(t.index) }
                DropArea { id: drop; anchors.fill: parent; onDropped: (e) => view.dropped(e, t.path === Places.trash ? "trash" : t.path) }
            }
        }
    }
    Button { id: add; x: row.width; anchors.verticalCenter: parent.verticalCenter; kind: "subtle"; icon: "plus"; activeFocusOnTab: false; onClicked: win.newTab(Folder.path, false) }
}
