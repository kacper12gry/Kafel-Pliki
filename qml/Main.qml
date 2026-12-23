import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelPliki.Core

Window {
    id: win
    width: Math.min(1060, Screen.width - 20); height: Math.min(680, Screen.height - 90)
    minimumWidth: 420; minimumHeight: 300
    visible: true
    title: Folder.trashTop ? "Kosz" : (Folder.path.split("/").pop() || "/")
    color: Style.bg

    Binding { target: Style; property: "dark"; value: Look.dark }
    Binding { target: Style; property: "accent"; value: Look.accent }
    Binding { target: Style; property: "font"; value: Look.font }

    property bool grid: true
    property alias view: view
    property alias dialogs: dialogs
    property alias toolbar: bar
    readonly property bool canCreate: Folder.writable && !Folder.trash && Folder.search === ""

    // ---------- gdzie jesteśmy ----------
    property var back: []               // [{ path, item }] – item: na czym się było
    property var forward: []
    property string arriveAt: ""        // ten element będzie bieżący po wczytaniu

    function here() { return { path: Folder.path, item: view.currentPath() } }
    function go(path, item) {
        if (path === "") return
        if (path === Folder.path && Folder.search === "") { if (item) Folder.selectLater([item]); return }
        if (Folder.path !== "") { back = back.concat([here()]); forward = [] }
        show(path, item || "")
    }
    function show(path, item) {
        arriveAt = item
        bar.closeEditors()
        if (path === Folder.path) Folder.startSearch("")        // powrót z wyników szukania w tym samym katalogu
        else Folder.path = path
        view.forceActiveFocus()
    }
    function goBack() {
        if (Folder.search !== "") { bar.closeEditors(); Folder.startSearch(""); return }
        if (!back.length) return
        var t = back[back.length - 1]
        forward = forward.concat([here()]); back = back.slice(0, -1)
        show(t.path, t.item)
    }
    function goForward() {
        if (!forward.length) return
        var t = forward[forward.length - 1]
        back = back.concat([here()]); forward = forward.slice(0, -1)
        show(t.path, t.item)
    }
    readonly property bool canGoUp: Folder.path !== "/" && !Folder.trashTop
    function parentOf(p) { return p.substring(0, p.lastIndexOf("/")) || "/" }
    function goUp() { if (canGoUp) go(parentOf(Folder.path), Folder.path) }

    // ---------- działania ----------
    function openSelected() {
        var files = [], dirs = []
        for (var p of Folder.selected) (Folder.get(Folder.indexOf(p)).isDir ? dirs : files).push(p)
        if (dirs.length === 1 && !files.length) { go(dirs[0]); return }
        if (Folder.trash && files.length) { notify("warning", "Plik jest w koszu. Najpierw go przywróć."); return }
        if (files.length + dirs.length > 10) {
            dialogs.ask({ title: "Otworzyć naraz " + Shell.countText(files.length + dirs.length, "element", "elementy", "elementów") + "?",
                          accept: "Otwórz", action: () => win.openMany(files, dirs) })
        } else openMany(files, dirs)
    }
    function openMany(files, dirs) {
        for (var d of dirs) Apps.newWindow(d)
        if (!files.length) return
        var err = Apps.open(files)
        if (!err.length) return
        if (files.length === 1 && !Apps.defaultFor(Apps.mimeOf(files[0])).id) dialogs.openWith(files)
        else dialogs.errors("Nie wszystko się otworzyło", err)
    }
    function copySelected(cut) { if (!cut || Folder.writable) Shell.setClipboard(Folder.selected, cut) }
    function paste(dir) {
        var c = Shell.takeClipboard()
        if (!c.paths.length) return
        if (c.cut) FileOps.move(c.paths, dir); else FileOps.copy(c.paths, dir)
    }
    function trashSelected() {
        if (Folder.trash) deleteSelected()
        else if (Folder.selectedCount) FileOps.trash(Folder.selected)
    }
    function deleteSelected() {
        var sel = Folder.selected
        if (!sel.length) return
        dialogs.ask({ title: "Usunąć na zawsze?", danger: true, accept: "Usuń na zawsze",
                      text: (sel.length === 1 ? "„" + Folder.get(Folder.indexOf(sel[0])).name + "”" : Shell.countText(sel.length, "element", "elementy", "elementów"))
                            + " – tego nie da się cofnąć.",
                      action: () => FileOps.remove(sel) })
    }
    function emptyTrash() {
        dialogs.ask({ title: "Opróżnić kosz?", danger: true, accept: "Opróżnij", text: "Wszystko, co jest w koszu, zostanie usunięte na zawsze.",
                      action: () => FileOps.emptyTrash() })
    }
    function notify(kind, text, undo) { status.notify(kind, text, !!undo) }

    Component.onCompleted: {
        width = width; height = height
        grid = Shell.pref("grid", "true").toString() === "true"
        Folder.showHidden = Shell.pref("hidden", "false").toString() === "true"
        Folder.sortBy(Shell.pref("sortKey", "name"), Shell.pref("sortDescending", "false").toString() === "true")
        Folder.path = Shell.startPath
        if (Shell.startSelect !== "") Folder.selectLater([Shell.startSelect])
        view.forceActiveFocus()
    }
    onGridChanged: Shell.setPref("grid", grid)
    onClosing: (e) => {
        if (!FileOps.busy) return
        e.accepted = false
        dialogs.ask({ title: "Przerwać i zamknąć?", danger: true, accept: "Przerwij",
                      text: FileOps.title + " jeszcze trwa. To, co już gotowe, zostanie; źródła niedokończonych plików się nie zmienią.",
                      action: () => { FileOps.cancel(); win.quitWhenDone = true; win.maybeQuit() } })
    }
    property bool quitWhenDone: false
    function maybeQuit() { if (quitWhenDone && !FileOps.busy) Qt.quit() }

    Connections {
        target: Folder
        function onLoaded() {
            var i = win.arriveAt !== "" ? Folder.indexOf(win.arriveAt) : -1
            win.arriveAt = ""
            if (i >= 0) { view.setCurrent(i); Folder.select(i) } else if (view.currentIndex < 0) view.setCurrent(0)
        }
        function onRevealed(row) { view.setCurrent(row) }
        function onGone() {                                     // usunięty albo odłączony dysk: najbliższy istniejący wyżej
            if (Folder.path !== "/") { win.show(Folder.path.startsWith("/run/media/") ? Places.home : win.parentOf(Folder.path), "") }
        }
        function onViewChanged() {
            Shell.setPref("hidden", Folder.showHidden); Shell.setPref("sortKey", Folder.sortKey); Shell.setPref("sortDescending", Folder.descending)
        }
    }
    Connections {
        target: FileOps
        function onFinished(kind, results, errors) {
            win.maybeQuit()
            if (kind === 6) status.dismiss()
            if (results.length && results.some(r => win.parentOf(r) === Folder.path)) Folder.selectLater(results)
            if (errors.length) dialogs.errors("Nie wszystko się udało", errors)
            else if (kind === 2) win.notify("info", "Przeniesiono do kosza.", true)
            else if (kind === 1 && results.length) win.notify("info", "Przeniesiono " + Shell.countText(results.length, "element", "elementy", "elementów") + ".", true)
            else if (kind === 5 && results.length) win.notify("success", "Przywrócono z kosza.")
        }
        function onConflict(info) { dialogs.conflict(info) }
    }

    Item {
        id: main
        anchors.fill: parent
        enabled: !dialogs.open
        Sidebar { id: side; visible: win.width >= 700; width: visible ? 220 : 0; height: parent.height }
        Toolbar { id: bar; x: side.width; width: parent.width - x }
        FileView {
            id: view
            x: side.width; y: bar.height
            width: parent.width - x; height: parent.height - y - status.height
        }
        StatusBar { id: status; x: side.width; width: parent.width - x; anchors.bottom: parent.bottom }
    }
    Dialogs { id: dialogs; anchors.fill: parent; onClosed: view.forceActiveFocus() }

    // skróty działające także z pola tekstowego; reszta klawiszy – FileView
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+L"; onActivated: bar.editPath() }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+F"; onActivated: bar.focusSearch() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Left"; onActivated: win.goBack() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Right"; onActivated: win.goForward() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Up"; onActivated: win.goUp() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Home"; onActivated: win.go(Places.home) }
    Shortcut { enabled: !dialogs.open; sequence: "F5"; onActivated: Folder.refresh() }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+N"; onActivated: Apps.newWindow(Folder.path) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+1"; onActivated: win.grid = true }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+2"; onActivated: win.grid = false }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
}
