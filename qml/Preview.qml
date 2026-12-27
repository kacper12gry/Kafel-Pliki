import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Szybki podgląd (spacja): obraz, pierwsza strona PDF, klatka filmu albo początek tekstu; reszta – ikona i dane.
// Strzałki pokazują następny plik z katalogu, Enter otwiera, spacja i Esc zamykają.
Rectangle {
    id: pv
    signal closed()
    readonly property var entry: { var n = win.folder.count; return win.folder.get(win.view.currentIndex) }     // count: plik mógł właśnie zniknąć
    readonly property string path: entry.path || ""
    readonly property string thumb: entry.thumb || ""
    readonly property bool picture: thumb !== "" && image.status !== Image.Error
    readonly property var sample: path !== "" && !entry.isDir && !picture ? Shell.sample(path) : ({ ok: false })
    focus: true
    color: Style.surface
    border.width: Style.border; border.color: Style.lineStrong
    onPathChanged: { if (path === "") closed(); else if (entry.isDir) Shell.measure([path]); else Shell.stopMeasuring(); text.contentY = 0 }
    Component.onCompleted: if (entry.isDir) Shell.measure([path])

    function scroll(by) { text.contentY = Math.max(0, Math.min(Math.max(0, text.contentHeight - text.height), text.contentY + by)) }
    Keys.onPressed: (e) => {
        e.accepted = true
        switch (e.key) {
        case Qt.Key_Space: case Qt.Key_Escape: pv.closed(); return
        case Qt.Key_Left: case Qt.Key_Up: win.view.moveTo(win.view.currentIndex - 1, 0); return
        case Qt.Key_Right: case Qt.Key_Down: win.view.moveTo(win.view.currentIndex + 1, 0); return
        case Qt.Key_PageUp: scroll(-text.height * 0.9); return
        case Qt.Key_PageDown: scroll(text.height * 0.9); return
        case Qt.Key_Return: case Qt.Key_Enter: open(); return
        }
        e.accepted = false
    }
    function open() { pv.closed(); win.openSelected() }
    MouseArea { anchors.fill: parent }

    Item {
        id: stage
        x: Style.s4; y: Style.s4
        width: parent.width - 2 * x; height: foot.y - y - Style.s3
        Image {
            id: image
            anchors.centerIn: parent
            visible: pv.picture
            width: Math.min(stage.width, implicitWidth / Screen.devicePixelRatio); height: Math.min(stage.height, implicitHeight / Screen.devicePixelRatio)
            fillMode: Image.PreserveAspectFit
            // okno zmieniane myszą nie wczytuje pliku od nowa przy każdym pikselu
            property size box: Qt.size(0, 0)
            Component.onCompleted: box = Qt.size(Math.ceil(stage.width * Screen.devicePixelRatio), Math.ceil(stage.height * Screen.devicePixelRatio))
            sourceSize: box
            source: box.width > 0 ? pv.thumb : ""
        }
        Label { anchors.centerIn: parent; visible: pv.picture && image.status === Image.Loading; secondary: true; text: qsTr("Wczytywanie…") }
        Rectangle {
            anchors.fill: parent
            visible: pv.sample.ok
            color: Style.bg; border.width: 1; border.color: Style.line
            Flickable {
                id: text
                objectName: "previewText"
                anchors.fill: parent; anchors.margins: Style.s3
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                contentHeight: body.implicitHeight
                Text {
                    id: body
                    width: text.width
                    textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere
                    font.family: "monospace"; font.pixelSize: 13; color: Style.text
                    text: pv.sample.ok ? pv.sample.text + (pv.sample.cut ? "\n…" : "") : ""
                }
            }
            ScrollBar { flickable: text; parent: text.parent }
        }
        Column {
            anchors.centerIn: parent
            visible: !pv.picture && !pv.sample.ok
            spacing: Style.s3
            FileIcon { anchors.horizontalCenter: parent.horizontalCenter; size: 160; name: pv.entry.look || "" }
            Label { anchors.horizontalCenter: parent.horizontalCenter; visible: pv.entry.isDir === true && text !== ""; secondary: true; text: Shell.measured }
        }
    }
    Item {
        id: foot
        x: Style.s4; width: parent.width - 2 * x; height: 44
        anchors.bottom: parent.bottom; anchors.bottomMargin: Style.s3
        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - buttons.width - Style.s3
            Label { width: parent.width; text: pv.entry.name || ""; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideMiddle }
            Label {
                width: parent.width; level: "caption"; secondary: true; wrapMode: Text.NoWrap; elide: Text.ElideRight
                text: pv.path === "" ? "" : [pv.entry.type, pv.entry.isDir ? "" : Shell.sizeText(pv.entry.size), Shell.timeText(pv.entry.time), qsTr("%1 z %2").arg(win.view.currentIndex + 1).arg(win.folder.count)].filter(t => t !== "").join("  ·  ")
            }
        }
        Row {
            id: buttons
            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            spacing: Style.s2
            Button { kind: "subtle"; icon: "arrow-left"; tip: qsTr("Poprzedni"); activeFocusOnTab: false; enabled: win.view.currentIndex > 0; onClicked: win.view.moveTo(win.view.currentIndex - 1, 0) }
            Button { kind: "subtle"; icon: "arrow-right"; tip: qsTr("Następny"); activeFocusOnTab: false; enabled: win.view.currentIndex < win.folder.count - 1; onClicked: win.view.moveTo(win.view.currentIndex + 1, 0) }
            Button { text: qsTr("Otwórz"); kind: "accent"; activeFocusOnTab: false; onClicked: pv.open() }
            Button { kind: "subtle"; icon: "close"; tip: qsTr("Zamknij"); activeFocusOnTab: false; onClicked: pv.closed() }
        }
    }
}
