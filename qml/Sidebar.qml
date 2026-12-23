import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Miejsca: katalogi konta, ulubione, kosz, dyski. Upuszczenie plików na miejsce przenosi je tam.
Rectangle {
    id: side
    color: Style.nav
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
    Label { x: Style.s5; y: Style.s4; text: "Pliki"; level: "title"; font.pixelSize: 24; font.weight: Font.Light }

    ListView {
        id: list
        y: 62; width: parent.width - 1; height: parent.height - y
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: Places.items
        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property bool gap: index > 0 && (modelData.kind !== "folder") !== (Places.items[index - 1].kind !== "folder")
            width: list.width
            height: nav.height + (gap ? Style.s4 : 0)
            Rectangle { visible: row.gap; x: Style.s4; y: Style.s2; width: parent.width - 2 * x; height: 1; color: Style.line }
            NavItem {
                id: nav
                anchors.bottom: parent.bottom
                height: 38
                text: row.modelData.label; icon: row.modelData.icon
                current: Folder.path === row.modelData.path
                onClicked: win.go(row.modelData.path)
            }
            Rectangle { anchors.fill: nav; visible: drop.containsDrag; color: "transparent"; border.width: 2; border.color: Style.accentInk }
            MouseArea {
                anchors.fill: nav
                acceptedButtons: Qt.RightButton
                onClicked: (m) => {
                    var p = mapToItem(null, m.x, m.y), d = row.modelData, items = [
                        { id: "open", label: "Otwórz", icon: "folder", run: () => win.go(d.path) },
                        { id: "window", label: "Otwórz w nowym oknie", icon: "external", run: () => Apps.newWindow(d.path) }]
                    if (d.kind === "bookmark") items.push({ separator: true }, { id: "remove", label: "Usuń z ulubionych", icon: "close", run: () => Places.removeBookmark(d.path) })
                    if (d.kind === "trash") items.push({ separator: true }, { id: "empty", label: "Opróżnij kosz", icon: "delete", danger: true, run: () => win.emptyTrash() })
                    dialogs.menu(p.x, p.y, items)
                }
            }
            DropArea {
                id: drop
                anchors.fill: nav
                onDropped: (e) => view.dropped(e, row.modelData.kind === "trash" ? "trash" : row.modelData.path)
            }
        }
        ScrollBar { flickable: list; parent: side }
    }
}
