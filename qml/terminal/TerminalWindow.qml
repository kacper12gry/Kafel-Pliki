import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelTerminal.Core

// Terminal: karty, a w nich powłoka albo polecenie podane przy starcie.
Window {
    id: win
    width: Math.min(880, Screen.width - 20); height: Math.min(560, Screen.height - 90)
    minimumWidth: 320; minimumHeight: 200
    visible: true
    title: term ? term.title : ""
    color: Style.bg

    SystemLook {}

    property var startCommand: []
    property string startDir
    property int current: -1
    property int serial: 0
    readonly property int normalSize: 14
    property int size: normalSize
    property bool sure: false                               // o działające programy już zapytano
    readonly property var tab: { views.count; return current >= 0 ? views.itemAt(current) : null }
    readonly property Terminal term: tab ? tab.term : null
    readonly property bool busy: ask.visible || about.visible

    ListModel { id: model }

    function focusTerm() { if (term && !busy) term.forceActiveFocus() }
    function add(command, dir) {
        pending = { command: command, dir: dir }
        model.append({ key: ++serial, called: false })
        show(model.count - 1)
    }
    property var pending: ({ command: [], dir: "" })
    function show(row) { if (row < 0 || row >= model.count) return; current = row; model.setProperty(row, "called", false); focusTerm() }
    function drop(row) {
        if (model.count === 1) { sure = true; win.close(); return }
        const next = row < current || (row === current && row === model.count - 1) ? current - 1 : current
        current = -1
        model.remove(row)
        show(next)
    }
    function dropKey(key) { for (let i = 0; i < model.count; ++i) if (model.get(i).key === key) { drop(i); return } }
    function closeTab(row) {
        const it = views.itemAt(row)
        if (!it) return
        const key = it.key, what = it.term.busyWith()
        if (what === "") { drop(row); return }
        show(row)
        ask.open(qsTr("Zamknąć kartę?"), qsTr("Nadal działa w niej „%1”. Zamknięcie go przerwie.").arg(what),
                 [{ id: "yes", label: qsTr("Zamknij"), kind: "danger" }, { id: "no", label: qsTr("Anuluj") }], (id) => { if (id === "yes") dropKey(key) })
    }
    onClosing: (e) => {
        if (sure) return
        const names = []
        for (let i = 0; i < views.count; ++i) { const n = views.itemAt(i).term.busyWith(); if (n !== "" && names.indexOf(n) < 0) names.push(n) }
        if (!names.length && !ask.visible) return
        e.accepted = false
        if (!ask.visible)
            ask.open(qsTr("Zamknąć terminal?"), qsTr("Nadal działa: %1. Zamknięcie okna to przerwie.").arg(names.join(", ")),
                     [{ id: "yes", label: qsTr("Zamknij"), kind: "danger" }, { id: "no", label: qsTr("Anuluj") }], (id) => { if (id === "yes") { sure = true; win.close() } })
    }
    function setSize(s) { size = Math.max(7, Math.min(40, s)); Shell.setPref("size", size) }
    function paste() {
        if (!term.pasteNeedsAsking()) { term.paste(); return }
        const text = term.clipboardText(), lines = text.trim().split("\n"), t = term
        ask.open(qsTr("Wkleić kilka wierszy?"), qsTr("Terminal może uruchomić każdy wiersz od razu jako polecenie (wierszy: %1):").arg(lines.length) + "\n\n"
                 + lines.slice(0, 6).map(l => l.length > 80 ? l.substring(0, 80) + "…" : l).join("\n") + (lines.length > 6 ? "\n…" : ""),
                 [{ id: "yes", label: qsTr("Wklej"), kind: "accent" }, { id: "no", label: qsTr("Anuluj") }], (id) => { if (id === "yes") t.paste() })
    }

    function act(id) {
        switch (id) {
        case "tab": add([], term ? term.directory() : startDir); break
        case "close": closeTab(current); break
        case "copy": term.copy(); break
        case "paste": paste(); break
        case "all": term.selectAll(); break
        case "find": find.open(); break
        case "clear": term.clearHistory(); break
        case "bigger": setSize(size + 1); break
        case "smaller": setSize(size - 1); break
        case "normal": setSize(normalSize); break
        case "about": about.visible = true; aboutBox.forceActiveFocus(); break
        default: if (id.startsWith("url:")) Qt.openUrlExternally(id.substring(4)); else if (id.startsWith("copy:")) Shell.copyText(id.substring(5))
        }
    }
    // Ctrl+litera należy do programu w terminalu, więc skróty okna mają Shift
    component Key: Shortcut { property string act; enabled: !win.busy; onActivated: win.act(act) }
    Key { sequence: "Ctrl+Shift+T"; act: "tab" }
    Key { sequence: "Ctrl+Shift+W"; act: "close" }
    Key { sequence: "Ctrl+Shift+C"; act: "copy" }
    Key { sequence: "Ctrl+Shift+V"; act: "paste" }
    Key { sequence: "Shift+Ins"; act: "paste" }
    Key { sequence: "Ctrl+Shift+A"; act: "all" }
    Key { sequence: "Ctrl+Shift+F"; act: "find" }
    Key { sequence: "Ctrl+Shift+K"; act: "clear" }
    Key { sequences: ["Ctrl++", "Ctrl+=", "Ctrl+Shift+="]; act: "bigger" }
    Key { sequence: "Ctrl+-"; act: "smaller" }
    Key { sequence: "Ctrl+0"; act: "normal" }
    Shortcut { sequence: "Ctrl+Shift+Q"; onActivated: win.close() }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; enabled: !win.busy && model.count > 1; onActivated: win.show((win.current + 1) % model.count) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; enabled: !win.busy && model.count > 1; onActivated: win.show((win.current + model.count - 1) % model.count) }
    Shortcut { sequence: "Shift+PgUp"; enabled: !win.busy; onActivated: win.term.scrollPages(-1) }
    Shortcut { sequence: "Shift+PgDown"; enabled: !win.busy; onActivated: win.term.scrollPages(1) }
    Shortcut { sequence: "Shift+Home"; enabled: !win.busy; onActivated: win.term.scrollTop = 0 }
    Shortcut { sequence: "Shift+End"; enabled: !win.busy; onActivated: win.term.scrollToEnd() }

    Component.onCompleted: {
        width = width; height = height
        size = Math.max(7, Math.min(40, Number(Shell.pref("size", normalSize)) || normalSize))
        add(startCommand, startDir)
    }

    Rectangle {
        id: strip
        width: parent.width; height: 36
        color: Style.nav
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.line }
        Row {
            id: tabs
            readonly property real room: strip.width - 80
            Repeater {
                model: model
                Item {
                    id: head
                    required property int index
                    required property bool called
                    readonly property bool on: win.current === index
                    readonly property string name: { views.count; const v = views.itemAt(index); return v ? v.term.title : "" }
                    Accessible.role: Accessible.PageTab
                    Accessible.name: name
                    Accessible.selected: on
                    Accessible.onPressAction: win.show(index)
                    width: Math.min(220, tabs.room / Math.max(1, model.count)); height: strip.height
                    Rectangle { anchors.fill: parent; anchors.bottomMargin: head.on ? 0 : 1; color: head.on ? Style.surface : hover.containsMouse ? Style.controlHover : "transparent" }
                    Rectangle { visible: head.on || head.called; width: parent.width; height: 2; color: head.called ? Style.warning : Style.accent }
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
                    Label { x: Style.s3; width: parent.width - x - 30; anchors.verticalCenter: parent.verticalCenter; secondary: !head.on
                            text: head.name; wrapMode: Text.NoWrap; elide: Text.ElideRight; textFormat: Text.PlainText }
                    MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                onClicked: (m) => { if (m.button === Qt.MiddleButton) win.closeTab(head.index); else win.show(head.index) } }
                    Button { anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26
                             kind: "subtle"; icon: "close"; tip: qsTr("Zamknij kartę"); activeFocusOnTab: false; onClicked: win.closeTab(head.index) }
                }
            }
            Button { anchors.verticalCenter: parent.verticalCenter; kind: "subtle"; icon: "plus"; tip: qsTr("Nowa karta (Ctrl+Shift+T)"); activeFocusOnTab: false; onClicked: win.act("tab") }
        }
        Button {
            id: more
            anchors.right: parent.right; anchors.rightMargin: Style.s1; anchors.verticalCenter: parent.verticalCenter
            kind: "subtle"; icon: "more"; tip: qsTr("Więcej"); activeFocusOnTab: false
            onClicked: menu.openAt(mapToItem(null, 0, height), [
                { id: "tab", label: qsTr("Nowa karta") }, { id: "find", label: qsTr("Szukaj…") }, { id: "clear", label: qsTr("Wyczyść historię") }, { separator: true },
                { id: "bigger", label: qsTr("Większy tekst") }, { id: "smaller", label: qsTr("Mniejszy tekst") },
                { id: "normal", label: qsTr("Domyślna wielkość tekstu"), enabled: win.size !== win.normalSize }, { separator: true }, { id: "about", label: qsTr("O programie") }], win.act)
        }
    }

    Item {
        anchors { left: parent.left; right: parent.right; top: strip.bottom; bottom: find.visible ? find.top : parent.bottom }
        Repeater {
            id: views
            model: model
            TerminalTab {
                required property int index
                required property int key
                anchors.fill: parent
                visible: win.current === index
                command: win.pending.command; dir: win.pending.dir
                term.fontSize: win.size
                Connections { target: term; function onBell() { if (win.current !== index) model.setProperty(index, "called", true); if (!win.active) win.alert(0) } }
                onDone: win.dropKey(key)
                onZoom: (by) => win.setSize(win.size + by)
                onMenuWanted: (x, y) => {
                    const url = term.urlAt(x, y), items = []
                    if (url !== "") items.push({ id: "url:" + url, label: qsTr("Otwórz adres"), icon: "external" }, { id: "copy:" + url, label: qsTr("Kopiuj adres"), icon: "copy" }, { separator: true })
                    items.push({ id: "copy", label: qsTr("Kopiuj"), icon: "copy", enabled: term.selected }, { id: "paste", label: qsTr("Wklej"), icon: "paste", enabled: term.clipboardText() !== "" }, { separator: true },
                               { id: "all", label: qsTr("Zaznacz wszystko") }, { id: "find", label: qsTr("Szukaj…"), icon: "search" }, { id: "tab", label: qsTr("Nowa karta"), icon: "plus" })
                    menu.openAt(mapToItem(null, x, y), items, win.act)
                }
            }
        }
        DropArea {                                          // upuszczone pliki: ich ścieżki, gotowe do użycia w poleceniu
            anchors.fill: parent
            onDropped: (e) => {
                const text = e.hasUrls ? Shell.localPaths(e.urls).map(p => /^[\w\/.,+@%:-]+$/.test(p) ? p : "'" + p.replace(/'/g, "'\\''") + "'").join(" ") + " " : ""
                if (text.trim() === "") return
                win.term.insert(text)
                e.accept(Qt.CopyAction)
                win.focusTerm()
            }
        }
    }

    FindBar {
        id: find
        objectName: "find"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        visible: false
        term: win.term
        onClosed: win.focusTerm()
    }

    MouseArea {
        id: menu
        objectName: "menu"
        property var handler: null
        anchors.fill: parent
        visible: false
        acceptedButtons: Qt.AllButtons
        onPressed: hide()
        onWheel: (w) => w.accepted = true
        function hide() { visible = false; win.focusTerm() }
        function openAt(p, items, f) {
            handler = f; list.items = items; visible = true
            list.x = Math.max(4, Math.min(p.x, win.width - list.width - 4))
            list.y = Math.max(4, Math.min(p.y, win.height - list.height - 4))
            list.forceActiveFocus()
        }
        MenuList {
            id: list
            maxHeight: win.height - 40
            Keys.onEscapePressed: menu.hide()
            onTriggered: (item) => { const f = menu.handler; menu.hide(); f(item.id) }
        }
    }

    Rectangle {
        id: ask
        objectName: "ask"
        property var handler: null
        anchors.fill: parent
        visible: false
        color: Style.scrim
        function open(title, text, buttons, f) { dialog.title = title; dialog.text = text; dialog.buttons = buttons; handler = f; visible = true; dialog.forceActiveFocus() }
        function answer(id) { const f = handler; handler = null; visible = false; win.focusTerm(); if (f) f(id) }
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
        Dialog { id: dialog; anchors.centerIn: parent; width: Math.min(460, parent.width - 40); onRejected: ask.answer("no"); onClicked: (id) => ask.answer(id)
                 Keys.onReturnPressed: ask.answer(buttons[0].kind === "danger" ? "no" : buttons[0].id) }
    }
    Rectangle {
        id: about
        objectName: "about"
        anchors.fill: parent
        visible: false
        color: Style.scrim
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
        AboutDialog {
            id: aboutBox
            anchors.centerIn: parent; width: Math.min(420, parent.width - 40)
            icon: "qrc:/icons/kafel-terminal.svg"; name: qsTr("Terminal"); website: "https://github.com/kacper12gry/Kafel-Pliki"
            description: qsTr("Terminal Kafla")
            onClosed: { about.visible = false; win.focusTerm() }
        }
    }
}
