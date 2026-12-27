import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Miejsca: katalogi konta, ulubione, kosz, dyski. Upuszczenie plików na miejsce przenosi je tam.
Rectangle {
    id: side
    color: Style.nav
    // nośniki z UDisks2 (także niezamontowane, z wysuwaniem) zamiast samych punktów montowania
    readonly property var entries: {
        var vols = [], known = {}
        // partycje dysków wbudowanych za wymiennymi; odmontowuje się je pojedynczo, więc „dyskiem” jest sama partycja
        for (var [list, inside] of [[Disks.drives, false], [Disks.internal, true]]) for (var d of list) for (var v of d.volumes) {
            if (v.path) known[v.path] = true
            vols.push({ path: v.path, label: v.label, kind: "volume", icon: v.locked ? "lock" : ({ usb: "usb", card: "card", optical: "optical", phone: "phone", camera: "camera" })[d.kind] || "disk",
                        volume: v.id, drive: inside ? v.id : d.id, internal: inside, phone: d.kind === "phone" || d.kind === "camera", blank: v.blank,
                        ejectable: inside ? v.mounted : d.ejectable, busy: d.busy, mounted: v.mounted, detail: v.detail })
        }
        return Places.items.filter(i => (i.kind !== "disk" || !known[i.path]) && (i.kind !== "trash" || !win.choosing)).concat(vols)
            .concat(Network.places.map(n => ({ path: n.path, label: n.label, kind: "network", icon: "network", server: n.id, busy: n.busy, mounted: n.path !== "" })))
    }
    function visit(e) { if (e.kind === "network") Network.open(e.server); else if (e.kind === "volume" && !e.path) Disks.open(e.volume); else win.go(e.path) }
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
    Label { x: Style.s5; y: Style.s4; text: qsTr("Pliki"); level: "title"; font.pixelSize: 24; font.weight: Font.Light }

    ListView {
        id: list
        y: 62; width: parent.width - 1; height: parent.height - y
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: side.entries
        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property bool gap: index > 0 && (modelData.kind !== "folder") !== (side.entries[index - 1].kind !== "folder")
            width: list.width
            height: nav.height + (gap ? Style.s4 : 0)
            Rectangle { visible: row.gap; x: Style.s4; y: Style.s2; width: parent.width - 2 * x; height: 1; color: Style.line }
            NavItem {
                id: nav
                anchors.bottom: parent.bottom
                height: 38
                text: row.modelData.label; icon: row.modelData.icon
                current: row.modelData.path !== "" && win.folder.path === row.modelData.path
                width: row.width - (ej.visible ? ej.width : 0)
                onClicked: side.visit(row.modelData)
                opacity: row.modelData.mounted === false ? 0.65 : 1
            }
            Rectangle { anchors.fill: nav; visible: drop.containsDrag; color: "transparent"; border.width: 2; border.color: Style.accentInk }
            MouseArea {
                anchors.fill: nav
                acceptedButtons: Qt.RightButton | Qt.MiddleButton
                onClicked: (m) => {
                    if (m.button === Qt.MiddleButton) { if (row.modelData.path) win.newTab(row.modelData.path, true); return }
                    var p = mapToItem(null, m.x, m.y), d = row.modelData, items = [
                        { id: "open", label: qsTr("Otwórz"), icon: "folder", enabled: !d.blank, run: () => side.visit(d) },
                        { id: "tab", label: qsTr("Otwórz w nowej karcie"), icon: "plus", enabled: d.path !== "", run: () => win.newTab(d.path, false) },
                        { id: "window", label: qsTr("Otwórz w nowym oknie"), icon: "external", enabled: d.path !== "", run: () => Apps.newWindow(d.path) }]
                    if (d.kind === "volume") items.push({ separator: true }, { header: true, label: d.detail }, { id: "eject", label: d.internal ? qsTr("Odmontuj") : d.phone ? qsTr("Odłącz") : qsTr("Wysuń"), icon: "eject", enabled: !d.busy && d.ejectable, run: () => win.eject(d.drive) })
                    if (d.kind === "volume" && !d.phone) items.push({ id: "partitions", label: qsTr("Zarządzaj partycjami…"), icon: "storage", run: () => Disks.partition(d.volume) })
                    if (d.kind === "bookmark") items.push({ separator: true }, { id: "remove", label: qsTr("Usuń z ulubionych"), icon: "close", run: () => Places.removeBookmark(d.path) })
                    if (d.kind === "network") items.push({ separator: true }, { header: true, label: Network.split(d.server).address }, { id: "forget", label: qsTr("Usuń z listy"), icon: "close", run: () => Network.forget(d.server) })
                    if (d.kind === "trash") items.push({ separator: true }, { id: "empty", label: qsTr("Opróżnij kosz"), icon: "delete", danger: true, run: () => win.emptyTrash() })
                    if (win.choosing) items = items.filter(i => i.id !== "tab" && i.id !== "window")
                    dialogs.menu(p.x, p.y, items)
                }
            }
            Button {
                id: ej
                visible: row.modelData.kind === "volume" && row.modelData.ejectable
                anchors.right: parent.right; anchors.rightMargin: 2; anchors.verticalCenter: nav.verticalCenter
                kind: "subtle"; icon: "eject"; tip: row.modelData.internal ? qsTr("Odmontuj") : row.modelData.phone ? qsTr("Odłącz") : qsTr("Wysuń"); enabled: !row.modelData.busy
                onClicked: win.eject(row.modelData.drive)
            }
            DropArea {
                id: drop
                enabled: row.modelData.path !== ""
                anchors.fill: nav
                onDropped: (e) => win.view.dropped(e, row.modelData.kind === "trash" ? "trash" : row.modelData.path)
            }
        }
        ScrollBar { flickable: list; parent: side }
    }
}
