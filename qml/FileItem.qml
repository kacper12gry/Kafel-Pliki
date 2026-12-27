import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelPliki.Core

// Jeden plik: kafelek (siatka) albo wiersz (lista). Sam nie obsługuje myszy – robi to FileView.
Item {
    id: it
    required property int index
    required property string name
    required property string path
    required property bool isDir
    required property bool isLink
    required property bool broken
    required property bool isHidden
    required property var size
    required property var time
    required property string type
    required property string icon
    required property string look
    required property string thumb
    required property string origin
    required property bool isSelected
    property bool grid
    property bool current
    property bool hovered
    property bool dropTarget
    property var columns: ({})
    Accessible.role: Accessible.ListItem
    Accessible.name: isDir ? qsTr("%1, katalog").arg(name) : name
    Accessible.focusable: true
    Accessible.selectable: true
    Accessible.selected: isSelected
    readonly property int iconSize: grid ? win.iconSize : 22
    // pulpit: skrót programu wygląda jak program (zaufany – inaczej podszywałby się pod dokument); time: plik mógł się zmienić
    readonly property var program: { it.time; return win.desktop && !isDir && path.endsWith(".desktop") ? Apps.launcher(path) : ({}) }
    readonly property bool asProgram: !!program.trusted
    // część, za którą się chwyta: w liście tylko ikona z nazwą, dalej zaczyna się zaznaczanie prostokątem
    function grabs(x, y) { return grid ? x > 6 && x < width - 6 && y > 4 && y < height - 4 : x < title.x + Math.min(title.width, title.implicitWidth) + Style.s2 }

    opacity: Shell.cutPaths.indexOf(path) >= 0 ? 0.45 : isHidden ? 0.65 : 1

    Rectangle {
        anchors.fill: parent; anchors.margins: it.grid ? 2 : 0
        color: it.isSelected ? (win.desktop ? Qt.alpha(Style.accent, 0.6) : Style.accentSoft) : it.hovered && win.desktop ? Qt.rgba(1, 1, 1, 0.18) : it.hovered ? Style.controlHover : "transparent"
        border.width: it.dropTarget ? 2 : it.current ? 1 : 0
        border.color: it.dropTarget ? Style.accentInk : it.isSelected ? Style.accent : Style.lineStrong
    }
    Item {
        id: pic
        x: it.grid ? (it.width - width) / 2 : Style.s4
        y: it.grid ? Style.s3 : (it.height - height) / 2
        width: it.iconSize; height: it.iconSize
        Image {
            anchors.fill: parent
            visible: (!win.ownIcons || it.asProgram) && thumbnail.status !== Image.Ready
            sourceSize: Qt.size(it.iconSize, it.iconSize)          // gęstość ekranu dolicza IconProvider
            source: win.ownIcons && !it.asProgram ? "" : "image://icon/" + (it.asProgram ? it.program.icon : it.icon) + "?" + Look.icons
        }
        FileIcon { visible: win.ownIcons && !it.asProgram && thumbnail.status !== Image.Ready; size: it.iconSize; name: win.ownIcons ? it.look : "" }
        Image {
            id: thumbnail
            anchors.centerIn: parent
            width: it.grid ? it.width - 2 * Style.s3 : it.iconSize; height: it.iconSize
            fillMode: Image.PreserveAspectFit
            readonly property int box: (it.iconSize > 96 ? 256 : 128) * Screen.devicePixelRatio
            sourceSize: Qt.size(box, box)
            source: it.thumb
        }
        Rectangle {
            visible: it.isLink && !it.asProgram
            width: it.grid ? 18 : 12; height: width
            anchors.left: parent.left; anchors.bottom: parent.bottom
            color: Style.surface; border.width: 1; border.color: it.broken ? Style.danger : Style.lineStrong
            Icon { anchors.centerIn: parent; size: parent.width - 4; stroke: 2.4; name: it.broken ? "close" : "external"; color: it.broken ? Style.danger : Style.text }
        }
    }
    Label {
        id: title
        x: it.grid ? Style.s2 : pic.x + pic.width + Style.s3
        y: it.grid ? pic.y + pic.height + Style.s1 : (it.height - height) / 2
        width: it.grid ? it.width - 2 * Style.s2 : (it.columns.info || it.width) - x - Style.s2
        horizontalAlignment: it.grid ? Text.AlignHCenter : Text.AlignLeft
        wrapMode: it.grid ? Text.Wrap : Text.NoWrap
        maximumLineCount: it.grid ? 2 : 1
        elide: it.grid ? Text.ElideRight : Text.ElideMiddle
        font.pixelSize: it.grid ? 13 : Style.bodySize
        textFormat: Text.PlainText
        text: it.asProgram ? it.program.name : it.name
        color: win.desktop ? "white" : Style.text
        style: win.desktop ? Text.Outline : Text.Normal; styleColor: "#b0000000"       // na dowolnej tapecie
    }
    Label {
        visible: !it.grid && it.columns.info > 0
        x: it.columns.info || 0; width: (it.columns.time || 0) - x - Style.s2
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.NoWrap; elide: Text.ElideRight; secondary: true; textFormat: Text.PlainText
        text: visible ? it.origin || it.type : ""
    }
    Label {
        visible: !it.grid && it.columns.time > 0
        x: it.columns.time || 0; width: (it.columns.size || 0) - x - Style.s2
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.NoWrap; elide: Text.ElideRight; secondary: true
        text: visible ? Shell.timeText(it.time) : ""
    }
    Label {
        visible: !it.grid && it.columns.size > 0 && !it.isDir
        x: it.columns.size || 0; width: it.width - x - Style.s4
        horizontalAlignment: Text.AlignRight
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.NoWrap; secondary: true
        text: visible ? Shell.sizeText(it.size) : ""
    }
}
