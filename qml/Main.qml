import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelPliki.Core

Window {
    id: win
    width: Math.min(1060, Screen.width - 20); height: Math.min(680, Screen.height - 90)
    minimumWidth: 420; minimumHeight: 300
    visible: true
    title: titleOf(Folder.path)
    color: Style.bg

    SystemLook {}

    property bool grid: true
    readonly property var iconSizes: [48, 64, 96, 128, 192]
    property int iconSize: 64
    function zoom(step) {
        if (!grid) return
        iconSize = iconSizes[Math.max(0, Math.min(iconSizes.length - 1, iconSizes.indexOf(iconSize) + step))]
        Shell.setPref("iconSize", iconSize)
    }
    function titleOf(p) { return p === Places.trash ? "Kosz" : p === Places.home ? "Katalog domowy" : p.split("/").pop() || "/" }

    // ---------- karty: bieżąca żyje w Folder/back/forward, pozostałe są tu zapamiętane ----------
    property var tabs: [{ path: "", back: [], forward: [], item: "" }]
    property int tab: 0
    function remember() { var t = tabs.slice(); t[tab] = { path: Folder.path, back: back, forward: forward, item: view.currentPath() }; return t }
    function recall(i) { var t = tabs[i]; tab = i; back = t.back; forward = t.forward; Folder.clearSelection(); show(t.path, t.item) }
    function newTab(path, behind) {
        var t = remember()
        t.splice(tab + 1, 0, { path: path, back: [], forward: [], item: "" })
        tabs = t
        if (!behind) recall(tab + 1)
    }
    function switchTab(i) { if (i === tab || i < 0 || i >= tabs.length) return; tabs = remember(); recall(i) }
    function closeTab(i) {
        if (tabs.length === 1) { close(); return }
        var t = remember(), was = tab
        t.splice(i, 1)
        if (i !== was) { if (i < was) tab = was - 1; tabs = t; return }
        tab = Math.min(was, t.length - 1)
        tabs = t
        recall(tab)
    }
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
        if (path === Folder.path) {
            if (Folder.search !== "") Folder.startSearch("")        // powrót z wyników szukania w tym samym katalogu
            else { var i = Folder.indexOf(item); arriveAt = ""; if (i >= 0) { view.setCurrent(i); Folder.select(i) } }
        }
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
        for (var d of dirs.reverse()) newTab(d, true)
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
        iconSize = Shell.pref("iconSize", 64)
        if (iconSizes.indexOf(iconSize) < 0) iconSize = 64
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
            else if (kind === FileOps.Extract && results.length) win.notify("success", "Wypakowano: " + results.map(r => r.split("/").pop()).join(", "))
            else if (kind === FileOps.Compress && results.length) win.notify("success", "Utworzono „" + results[0].split("/").pop() + "”.")
            else if (kind === 5 && results.length) win.notify("success", "Przywrócono z kosza.")
        }
        function onConflict(info) { dialogs.conflict(info) }
    }

    Connections {
        target: Disks
        function onOpened(path) { win.go(path) }
        function onPasswordNeeded(volume, label) { dialogs.unlock(volume, label) }
        function onUnlocked() { dialogs.close() }
        function onUnlockFailed(volume, message) { dialogs.unlockFailed(message) }
        function onWriting(drive, name) { win.notify("info", "Kończę zapis na „" + name + "”. Nie odłączaj go jeszcze.") }
        function onEjected(name) { win.notify("success", "Można odłączyć „" + name + "”.") }
        function onFailed(title, message) { dialogs.ask({ title: title, text: message, accept: "Zamknij", only: true, action: () => {} }) }
    }
    function eject(drive) {
        var d = Disks.drive(drive)
        if (FileOps.busy) { notify("warning", "Trwa operacja na plikach – poczekaj, aż się skończy."); return }
        for (var v of d.volumes) if (v.path && (Folder.path + "/").startsWith(v.path + "/")) { show(Places.home, ""); break }
        Disks.eject(drive)
    }

    Item {
        id: main
        anchors.fill: parent
        enabled: !dialogs.open
        Sidebar { id: side; visible: win.width >= 700; width: visible ? 220 : 0; height: parent.height }
        Toolbar { id: bar; x: side.width; width: parent.width - x }
        TabBar { id: tabBar; x: side.width; y: bar.height; width: parent.width - x }
        FileView {
            id: view
            x: side.width; y: bar.height + tabBar.height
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
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+T"; onActivated: win.newTab(Folder.path, false) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+Tab"; onActivated: win.switchTab((win.tab + 1) % win.tabs.length) }
    Shortcut { enabled: !dialogs.open; sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab"]; onActivated: win.switchTab((win.tab + win.tabs.length - 1) % win.tabs.length) }
    Shortcut { enabled: !dialogs.open; sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.zoom(1) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+-"; onActivated: win.zoom(-1) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+W"; onActivated: win.closeTab(win.tab) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
}
