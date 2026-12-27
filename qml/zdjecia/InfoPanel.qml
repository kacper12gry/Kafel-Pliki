import QtQuick
import Kafel.Ui
import KafelZdjecia.Core

// Dane zdjęcia (klawisz I): plik, wymiary i to, co zapisał aparat.
Rectangle {
    id: panel
    readonly property var info: Photos.info
    readonly property var rows: {
        const i = info
        if (!i.path) return []
        const mp = i.width * i.height / 1e6
        return [
            [qsTr("Plik"), Photos.name],
            [qsTr("Zrobione"), i.taken ? Shell.timeText(i.taken) : ""],
            [qsTr("Zmieniony"), Shell.timeText(i.time)],
            [qsTr("Wymiary"), i.width ? i.width + " × " + i.height + (mp >= 1 ? "  ·  " + Qt.locale().toString(mp, "f", 1) + " Mpx" : "") : ""],
            [qsTr("Rozmiar"), Shell.sizeText(i.size) + "  ·  " + i.format],
            [qsTr("Aparat"), i.camera || ""],
            [qsTr("Obiektyw"), i.lens || ""],
            [qsTr("Ustawienia aparatu"), [i.exposure, i.aperture, i.focal, i.iso ? "ISO " + i.iso : ""].filter(t => t).join("  ·  ")],
            [qsTr("Miejsce"), i.located ? qsTr("Zdjęcie zawiera miejsce wykonania (GPS).") : ""]
        ].filter(r => r[1] !== "")
    }
    signal problem(string text)
    width: 280
    color: Style.surface
    Rectangle { width: 1; height: parent.height; color: Style.line }
    MouseArea { anchors.fill: parent }
    Flickable {
        id: scroll
        anchors.fill: parent; anchors.margins: Style.s4
        contentHeight: col.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: col
            width: parent.width
            spacing: Style.s3
            Repeater {
                model: panel.rows
                Column {
                    required property var modelData
                    width: col.width
                    Label { width: parent.width; text: parent.modelData[0]; level: "caption"; secondary: true }
                    Label { width: parent.width; text: parent.modelData[1]; textFormat: Text.PlainText; wrapMode: Text.WrapAtWordBoundaryOrAnywhere }
                }
            }
            Button { text: qsTr("Pokaż w Plikach"); icon: "folder"; activeFocusOnTab: false; visible: Photos.path !== ""
                     onClicked: { const e = Photos.showInFiles(Photos.path); if (e !== "") panel.problem(e) } }
        }
    }
    ScrollBar { flickable: scroll; parent: panel }
}
