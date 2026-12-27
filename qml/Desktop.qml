import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelPliki.Core

// Pulpit (kafel-pliki --desktop): przezroczyste okno z plikami katalogu Pulpit, które Kafel kładzie na tapecie, pod wszystkimi
// oknami. Lista, przeciąganie, menu i dialogi są te same co w oknie Plików – stąd te same nazwy (win, dialogs).
Window {
    id: win
    readonly property bool desktop: true
    readonly property bool choosing: false
    readonly property bool grid: true
    readonly property bool both: false
    readonly property bool canSend: false
    readonly property var iconSizes: [48, 64, 96, 128]
    property int iconSize: 64
    property bool ownIcons: true
    property var dragFrom: null
    readonly property var folder: Folder
    readonly property var view: files
    readonly property var toolbar: QtObject { property bool editing: false; function closeEditors() {} }
    readonly property bool canCreate: folder.writable
    readonly property bool asking: dialogs.open             // dla main(): pytanie bez odpowiedzi przy końcu sesji
    property var offered: []                                // pozycje menu pokazanego przez Kafla

    title: "kafel-pulpit"                                   // bez tłumaczenia
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    width: Screen.width; height: Screen.height
    visible: true

    SystemLook {}

    function parentOf(p) { return p.substring(0, p.lastIndexOf("/")) || "/" }
    function go(path) { Apps.newWindow(path) }
    function newTab(path) { Apps.newWindow(path) }
    function goUp() {}
    function goBack() {}
    function goForward() {}
    function zoom(step) {
        iconSize = iconSizes[Math.max(0, Math.min(iconSizes.length - 1, iconSizes.indexOf(iconSize) + step))]
        Shell.setPref("desktop/iconSize", iconSize)
    }
    function sort(key) { folder.sortBy(key, folder.sortKey === key && !folder.descending) }

    function openSelected() {
        const files = [], dirs = [], programs = []
        for (const p of folder.selected) {
            const e = folder.get(folder.indexOf(p))
            if (e.isDir) dirs.push(p); else if (Apps.launcher(p).id) programs.push(p); else files.push(p)
        }
        const all = () => {
            dirs.forEach(d => Apps.newWindow(d))
            const errors = files.length ? Apps.open(files) : []
            if (files.length === 1 && errors.length && !Apps.defaultFor(Apps.mimeOf(files[0])).id) { dialogs.openWith(files); return }
            programs.forEach(p => start(p, errors))
            if (errors.length) dialogs.errors(qsTr("Nie wszystko się otworzyło"), errors)
        }
        const n = files.length + dirs.length + programs.length
        if (n > 10) dialogs.ask({ title: qsTr("Otworzyć naraz %n element?", "", n), accept: qsTr("Otwórz"), action: all }); else all()
    }
    // Skrót programu spoza zainstalowanych (np. pobrany z sieci) może udawać dokument, więc pierwszy raz pyta
    function start(path, errors) {
        const l = Apps.launcher(path)
        if (!l.trusted) {
            dialogs.ask({ title: qsTr("Uruchomić ten program?"), accept: qsTr("Uruchom"),
                          text: qsTr("Skrót „%1” nie należy do zainstalowanych programów. Uruchomi polecenie: %2").arg(path.split("/").pop()).arg(l.exec),
                          action: () => { Apps.trustLauncher(path); folder.refresh(); const e = Apps.launch(path); if (e) notify("error", e) } })
            return
        }
        const e = Apps.launch(path)
        if (e) errors.push(e)
    }
    function copySelected(cut) { if (!cut || folder.writable) Shell.setClipboard(folder.selected, cut) }
    function paste(dir) {
        const c = Shell.takeClipboard()
        if (!c.paths.length) return
        if (c.cut) FileOps.move(c.paths, dir); else FileOps.copy(c.paths, dir)
    }
    function trashSelected() { if (folder.selectedCount && folder.writable) FileOps.trash(folder.selected) }
    function deleteSelected() {
        const sel = folder.selected
        if (!sel.length || !folder.writable) return
        dialogs.ask({ title: qsTr("Usunąć na zawsze?"), danger: true, accept: qsTr("Usuń na zawsze"),
                      text: sel.length === 1 ? qsTr("„%1” – tego nie da się cofnąć.").arg(folder.get(folder.indexOf(sel[0])).name)
                                             : qsTr("%n element – tego nie da się cofnąć.", "", sel.length),
                      action: () => FileOps.remove(sel) })
    }
    function notify(kind, text, undo) { info.kind = kind; info.text = text; info.undoable = !!undo; info.visible = true; hide.restart() }

    function popMenu(x, y, items) {
        if (!DesktopLink.active) { dialogs.menu(x, y, items); return }
        offered = items
        DesktopLink.send({ menu: { x: x, y: y, empty: folder.selectedCount === 0,
            items: items.map((i, n) => ({ n: n, label: i.label || "", icon: i.icon || "", app: i.image ? i.image.replace("image://icon/", "") : "", separator: !!i.separator,
                                          header: !!i.header, enabled: i.enabled !== false, danger: !!i.danger, checked: i.checked === true })) } })
    }
    Connections {
        target: DesktopLink
        function onPicked(n) { const i = win.offered[n]; win.offered = []; if (i && i.run) i.run() }
    }

    Component.onCompleted: {
        iconSize = Number(Shell.pref("desktop/iconSize", 64))
        if (iconSizes.indexOf(iconSize) < 0) iconSize = 64
        ownIcons = Shell.pref("ownIcons", "true").toString() === "true"
        folder.sortBy(Shell.pref("desktop/sortKey", "name"), Shell.pref("desktop/sortDescending", "false").toString() === "true")
        folder.path = Shell.startPath
        files.forceActiveFocus()
    }
    Connections {
        target: Folder
        function onViewChanged() { Shell.setPref("desktop/sortKey", Folder.sortKey); Shell.setPref("desktop/sortDescending", Folder.descending) }
        function onRevealed(row) { files.setCurrent(row) }
    }
    // katalogu Pulpit może chwilowo nie być (usunięty, przeniesiony)
    Timer { interval: 5000; repeat: true; running: Folder.error !== ""; onTriggered: Folder.refresh() }
    Connections {
        target: FileOps
        function onFinished(kind, results, errors) {
            dialogs.dropSecret()
            if (kind === FileOps.Undo) info.visible = false
            if (results.some(r => win.parentOf(r) === Folder.path)) Folder.selectLater(results)
            if (errors.length) dialogs.errors(qsTr("Nie wszystko się udało"), errors)
            else if (kind === FileOps.Trash) win.notify("info", qsTr("Przeniesiono do kosza."), true)
            else if (kind === FileOps.Move && results.length) win.notify("info", qsTr("Przeniesiono %n element.", "", results.length), true)
        }
        function onConflict(info) { dialogs.conflict(info) }
        function onPasswordNeeded(archive, wrong) { dialogs.askSecret(archive, wrong) }
    }

    FileView {
        id: files
        objectName: "desktopFiles"
        anchors.fill: parent
        enabled: !dialogs.open
        opacity: dialogs.open && DesktopLink.covered ? 0 : 1        // pytanie jest nad oknami – ikony tam nie pasują
        folder: Folder
        vertical: true
    }
    Column {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Style.s4 }
        width: Math.min(520, parent.width - 2 * Style.s4)
        spacing: Style.s2
        Timer { id: hide; interval: 7000; onTriggered: info.visible = false }
        Timer { id: late; interval: 400; running: FileOps.busy }
        InfoBar {
            visible: FileOps.busy && !late.running
            text: FileOps.title + (FileOps.progress >= 0 ? "  ·  " + Math.round(FileOps.progress * 100) + "%" : "")
            Button { text: qsTr("Przerwij"); activeFocusOnTab: false; onClicked: FileOps.cancel() }
        }
        InfoBar {
            id: info
            property bool undoable: false
            visible: false
            Button { visible: info.undoable && FileOps.undoText !== ""; text: qsTr("Cofnij"); activeFocusOnTab: false; onClicked: { info.visible = false; FileOps.undo() } }
            Button { kind: "subtle"; icon: "close"; tip: qsTr("Zamknij"); activeFocusOnTab: false; onClicked: info.visible = false }
        }
    }
    Dialogs { id: dialogs; anchors.fill: parent; onClosed: files.forceActiveFocus(); onOpenChanged: DesktopLink.send({ front: open }) }
    Shortcut { enabled: !dialogs.open; sequence: "F5"; onActivated: Folder.refresh() }
    Shortcut { enabled: !dialogs.open; sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.zoom(1) }
    Shortcut { enabled: !dialogs.open; sequence: "Ctrl+-"; onActivated: win.zoom(-1) }
    onClosing: (e) => e.accepted = !DesktopLink.active      // pulpitu nie zamyka się skrótem okna
}
