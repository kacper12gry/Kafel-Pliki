import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Dół okna wyboru plików: nazwa (przy zapisie), rodzaj plików, dodatkowe opcje programu i przyciski.
Rectangle {
    id: foot
    readonly property bool saving: Chooser.mode === "save"
    readonly property bool folders: Chooser.mode === "folder" || Chooser.mode === "files"
    readonly property int count: win.folder.selectedCount
    readonly property bool ready: !win.folder.trash && (saving ? name.text.trim() !== "" : folders ? count <= 1 || Chooser.multiple : count === 1 || count > 1 && Chooser.multiple)
    property alias nameField: name
    height: visible ? col.implicitHeight + 2 * Style.s3 : 0
    color: Style.nav
    Rectangle { width: parent.width; height: 1; color: Style.line }

    function isDir(p) { return win.folder.get(win.folder.indexOf(p)).isDir === true }
    function begin() {
        name.text = Chooser.name
        applyFilter()
        if (!saving) return
        name.input.forceActiveFocus()
        var dot = name.text.lastIndexOf(".")
        name.input.select(0, dot > 0 ? dot : name.text.length)
    }
    function applyFilter() { var f = Chooser.filters[Chooser.filter]; win.folder.setAccept(folders, f ? f.globs : [], f ? f.mimes : []) }
    // dwuklik i Enter na liście: do katalogu się wchodzi, plik się wybiera
    function open() { var s = win.folder.selected; if (s.length === 1 && isDir(s[0])) win.go(s[0]); else accept() }
    function accept() {
        if (!ready) return
        var s = win.folder.selected
        if (saving) { save(); return }
        if (!folders) {
            var files = s.filter(p => !isDir(p))            // Ctrl+A zaznacza też katalogi – program dostaje same pliki
            if (files.length) Chooser.finish(files); else if (s.length === 1) win.go(s[0])
            return
        }
        var where = s.length ? s : [win.folder.path]
        if (Chooser.mode === "files" && !Chooser.writable(where[0])) { win.notify("error", qsTr("Nie masz uprawnień do zapisu w tym miejscu.")); return }
        Chooser.finish(where)
    }
    function save() {
        var t = Chooser.target(name.text, win.folder.path)
        if (t.isDir) { name.text = Chooser.name; win.go(t.path); return }
        if (t.error) { win.notify("error", t.error); return }
        if (!t.exists) { Chooser.finish([t.path]); return }
        dialogs.ask({ title: qsTr("Zastąpić istniejący plik?"), danger: true, accept: qsTr("Zastąp"),
                      text: qsTr("„%1” już tu jest. Program zapisze w jego miejsce nową treść.").arg(t.path.split("/").pop()), action: () => Chooser.finish([t.path]) })
    }
    Connections {
        target: win.folder
        enabled: foot.visible && foot.saving
        function onSelectionChanged() { var s = win.folder.selected; if (s.length === 1 && !foot.isDir(s[0])) name.text = win.folder.get(win.folder.indexOf(s[0])).name }
    }
    Connections { target: Chooser; enabled: foot.visible; function onFilterChanged() { foot.applyFilter() } }

    Column {
        id: col
        x: Style.s4; y: Style.s3
        width: parent.width - 2 * x
        spacing: Style.s2
        Item {
            visible: foot.saving
            width: parent.width; height: Style.controlHeight
            Label { id: nl; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Nazwa"); secondary: true }
            TextField {
                id: name
                objectName: "chooserName"
                x: nl.width + Style.s3; width: parent.width - x
                onAccepted: foot.accept()
                onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { Chooser.cancel(); e.accepted = true } }
            }
        }
        Flow {
            visible: Chooser.choices.length > 0
            width: parent.width; spacing: Style.s4
            Repeater {
                model: Chooser.choices
                Row {
                    id: ch
                    required property var modelData
                    property string value: modelData.value
                    function put(v) { value = v; Chooser.setChoice(modelData.id, v) }
                    spacing: Style.s2
                    Label { height: Style.controlHeight; verticalAlignment: Text.AlignVCenter; text: ch.modelData.label; wrapMode: Text.NoWrap }
                    Switch { visible: ch.modelData.options.length === 0; anchors.verticalCenter: parent.verticalCenter; checked: ch.value === "true"; onToggled: ch.put(checked ? "false" : "true") }
                    Dropdown { visible: ch.modelData.options.length > 0; model: ch.modelData.options; current: ch.value; onSelected: (id) => ch.put(id) }
                }
            }
        }
        Item {
            width: parent.width; height: Style.controlHeight
            Dropdown {
                visible: Chooser.filters.length > 0 && !foot.folders
                width: Math.min(implicitWidth, parent.width - buttons.width - Style.s3)
                model: Chooser.filters.map((f, i) => ({ id: i, label: f.name }))
                current: Chooser.filter
                onSelected: (id) => Chooser.filter = id
            }
            Label { visible: foot.folders; anchors.verticalCenter: parent.verticalCenter; width: parent.width - buttons.width - Style.s3; wrapMode: Text.NoWrap; elide: Text.ElideMiddle; secondary: true; textFormat: Text.PlainText
                    text: foot.count > 1 ? qsTr("%n katalog", "", foot.count) : win.titleOf(foot.count ? win.folder.selected[0] : win.folder.path) }
            Row {
                id: buttons
                anchors.right: parent.right
                spacing: Style.s2
                Button { objectName: "chooserCancel"; text: qsTr("Anuluj"); onClicked: Chooser.cancel() }
                Button { objectName: "chooserAccept"; text: Chooser.accept; kind: "accent"; enabled: foot.ready; onClicked: foot.accept() }
            }
        }
    }
}
