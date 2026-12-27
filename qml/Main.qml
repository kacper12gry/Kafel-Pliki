import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelPliki.Core

Window {
    id: win
    readonly property bool desktop: false
    readonly property bool choosing: Chooser.active          // okno wyboru plików dla innego programu
    width: Math.min(choosing ? 900 : 1060, Screen.width - 20); height: Math.min(choosing ? 600 : 680, Screen.height - 90)
    minimumWidth: 420; minimumHeight: 300
    visible: true
    title: choosing ? Chooser.title : titleOf(win.folder.path)
    color: Style.bg

    SystemLook {}

    property bool grid: true
    readonly property var iconSizes: [48, 64, 96, 128, 192]
    property int iconSize: 64
    property bool ownIcons: true                    // rysowane przez Kafla; false = motyw ikon systemu
    function zoom(step) {
        if (!grid) return
        iconSize = iconSizes[Math.max(0, Math.min(iconSizes.length - 1, iconSizes.indexOf(iconSize) + step))]
        Shell.setPref("iconSize", iconSize)
    }
    readonly property var share: Network.places.find(n => n.path !== "" && n.path === win.folder.path) || null    // jesteśmy w głównym katalogu udziału
    function titleOf(p) { var n = Network.remote(p) ? Network.places.find(n => n.path === p) : null; return n ? n.label : p === Places.trash ? qsTr("Kosz") : p === Places.home ? qsTr("Katalog domowy") : p.split("/").pop() || "/" }

    // ---------- panele ----------
    property var pane: first                        // aktywny
    readonly property var other: pane === first ? second : first
    readonly property var folder: pane.folder
    readonly property var view: pane.view
    property var leftPane: first                    // przy podziale nowy panel otwiera się po prawej
    property bool split: false
    readonly property bool canSplit: !choosing && win.width - side.width >= 480      // nie area: przy starcie treść okna nie ma jeszcze rozmiaru
    readonly property bool both: split && canSplit  // w wąskim oknie widać tylko aktywny
    property real ratio: 0.5
    property var dragFrom: null                     // katalog, z którego są przeciągane pliki

    function openSplit() {
        if (split || !canSplit) return
        leftPane = pane
        split = true
        other.folder.showHidden = folder.showHidden
        other.folder.sortBy(folder.sortKey, folder.descending)
        other.show(folder.path, "")
        Shell.setPref("split", true)
    }
    function closePane(p) {
        if (!split) return
        var stays = p === first ? second : first
        split = false
        stays.activate()
        p.reset()
        Shell.setPref("split", false)
    }
    function toggleSplit() { if (split) closePane(other); else { openSplit(); if (split) other.activate() } }
    function switchPane() { if (split) other.activate() }
    readonly property bool canSend: both && folder.selectedCount > 0 && !folder.trash && !other.folder.trash && other.folder.writable && other.folder.path !== folder.path
    function send(move) {
        if (!canSend || move && !folder.writable) return
        if (move) FileOps.move(folder.selected, other.folder.path); else FileOps.copy(folder.selected, other.folder.path)
    }

    readonly property var tabs: pane.tabs
    readonly property int tab: pane.tab
    function newTab(path, behind) { if (!choosing) pane.newTab(path, behind) }
    function go(path, item) { pane.go(path, item) }
    function goBack() { pane.goBack() }
    function goForward() { pane.goForward() }
    property alias dialogs: dialogs
    property alias toolbar: bar
    readonly property bool canCreate: win.folder.writable && !win.folder.trash && win.folder.search === ""

    readonly property bool canGoUp: win.folder.path !== "/" && !win.folder.trashTop && !share
    function parentOf(p) { return p.substring(0, p.lastIndexOf("/")) || "/" }
    function goUp() { if (canGoUp) go(Places.parentOf(win.folder.path), win.folder.path) }

    // ---------- działania ----------
    function openSelected() {
        if (choosing) { foot.open(); return }
        var files = [], dirs = []
        for (var p of win.folder.selected) (win.folder.get(win.folder.indexOf(p)).isDir ? dirs : files).push(p)
        if (dirs.length === 1 && !files.length) { go(dirs[0]); return }
        if (win.folder.trash && files.length) { notify("warning", qsTr("Plik jest w koszu. Najpierw go przywróć.")); return }
        if (files.length + dirs.length > 10) {
            dialogs.ask({ title: qsTr("Otworzyć naraz %n element?", "", files.length + dirs.length),
                          accept: qsTr("Otwórz"), action: () => win.openMany(files, dirs) })
        } else openMany(files, dirs)
    }
    function openMany(files, dirs) {
        for (var d of dirs.reverse()) newTab(d, true)
        if (!files.length) return
        var err = Apps.open(files)
        if (!err.length) return
        if (files.length === 1 && !Apps.defaultFor(Apps.mimeOf(files[0])).id) dialogs.openWith(files)
        else dialogs.errors(qsTr("Nie wszystko się otworzyło"), err)
    }
    function copySelected(cut) { if (!choosing && (!cut || win.folder.writable)) Shell.setClipboard(win.folder.selected, cut) }
    function paste(dir) {
        if (choosing) return
        var c = Shell.takeClipboard()
        if (!c.paths.length) return
        if (c.cut) FileOps.move(c.paths, dir); else FileOps.copy(c.paths, dir)
    }
    function trashSelected() {
        if (choosing) return
        if (win.folder.trash || Network.remote(win.folder.path)) deleteSelected()        // na serwerze i w telefonie nie ma kosza
        else if (win.folder.selectedCount) FileOps.trash(win.folder.selected)
    }
    function deleteSelected() {
        var sel = win.folder.selected
        if (!sel.length || choosing) return
        dialogs.ask({ title: qsTr("Usunąć na zawsze?"), danger: true, accept: qsTr("Usuń na zawsze"),
                      text: sel.length === 1 ? qsTr("„%1” – tego nie da się cofnąć.").arg(win.folder.get(win.folder.indexOf(sel[0])).name)
                                          : qsTr("%n element – tego nie da się cofnąć.", "", sel.length),
                      action: () => FileOps.remove(sel) })
    }
    function emptyTrash() {
        dialogs.ask({ title: qsTr("Opróżnić kosz?"), danger: true, accept: qsTr("Opróżnij"), text: qsTr("Wszystko, co jest w koszu, także na podłączonych dyskach, zostanie usunięte na zawsze."),
                      action: () => FileOps.emptyTrash() })
    }
    function notify(kind, text, undo) { status.notify(kind, text, !!undo) }

    Component.onCompleted: {
        width = width; height = height
        iconSize = Shell.pref("iconSize", 64)
        if (iconSizes.indexOf(iconSize) < 0) iconSize = 64
        ownIcons = Shell.pref("ownIcons", "true").toString() === "true"
        grid = Shell.pref("grid", "true").toString() === "true"
        win.folder.showHidden = Shell.pref("hidden", "false").toString() === "true"
        win.folder.sortBy(Shell.pref("sortKey", "name"), Shell.pref("sortDescending", "false").toString() === "true")
        win.folder.path = Shell.startPath
        if (Shell.startSelect !== "") win.folder.selectLater([Shell.startSelect])
        ratio = Number(Shell.pref("ratio", 0.5)) || 0.5
        view.forceActiveFocus()
        if (choosing) { foot.begin(); return }
        if (Shell.pref("split", "false").toString() === "true") {
            var where = Shell.pref("splitPath", "")
            openSplit()
            if (split && where !== "") other.show(where, "")
        }
    }
    onOwnIconsChanged: Shell.setPref("ownIcons", ownIcons)
    onGridChanged: Shell.setPref("grid", grid)
    onClosing: (e) => {
        if (choosing) { Chooser.cancel(); return }
        if (!FileOps.busy) return
        e.accepted = false
        dialogs.ask({ title: qsTr("Przerwać i zamknąć?"), danger: true, accept: qsTr("Przerwij"),
                      text: qsTr("%1 jeszcze trwa. To, co już gotowe, zostanie; źródła niedokończonych plików się nie zmienią.").arg(FileOps.title),
                      action: () => { FileOps.cancel(); win.quitWhenDone = true; win.maybeQuit() } })
    }
    property bool quitWhenDone: false
    function maybeQuit() { if (quitWhenDone && !FileOps.busy) Qt.quit() }

    Connections {
        target: FileOps
        function onFinished(kind, results, errors) {
            win.maybeQuit()
            dialogs.dropSecret()
            if (kind === 6) status.dismiss()
            for (var p of [first, second]) { var now = p.folder.path; if (now !== "" && results.some(r => win.parentOf(r) === now)) p.folder.selectLater(results) }
            if (errors.length) dialogs.errors(qsTr("Nie wszystko się udało"), errors)
            else if (kind === 2) win.notify("info", qsTr("Przeniesiono do kosza."), true)
            else if (kind === 1 && results.length) win.notify("info", qsTr("Przeniesiono %n element.", "", results.length), true)
            else if (kind === FileOps.Extract && results.length) win.notify("success", qsTr("Wypakowano: %1").arg(results.map(r => r.split("/").pop()).join(", ")))
            else if (kind === FileOps.Compress && results.length) win.notify("success", qsTr("Utworzono „%1”.").arg(results[0].split("/").pop()))
            else if (kind === 5 && results.length) win.notify("success", qsTr("Przywrócono z kosza."))
        }
        function onConflict(info) { dialogs.conflict(info) }
        function onPasswordNeeded(archive, wrong) { dialogs.askSecret(archive, wrong) }
    }
    Connections {
        target: Network
        function onOpened(path) { if (dialogs.connectingNow) dialogs.close(); win.go(path) }
        function onFailed(id, message) {
            if (dialogs.connectingNow) { dialogs.unlockFailed(message); return }
            var s = Network.split(id)
            if (!dialogs.open) dialogs.server(s.address, s.user, message); else win.notify("error", message)
        }
        function onPasswordNotSaved() { win.notify("warning", qsTr("Połączono, ale portfel nie przyjął hasła.")) }
    }

    Connections { target: Places; function onChanged() { for (var p of [first, second]) if (p.folder.trashTop) p.folder.refresh() } }     // kosz nowego dysku
    Connections {
        target: Disks
        function onOpened(path) { win.go(path) }
        function onPasswordNeeded(volume, label) { dialogs.unlock(volume, label) }
        function onUnlocked() { dialogs.close() }
        function onUnlockFailed(volume, message) { dialogs.unlockFailed(message) }
        function onWriting(drive, name) { win.notify("info", qsTr("Kończę zapis na „%1”. Nie odłączaj go jeszcze.").arg(name)) }
        function onEjected(name) { win.notify("success", qsTr("Można odłączyć „%1”.").arg(name)) }
        function onUnmounted(name) { win.notify("success", qsTr("Odmontowano „%1”.").arg(name)) }
        function onAttention(title, message) { win.notify("info", title + ". " + message) }
        function onFailed(title, message) { dialogs.ask({ title: title, text: message, accept: qsTr("Zamknij"), only: true, action: () => {} }) }
    }
    function eject(drive) {
        var d = Disks.drive(drive)
        if (FileOps.busy) { notify("warning", qsTr("Trwa operacja na plikach – poczekaj, aż się skończy.")); return }
        for (var p of [first, second]) if (d.volumes.some(v => v.path && (p.folder.path + "/").startsWith(v.path + "/"))) p.show(Places.home, "")
        Disks.eject(drive)
    }

    Item {
        id: main
        anchors.fill: parent
        enabled: !dialogs.open
        Sidebar { id: side; visible: win.width >= 700; width: visible ? 220 : 0; height: parent.height }
        Toolbar { id: bar; x: side.width; width: parent.width - x }
        Item {
            id: area
            x: side.width; y: bar.height
            width: parent.width - x; height: parent.height - y - status.height - foot.height
            readonly property int cut: Math.round(Math.max(200, Math.min(width - 200, width * win.ratio)))
            Pane {
                id: first
                folder: Folder
                visible: win.both || current
                x: win.both && win.leftPane !== first ? area.cut + 1 : 0
                width: !win.both ? area.width : win.leftPane === first ? area.cut : area.width - area.cut - 1
                height: area.height
            }
            Pane {
                id: second
                folder: SecondFolder
                visible: win.both || current
                x: win.both && win.leftPane !== second ? area.cut + 1 : 0
                width: !win.both ? area.width : win.leftPane === second ? area.cut : area.width - area.cut - 1
                height: area.height
            }
            Rectangle { visible: win.both; x: area.cut; width: 1; height: area.height; color: divider.pressed || divider.containsMouse ? Style.accent : Style.lineStrong }
            MouseArea {
                id: divider
                visible: win.both
                x: area.cut - 3; width: 7; height: area.height
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SplitHCursor
                onPositionChanged: (m) => { if (pressed) win.ratio = Math.max(200, Math.min(area.width - 200, mapToItem(area, m.x, 0).x)) / area.width }
                onReleased: Shell.setPref("ratio", win.ratio)
                onDoubleClicked: { win.ratio = 0.5; Shell.setPref("ratio", 0.5) }
            }
        }
        StatusBar { id: status; x: side.width; width: parent.width - x; anchors.bottom: foot.top }
        ChooserBar { id: foot; visible: win.choosing; x: side.width; width: parent.width - x; anchors.bottom: parent.bottom }
    }
    Dialogs { id: dialogs; anchors.fill: parent; onClosed: view.forceActiveFocus() }

    // skróty działające także z pola tekstowego; reszta klawiszy – FileView
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+L"; onActivated: bar.editPath() }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+F"; onActivated: bar.focusSearch() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Left"; onActivated: win.goBack() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Right"; onActivated: win.goForward() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Up"; onActivated: win.goUp() }
    Shortcut { enabled: !dialogs.open; sequence: "Alt+Home"; onActivated: win.go(Places.home) }
    Shortcut { enabled: !dialogs.open; sequence: "F5"; onActivated: win.folder.refresh() }
    Shortcut { enabled: !dialogs.open && !win.choosing; sequence: "Ctrl+N"; onActivated: Apps.newWindow(win.folder.path) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+1"; onActivated: win.grid = true }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+2"; onActivated: win.grid = false }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+T"; onActivated: win.newTab(win.folder.path, false) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+Tab"; onActivated: win.pane.switchTab((win.tab + 1) % win.tabs.length) }
    Shortcut { enabled: !dialogs.open; sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab"]; onActivated: win.pane.switchTab((win.tab + win.tabs.length - 1) % win.tabs.length) }
    Shortcut { enabled: !dialogs.open; sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.zoom(1) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+-"; onActivated: win.zoom(-1) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+W"; onActivated: win.pane.closeTab(win.tab) }
    Shortcut { enabled: !dialogs.open; sequence: "F3"; onActivated: win.toggleSplit() }
    Shortcut { enabled: !dialogs.open; sequence: "Shift+F5"; onActivated: win.send(false) }
    Shortcut { enabled: !dialogs.open; sequence: "Shift+F6"; onActivated: win.send(true) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
}
