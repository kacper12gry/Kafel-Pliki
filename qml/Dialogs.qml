import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Menu i okna dialogowe w oknie programu. Pytanie o zajętą nazwę może wypaść przy otwartym innym oknie – ma własne miejsce.
Item {
    id: d
    readonly property bool open: menuBox.visible || modal.active || clash.visible
    signal closed()
    property var spec: ({})
    property var clashInfo: ({})
    property bool forAll: false
    property alias item: modal.item             // dla testów

    function menu(x, y, items) { menuBox.items = items; menuBox.at = Qt.point(x, y); menuBox.visible = true; menuBox.forceActiveFocus() }
    function show(comp, s) { spec = s; modal.sourceComponent = comp; modal.active = true; modal.forceActiveFocus() }
    function close() { modal.active = false; Shell.stopMeasuring(); if (!open) closed() }
    function ask(s) { show(confirm, s) }        // { title, text, accept, danger, action }
    function errors(title, list) {
        ask({ title: title, text: list.slice(0, 8).join("\n") + (list.length > 8 ? "\n…i jeszcze " + (list.length - 8) : ""), accept: "Zamknij", only: true, action: () => {} })
    }
    function rename(path, name, dir) { show(naming, { title: "Zmień nazwę", name: name, dir: dir, accept: "Zmień", action: (n) => { var e = FileOps.rename(path, n); if (!e) Folder.selectLater([win.parentOf(path).replace(/\/$/, "") + "/" + n]); return e } }) }
    function create(folder) {
        var where = Folder.path
        show(naming, { title: folder ? "Nowy katalog" : "Nowy plik", name: folder ? "Nowy katalog" : "Nowy plik.txt", dir: folder, accept: "Utwórz",
                       action: (n) => { var e = folder ? FileOps.makeFolder(where, n) : FileOps.makeFile(where, n); if (!e) Folder.selectLater([where.replace(/\/$/, "") + "/" + n]); return e } })
    }
    function openWith(paths) { show(chooser, { paths: paths, mime: Apps.mimeOf(paths[0]) }) }
    function properties(paths) { Shell.measure(paths); show(props, { paths: paths, info: Shell.details(paths[0]) }) }
    function conflict(info) { clashInfo = info; forAll = false; clash.visible = true; clash.forceActiveFocus() }
    function answer(a) { clash.visible = false; FileOps.answer(a, forAll); if (!open) closed() }

    // ---------- menu ----------
    FocusScope {
        id: menuBox
        anchors.fill: parent
        visible: false
        property var items: []
        property point at
        function dismiss() { visible = false; if (!d.open) d.closed() }
        Keys.onEscapePressed: dismiss()
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: menuBox.dismiss(); onWheel: menuBox.dismiss() }
        MenuList {
            items: menuBox.items
            maxHeight: d.height - 2 * Style.s4
            x: Math.max(0, Math.min(menuBox.at.x, d.width - width - Style.s1))
            y: Math.max(0, Math.min(menuBox.at.y, d.height - height - Style.s1))
            onTriggered: (i) => { menuBox.dismiss(); if (i.run) i.run() }
        }
    }

    // ---------- okna ----------
    Rectangle { anchors.fill: parent; visible: modal.active || clash.visible; color: Style.scrim; MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true } }
    Loader { id: modal; active: false; anchors.centerIn: parent; visible: !clash.visible; focus: true }

    Component {
        id: confirm
        Dialog {
            focus: true
            width: Math.min(460, d.width - 2 * Style.s4)
            title: d.spec.title; text: d.spec.text || ""; danger: !!d.spec.danger
            buttons: (d.spec.only ? [] : [{ id: "no", label: "Anuluj" }]).concat([{ id: "yes", label: d.spec.accept, kind: d.spec.danger ? "danger" : "accent" }])
            function accept() { var a = d.spec.action; d.close(); a() }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            // Enter nie usuwa na zawsze – do tego trzeba wybrać przycisk
            Keys.onReturnPressed: if (!d.spec.danger) accept()
            Keys.onEnterPressed: if (!d.spec.danger) accept()
        }
    }
    Component {
        id: naming
        Dialog {
            id: nd
            property string problem: ""
            width: Math.min(460, d.width - 2 * Style.s4)
            title: d.spec.title
            buttons: [{ id: "no", label: "Anuluj" }, { id: "yes", label: d.spec.accept, kind: "accent" }]
            function accept() { problem = d.spec.action(field.text); if (problem === "") d.close() }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            TextField {
                id: field
                width: parent.width
                text: d.spec.name
                onAccepted: nd.accept()
                onTextChanged: nd.problem = ""
                Component.onCompleted: {                        // zaznaczona nazwa bez rozszerzenia
                    input.forceActiveFocus()
                    var dot = d.spec.dir ? -1 : text.lastIndexOf(".")
                    input.select(0, dot > 0 ? dot : text.length)
                }
            }
            Label { width: parent.width; visible: text !== ""; text: nd.problem; color: Style.danger }
        }
    }
    Component {
        id: chooser
        Dialog {
            id: ch
            focus: true
            width: Math.min(460, d.width - 2 * Style.s4)
            title: "Otwórz za pomocą"
            property var suited: Apps.appsFor(d.spec.mime)
            property bool all: suited.length === 0
            property string query: ""
            property string chosen: suited.length ? suited[0].id : ""
            readonly property var list: (all ? Apps.allApps() : suited).filter(a => a.name.toLowerCase().indexOf(query.toLowerCase()) >= 0)
            buttons: [{ id: "no", label: "Anuluj" }, { id: "yes", label: "Otwórz", kind: "accent", enabled: chosen !== "" }]
            function accept() {
                if (chosen === "") return
                var id = chosen, spec = d.spec, keep = always.checked
                d.close()
                if (keep && !Apps.setDefault(spec.mime, id)) win.notify("error", "Nie udało się zapisać domyślnego programu.")
                var e = Apps.openWith(spec.paths, id)
                if (e) win.notify("error", e)
            }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            TextField { width: parent.width; visible: ch.all; placeholder: "Szukaj programu"; onTextChanged: ch.query = text; onAccepted: { if (ch.list.length) ch.chosen = ch.list[0].id; ch.accept() } }
            Rectangle {
                width: parent.width; height: Math.max(80, Math.min(260, d.height - 330))
                color: Style.surface; border.width: 1; border.color: Style.line
                ListView {
                    id: apps
                    anchors.fill: parent; anchors.margins: 1
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: ch.list
                    delegate: Rectangle {
                        id: ar
                        required property var modelData
                        width: apps.width; height: 40
                        color: ch.chosen === modelData.id ? Style.accentSoft : am.containsMouse ? Style.surfaceHover : "transparent"
                        Image { x: Style.s3; width: 24; height: 24; anchors.verticalCenter: parent.verticalCenter; sourceSize: Qt.size(48, 48); source: "image://icon/" + ar.modelData.icon + ",application-x-executable" }
                        Label { x: 48; width: parent.width - x - Style.s3; anchors.verticalCenter: parent.verticalCenter; text: ar.modelData.name; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                        MouseArea { id: am; anchors.fill: parent; hoverEnabled: true; onClicked: ch.chosen = ar.modelData.id; onDoubleClicked: { ch.chosen = ar.modelData.id; ch.accept() } }
                    }
                    ScrollBar { flickable: apps; parent: apps.parent }
                }
            }
            Button { visible: !ch.all; kind: "subtle"; text: "Pokaż wszystkie programy"; onClicked: ch.all = true }
            Item {
                width: parent.width; height: Style.controlHeight
                Label { anchors.verticalCenter: parent.verticalCenter; width: parent.width - always.width - Style.s3; text: "Zawsze otwieraj w nim pliki tego typu" }
                Switch { id: always; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: false; onToggled: checked = !checked }
            }
        }
    }
    Component {
        id: props
        Dialog {
            focus: true
            width: Math.min(500, d.width - 2 * Style.s4)
            readonly property bool one: d.spec.paths.length === 1
            title: one ? d.spec.info.name || "/" : Shell.countText(d.spec.paths.length, "element", "elementy", "elementów")
            buttons: [{ id: "no", label: "Zamknij", kind: "accent" }]
            onClicked: d.close()
            onRejected: d.close()
            Keys.onReturnPressed: d.close()
            Repeater {
                model: {
                    var i = d.spec.info, r = [["Rozmiar", Shell.measured]]
                    if (one) r = [["Typ", i.type + (i.isDir ? "" : " (" + i.mime + ")")]].concat(r, [["Położenie", i.dir]], i.target ? [["Wskazuje na", i.target]] : [],
                                  [["Zmieniony", Shell.timeText(i.modified)], ["Właściciel", i.owner], ["Uprawnienia", i.rights]])
                    else r.push(["Położenie", Folder.path])
                    return r
                }
                Item {
                    id: pr
                    required property var modelData
                    width: parent.width; height: Math.max(22, val.implicitHeight)
                    Label { width: 110; text: pr.modelData[0]; secondary: true }
                    Label { id: val; x: 118; width: parent.width - x; text: pr.modelData[1]; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
                }
            }
        }
    }

    // ---------- zajęta nazwa ----------
    Dialog {
        id: clash
        visible: false
        anchors.centerIn: parent
        width: Math.min(520, d.width - 2 * Style.s4)
        readonly property var i: d.clashInfo
        title: i.bothFolders ? "Katalog o tej nazwie już istnieje" : "Taka nazwa już istnieje"
        text: "„" + (i.name || "") + "” jest już w „" + (i.dir || "") + "”."
              + (i.bothFolders ? " Połączenie doda do niego brakujące pliki; o zajęte nazwy zapytam osobno." : "")
        buttons: (i.canReplace ? [{ id: FileOps.Replace, label: i.bothFolders ? "Połącz" : "Zastąp", kind: i.bothFolders ? "accent" : "danger" }] : [])
                 .concat([{ id: FileOps.KeepBoth, label: "Zachowaj oba" }, { id: FileOps.Skip, label: "Pomiń" }, { id: FileOps.Cancel, label: "Przerwij", kind: "subtle" }])
        onClicked: (id) => d.answer(id)
        onRejected: d.answer(FileOps.Cancel)
        Label { visible: !clash.i.bothFolders; width: parent.width; secondary: true
                text: visible && clash.i.name ? "Nowy: " + Shell.sizeText(clash.i.sourceSize) + ", " + Shell.timeText(clash.i.sourceTime)
                      + "\nObecny: " + Shell.sizeText(clash.i.targetSize) + ", " + Shell.timeText(clash.i.targetTime) : "" }
        Item {
            width: parent.width; height: Style.controlHeight
            Label { anchors.verticalCenter: parent.verticalCenter; text: clash.i.bothFolders ? "Tak samo z kolejnymi katalogami" : "Tak samo z kolejnymi plikami" }
            Switch { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: d.forAll; onToggled: d.forAll = !d.forAll }
        }
    }
}
