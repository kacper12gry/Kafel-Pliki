import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelEdytor.Core

// Edytor tekstu: działania, karty, tekst, szukanie i pasek stanu.
Window {
    id: win
    width: Math.min(900, Screen.width - 20); height: Math.min(700, Screen.height - 90)
    minimumWidth: 440; minimumHeight: 320
    visible: true
    title: doc ? (doc.modified ? "• " : "") + doc.name : ""
    color: Style.bg

    SystemLook {}

    property var startPaths: []
    property int recovered: 0
    property int current: -1
    property var doc: null
    readonly property var view: { views.count; return current >= 0 ? views.itemAt(current) : null }
    property bool wrap: true
    readonly property int normalSize: 14
    property int size: normalSize
    property string note: ""
    property string noteKind: "info"
    property bool sure: false                               // o niezapisane już zapytano
    property var after: null                                // co zrobić po wybraniu pliku: (ścieżka) => …
    readonly property bool busy: ask.visible || goLine.visible || about.visible || Editor.choosing

    function tell(kind, text) { note = text; noteKind = kind; hideNote.restart() }
    function sync() { doc = current >= 0 && current < Editor.count ? Editor.at(current) : null; focusText() }
    function show(row) { if (row < 0) return; current = row; sync() }
    function focusText() { if (view && !busy) view.edit.forceActiveFocus() }
    function rowOf(d) { for (let i = 0; i < Editor.count; ++i) if (Editor.at(i) === d) return i; return -1 }
    function folder() { return doc && doc.path !== "" ? doc.path.substring(0, doc.path.lastIndexOf("/")) || "/" : "" }
    function openPaths(paths) {
        const blank = Editor.count === 1 && doc && doc.path === "" && !doc.modified ? doc : null
        let row = -1
        for (const p of paths) { const r = Editor.openFile(p); if (r >= 0) row = r }
        if (row < 0) return
        const d = Editor.at(row)
        if (blank && blank !== d) Editor.close(rowOf(blank))
        show(rowOf(d))
    }
    function setSize(s) { size = Math.max(9, Math.min(36, s)); Shell.setPref("size", size) }
    function setWrap(on) { wrap = on; Shell.setPref("wrap", on) }

    // ---- zapis; then() dopiero po udanym
    function save(d, then) { if (d.path === "") saveAs(d, then); else saved(d, d.save(), d.path, then) }
    function saveAs(d, then) {
        if (Editor.choosing) return
        after = (path) => saved(d, d.saveAs(path), path, then)
        Editor.choose(true, folder(), d.path === "" ? d.name + ".txt" : d.name)
    }
    function saved(d, r, path, then) {
        if (r.ok) { if (then) then(); return }
        if (r.strange !== undefined)
            ask.open(qsTr("Zapisać w UTF-8?"), qsTr("Znaku „%1” nie ma w kodowaniu %2.").arg(r.strange).arg(d.encoding),
                     [{ id: "yes", label: qsTr("Zapisz w UTF-8"), kind: "accent" }, { id: "no", label: qsTr("Anuluj") }],
                     (id) => { if (id === "yes") { d.encoding = "UTF-8"; saved(d, path === d.path ? d.save() : d.saveAs(path), path, then) } })
        else if (r.stale)
            ask.open(qsTr("Plik zmienił inny program"), qsTr("„%1” na dysku ma nowszą treść. Nadpisanie ją usunie.").arg(d.name),
                     [{ id: "over", label: qsTr("Nadpisz"), kind: "danger" }, { id: "as", label: qsTr("Zapisz jako…") }, { id: "no", label: qsTr("Anuluj") }],
                     (id) => { if (id === "over") saved(d, d.save(true), path, then); else if (id === "as") saveAs(d, then) })
        else tell("error", qsTr("Nie udało się zapisać: %1").arg(r.error))
    }
    function askSave(d, then) {                             // then() także po „Nie zapisuj”
        show(rowOf(d))
        ask.open(qsTr("Zapisać zmiany?"), qsTr("„%1” ma niezapisane zmiany.").arg(d.name),
                 [{ id: "yes", label: qsTr("Zapisz"), kind: "accent" }, { id: "drop", label: qsTr("Nie zapisuj") }, { id: "no", label: qsTr("Anuluj") }],
                 (id) => { if (id === "yes") save(d, then); else if (id === "drop") then() })
    }
    function closeTab(row) {
        const d = Editor.at(row)
        if (!d) return
        const go = () => {
            const r = rowOf(d)
            if (Editor.count === 1) { sure = true; win.close(); return }
            Editor.close(r)
            if (r < current || current >= Editor.count) --current
            sync()
        }
        if (d.modified) askSave(d, go); else go()
    }
    function quit(from) {
        for (let i = from; i < Editor.count; ++i) if (Editor.at(i).modified) { askSave(Editor.at(i), () => quit(i + 1)); return }
        sure = true
        win.close()
    }
    onClosing: (e) => {
        if (sure) return
        let any = busy
        for (let i = 0; i < Editor.count; ++i) any = any || Editor.at(i).modified
        if (!any) return                                    // close() w trakcie zamykania Qt pomija, więc zgoda od razu tutaj
        e.accepted = false
        if (!busy) quit(0)
    }

    function act(id) {
        const e = view ? view.edit : null
        switch (id) {
        case "new": show(Editor.newText()); break
        case "open": after = null; Editor.choose(false, folder(), ""); break
        case "save": save(doc); break
        case "saveAs": saveAs(doc); break
        case "close": closeTab(current); break
        case "undo": e.undo(); break
        case "redo": e.redo(); break
        case "cut": e.cut(); break
        case "copy": e.copy(); break
        case "paste": e.paste(); break
        case "all": e.selectAll(); break
        case "find": search.open(false); break
        case "replace": search.open(true); break
        case "line": goLine.open(); break
        case "wrap": setWrap(!wrap); break
        case "bigger": setSize(size + 1); break
        case "smaller": setSize(size - 1); break
        case "normal": setSize(normalSize); break
        case "about": about.visible = true; aboutBox.forceActiveFocus(); break
        }
    }
    component Key: Shortcut { property string act; enabled: !win.busy; onActivated: win.act(act) }
    Key { sequence: "Ctrl+N"; act: "new" }
    Key { sequence: "Ctrl+T"; act: "new" }
    Key { sequence: "Ctrl+O"; act: "open" }
    Key { sequence: "Ctrl+S"; act: "save" }
    Key { sequence: "Ctrl+Shift+S"; act: "saveAs" }
    Key { sequence: "Ctrl+W"; act: "close" }
    Key { sequence: "Ctrl+F"; act: "find" }
    Key { sequence: "Ctrl+H"; act: "replace" }
    Key { sequence: "Ctrl+G"; act: "line" }
    Key { sequence: "Alt+Z"; act: "wrap" }
    Key { sequences: ["Ctrl++", "Ctrl+="]; act: "bigger" }
    Key { sequence: "Ctrl+-"; act: "smaller" }
    Key { sequence: "Ctrl+0"; act: "normal" }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; enabled: !win.busy; onActivated: win.show((win.current + 1) % Editor.count) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; enabled: !win.busy; onActivated: win.show((win.current + Editor.count - 1) % Editor.count) }
    Shortcut { sequence: "F3"; enabled: !win.busy; onActivated: if (search.visible) search.go(false); else search.open(false) }
    Shortcut { sequence: "Shift+F3"; enabled: !win.busy && search.visible; onActivated: search.go(true) }

    Component.onCompleted: {
        width = width; height = height
        size = Math.max(9, Math.min(36, Number(Shell.pref("size", normalSize)) || normalSize))
        wrap = Shell.pref("wrap", "true").toString() === "true"
        openPaths(startPaths)
        if (!Editor.count) Editor.newText()
        if (current < 0) show(Editor.count - 1)
        if (recovered) tell("warning", qsTr("Odzyskane teksty z niezapisanymi zmianami: %1").arg(recovered))
    }
    onActiveChanged: if (active) Editor.checkAll()
    onViewChanged: focusText()
    Timer { interval: 3000; repeat: true; running: win.active; onTriggered: Editor.checkAll() }
    Timer { id: hideNote; interval: 8000; onTriggered: win.note = "" }
    Connections {
        target: Editor
        function onFailed(path, error) { win.tell("error", path === "" ? error : qsTr("Nie da się otworzyć „%1”: %2").arg(path.substring(path.lastIndexOf("/") + 1)).arg(error)) }
        function onChosen(paths, save) {
            const f = win.after
            win.after = null
            if (paths.length) { if (save && f) f(paths[0]); else if (!save) win.openPaths(paths) }
            win.focusText()
        }
    }

    Rectangle {
        id: tools
        width: parent.width; height: 44
        color: Style.nav
        component Tool: Button { kind: "subtle"; activeFocusOnTab: false }
        Row {
            x: Style.s2; anchors.verticalCenter: parent.verticalCenter
            Tool { icon: "plus"; text: qsTr("Nowy"); onClicked: win.act("new") }
            Tool { icon: "folder"; text: qsTr("Otwórz"); onClicked: win.act("open") }
            Tool { objectName: "save"; icon: "check"; text: qsTr("Zapisz"); enabled: !!win.doc && (win.doc.modified || win.doc.path === ""); onClicked: win.act("save") }
        }
        Row {
            anchors.right: parent.right; anchors.rightMargin: Style.s2; anchors.verticalCenter: parent.verticalCenter
            Tool { icon: "undo"; tip: qsTr("Cofnij"); enabled: !!win.view && win.view.edit.canUndo; onClicked: win.act("undo") }
            Tool { icon: "redo"; tip: qsTr("Ponów"); enabled: !!win.view && win.view.edit.canRedo; onClicked: win.act("redo") }
            Tool { icon: "search"; tip: qsTr("Szukaj"); checked: search.visible; onClicked: if (search.visible) search.close(); else win.act("find") }
            Tool {
                id: more
                icon: "more"; tip: qsTr("Więcej")
                onClicked: menu.open(more, [
                    { id: "saveAs", label: qsTr("Zapisz jako…") }, { separator: true },
                    { id: "replace", label: qsTr("Zamień…") }, { id: "line", label: qsTr("Przejdź do wiersza…") }, { separator: true },
                    { id: "wrap", label: qsTr("Zawijanie wierszy"), checked: win.wrap },
                    { id: "bigger", label: qsTr("Większy tekst") }, { id: "smaller", label: qsTr("Mniejszy tekst") },
                    { id: "normal", label: qsTr("Domyślna wielkość tekstu"), enabled: win.size !== win.normalSize }, { separator: true },
                    { id: "about", label: qsTr("O programie") }], win.act)
            }
        }
    }

    Item {
        id: tabs
        anchors.top: tools.bottom
        width: parent.width; height: visible ? 36 : 0
        visible: Editor.count > 1
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.line }
        Row {
            Repeater {
                model: Editor
                Item {
                    id: tab
                    required property int index
                    required property var document
                    readonly property bool on: win.current === index
                    Accessible.role: Accessible.PageTab
                    Accessible.name: document.name
                    Accessible.selected: on
                    Accessible.onPressAction: win.show(index)
                    width: Math.min(220, tabs.width / Math.max(1, Editor.count)); height: tabs.height
                    Rectangle { anchors.fill: parent; anchors.bottomMargin: tab.on ? 0 : 1; color: tab.on ? Style.surface : tma.containsMouse ? Style.controlHover : "transparent" }
                    Rectangle { visible: tab.on; width: parent.width; height: 2; color: Style.accent }
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }
                    Label { x: Style.s3; width: parent.width - x - 30; anchors.verticalCenter: parent.verticalCenter; secondary: !tab.on
                            text: (tab.document.modified ? "• " : "") + tab.document.name; wrapMode: Text.NoWrap; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                    MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                onClicked: (m) => { if (m.button === Qt.MiddleButton) win.closeTab(tab.index); else win.show(tab.index) } }
                    Button { anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26
                             kind: "subtle"; icon: "close"; tip: qsTr("Zamknij kartę"); activeFocusOnTab: false; onClicked: win.closeTab(tab.index) }
                }
            }
        }
    }

    Item {
        id: area
        anchors { left: parent.left; right: parent.right; top: tabs.bottom; bottom: notes.top }
        Repeater {
            id: views
            model: Editor
            TextView {
                required property int index
                anchors.fill: parent
                visible: win.current === index
                wrap: win.wrap; size: win.size
                onMenuWanted: (x, y) => {
                    const some = edit.selectedText !== ""
                    menu.openAt(mapToItem(null, x, y), [
                        { id: "undo", label: qsTr("Cofnij"), icon: "undo", enabled: edit.canUndo }, { id: "redo", label: qsTr("Ponów"), icon: "redo", enabled: edit.canRedo }, { separator: true },
                        { id: "cut", label: qsTr("Wytnij"), icon: "cut", enabled: some }, { id: "copy", label: qsTr("Kopiuj"), icon: "copy", enabled: some },
                        { id: "paste", label: qsTr("Wklej"), icon: "paste", enabled: edit.canPaste }, { separator: true }, { id: "all", label: qsTr("Zaznacz wszystko") }], win.act)
                }
            }
        }
        DropArea {
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: (e) => { win.openPaths(e.urls.map(u => decodeURIComponent(u.toString())).filter(u => u.startsWith("file://")).map(u => u.substring(7))); e.accept(Qt.CopyAction) }
        }
    }

    Column {
        id: notes
        anchors { left: parent.left; right: parent.right; bottom: search.visible ? search.top : status.top }
        InfoBar {
            objectName: "staleBar"
            visible: !!win.doc && win.doc.stale
            kind: "warning"
            text: !win.doc ? "" : win.doc.missing ? qsTr("Tego pliku nie ma już na dysku. Zapisanie utworzy go na nowo.") : qsTr("Ten plik zmienił inny program, a tutaj są niezapisane zmiany.")
            Button { visible: !!win.doc && !win.doc.missing; text: qsTr("Wczytaj z dysku"); activeFocusOnTab: false; onClicked: win.reload("") }
        }
        InfoBar {
            visible: !!win.doc && win.doc.modified && !win.doc.exact
            text: qsTr("Ten plik ma różne końce wierszy. Po zapisaniu wszystkie będą takie same.")
        }
        InfoBar { visible: win.note !== ""; kind: win.noteKind; text: win.note }
    }
    function reload(encoding) {
        const e = doc.reload(encoding)
        if (e !== "") tell("error", e)
    }

    SearchBar {
        id: search
        objectName: "search"
        anchors { left: parent.left; right: parent.right; bottom: status.top }
        visible: false
        view: win.view
        onClosed: win.focusText()
        onTold: (text) => win.tell("info", text)
    }

    Rectangle {
        id: status
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 34
        color: Style.nav
        Rectangle { width: parent.width; height: 1; color: Style.line }
        component Part: Button { kind: "subtle"; activeFocusOnTab: false; height: 28; anchors.verticalCenter: parent.verticalCenter }
        Part { objectName: "place"; x: Style.s1; text: win.view ? qsTr("Wiersz %1, kolumna %2").arg(win.view.line).arg(win.view.column) : ""; onClicked: win.act("line") }
        Row {
            anchors.right: parent.right; anchors.rightMargin: Style.s1; height: parent.height
            Part {
                id: ends
                text: win.doc && win.doc.crlf ? "CRLF" : "LF"
                onClicked: menu.open(ends, [{ label: qsTr("Końce wierszy"), header: true }, { id: "lf", label: "LF (Linux, macOS)", checked: !win.doc.crlf }, { id: "crlf", label: "CRLF (Windows)", checked: win.doc.crlf }],
                                     (id) => win.doc.crlf = id === "crlf")
            }
            Part {
                id: enc
                text: win.doc ? win.doc.encoding : ""
                onClicked: {
                    const items = [{ label: qsTr("Zapisuj w kodowaniu"), header: true }]
                    for (const e of Editor.encodings) items.push({ id: e, label: e, checked: win.doc.encoding === e })
                    if (win.doc.path !== "" && !win.doc.modified) {
                        items.push({ separator: true }, { label: qsTr("Złe litery? Odczytaj jako"), header: true })
                        for (const e of Editor.encodings.slice(0, 3)) items.push({ id: "read:" + e, label: e })
                    }
                    menu.open(enc, items, (id) => { if (id.startsWith("read:")) win.reload(id.substring(5)); else win.doc.encoding = id })
                }
            }
        }
    }

    // ---- menu
    MouseArea {
        id: menu
        property var handler: null
        anchors.fill: parent
        visible: false
        acceptedButtons: Qt.AllButtons
        onPressed: hide()
        onWheel: (w) => w.accepted = true
        function hide() { visible = false; win.focusText() }
        function openAt(p, items, f) {
            handler = f; list.items = items; visible = true
            list.x = Math.max(4, Math.min(p.x, win.width - list.width - 4))
            list.y = Math.max(4, Math.min(p.y, win.height - list.height - 4))
            list.forceActiveFocus()
        }
        function open(from, items, f) {
            const p = from.mapToItem(null, 0, from.height)
            openAt(Qt.point(p.x, p.y), items, f)
            if (p.y > win.height / 2) list.y = Math.max(4, p.y - from.height - list.height)
        }
        MenuList {
            id: list
            maxHeight: win.height - 40
            Keys.onEscapePressed: menu.hide()
            onTriggered: (item) => { const f = menu.handler; menu.hide(); f(item.id) }
        }
    }

    // ---- pytania
    Rectangle {
        id: ask
        objectName: "ask"
        property var handler: null
        anchors.fill: parent
        visible: false
        color: Style.scrim
        function open(title, text, buttons, f) { dialog.title = title; dialog.text = text; dialog.buttons = buttons; handler = f; visible = true; dialog.forceActiveFocus() }
        function answer(id) { const f = handler; handler = null; visible = false; win.focusText(); if (f) f(id) }
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
        Dialog { id: dialog; anchors.centerIn: parent; width: Math.min(460, parent.width - 40); onRejected: ask.answer("no"); onClicked: (id) => ask.answer(id)
                 Keys.onReturnPressed: ask.answer(buttons[0].kind === "danger" ? "no" : buttons[0].id) }
    }
    Rectangle {
        id: goLine
        objectName: "goLine"
        anchors.fill: parent
        visible: false
        color: Style.scrim
        function open() { number.text = ""; visible = true; number.forceActiveFocus() }
        function done(go) { const n = parseInt(number.text); visible = false; if (go && n > 0) win.view.goTo(n); else win.focusText() }
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
        Dialog {
            anchors.centerIn: parent; width: 320
            title: qsTr("Przejdź do wiersza")
            buttons: [{ id: "go", label: qsTr("Przejdź"), kind: "accent" }, { id: "no", label: qsTr("Anuluj") }]
            onRejected: goLine.done(false)
            onClicked: (id) => goLine.done(id === "go")
            TextField { id: number; objectName: "number"; width: parent.width; placeholder: win.view ? "1–" + win.doc.lines() : ""; onAccepted: goLine.done(true) }
        }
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
            icon: "qrc:/icons/kafel-edytor.svg"; name: qsTr("Edytor tekstu"); website: "https://github.com/kacper12gry/Kafel-Pliki"
            description: qsTr("Edytor tekstu Kafla")
            onClosed: { about.visible = false; win.focusText() }
        }
    }
    Rectangle { anchors.fill: parent; visible: Editor.choosing; color: Style.scrim; MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true } }
}
