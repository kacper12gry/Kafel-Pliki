import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Karty panelu – widoczne, gdy są co najmniej dwie albo gdy widać dwa panele. Środkowy przycisk zamyka, upuszczone pliki trafiają do katalogu karty.
Item {
    id: tb
    required property var pane
    visible: tb.pane.tabs.length > 1 || win.both       // przy dwóch panelach także pokazuje, który jest aktywny
    height: visible ? 36 : 0
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.line }
    readonly property real tabWidth: Math.min(220, (width - add.width) / Math.max(1, tb.pane.tabs.length))
    Row {
        id: row
        height: parent.height
        Repeater {
            model: tb.pane.tabs.length
            Item {
                id: t
                required property int index
                readonly property bool current: tb.pane.tab === index
                readonly property string path: current ? tb.pane.folder.path : tb.pane.tabs[index] ? tb.pane.tabs[index].path : ""
                width: tb.tabWidth; height: tb.height
                Accessible.role: Accessible.PageTab
                Accessible.name: win.titleOf(t.path)
                Accessible.selected: current
                Accessible.onPressAction: { tb.pane.activate(); tb.pane.switchTab(index) }
                Rectangle { anchors.fill: parent; anchors.bottomMargin: t.current ? 0 : 1
                            color: t.current ? Style.surface : ma.containsMouse || drop.containsDrag ? Style.controlHover : "transparent" }
                Rectangle { visible: t.current; width: parent.width; height: 2; color: !win.both || tb.pane.current ? Style.accent : Style.lineStrong }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
                Label { x: Style.s3; width: parent.width - x - 30; anchors.verticalCenter: parent.verticalCenter; text: win.titleOf(t.path); Accessible.ignored: true
                        wrapMode: Text.NoWrap; elide: Text.ElideMiddle; textFormat: Text.PlainText; secondary: !t.current || win.both && !tb.pane.current }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    onClicked: (m) => { if (m.button === Qt.MiddleButton) tb.pane.closeTab(t.index); else { tb.pane.activate(); tb.pane.switchTab(t.index) } }
                }
                Button { anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26
                         kind: "subtle"; icon: "close"; tip: qsTr("Zamknij kartę"); activeFocusOnTab: false; onClicked: tb.pane.closeTab(t.index) }
                DropArea { id: drop; anchors.fill: parent; onDropped: (e) => tb.pane.view.dropped(e, t.path === Places.trash ? "trash" : t.path) }
            }
        }
    }
    Button { id: add; x: row.width; anchors.verticalCenter: parent.verticalCenter; kind: "subtle"; icon: "plus"; tip: qsTr("Nowa karta"); activeFocusOnTab: false; onClicked: { tb.pane.activate(); tb.pane.newTab(tb.pane.folder.path, false) } }
}
