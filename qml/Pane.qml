import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Jeden panel: katalog z własną historią i kartami. Okno ma dwa, zwykle widać jeden; pasek narzędzi, panel boczny
// i dialogi dotyczą zawsze aktywnego (win.pane).
Item {
    id: pane
    required property var folder
    property alias view: view
    readonly property bool current: win.pane === pane

    // ---------- karty: bieżąca żyje w folder/back/forward, pozostałe są tu zapamiętane ----------
    property var tabs: [{ path: "", back: [], forward: [], item: "" }]
    property int tab: 0
    function remember() { var t = tabs.slice(); t[tab] = { path: folder.path, back: back, forward: forward, item: view.currentPath() }; return t }
    function recall(i) { var t = tabs[i]; tab = i; back = t.back; forward = t.forward; folder.clearSelection(); show(t.path, t.item) }
    function newTab(path, behind) {
        var t = remember()
        t.splice(tab + 1, 0, { path: path, back: [], forward: [], item: "" })
        tabs = t
        if (!behind) recall(tab + 1)
    }
    function switchTab(i) { if (i === tab || i < 0 || i >= tabs.length) return; tabs = remember(); recall(i) }
    function closeTab(i) {
        if (tabs.length === 1) { if (win.both) win.closePane(pane); else win.close(); return }
        var t = remember(), was = tab
        t.splice(i, 1)
        if (i !== was) { if (i < was) tab = was - 1; tabs = t; return }
        tab = Math.min(was, t.length - 1)
        tabs = t
        recall(tab)
    }

    // ---------- gdzie jesteśmy ----------
    property var back: []               // [{ path, item }] – item: na czym się było
    property var forward: []
    property string arriveAt: ""        // ten element będzie bieżący po wczytaniu

    function here() { return { path: folder.path, item: view.currentPath() } }
    function go(path, item) {
        if (path === "") return
        if (path === folder.path && folder.search === "") { if (item) folder.selectLater([item]); return }
        if (folder.path !== "") { back = back.concat([here()]); forward = [] }
        show(path, item || "")
    }
    function show(path, item) {
        arriveAt = item
        if (current) win.toolbar.closeEditors()
        if (path === folder.path) {
            if (folder.search !== "") folder.startSearch("")        // powrót z wyników szukania w tym samym katalogu
            else { var i = folder.indexOf(item); arriveAt = ""; if (i >= 0) { view.setCurrent(i); folder.select(i) } }
        }
        else folder.path = path
        if (current) view.forceActiveFocus()
    }
    function goBack() {
        if (folder.search !== "") { win.toolbar.closeEditors(); folder.startSearch(""); return }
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
    function activate() {
        if (!current) { win.pane = pane; win.toolbar.sync() }
        view.forceActiveFocus()
    }
    // schowany panel niczego nie czyta i nie obserwuje
    function reset() { tabs = [{ path: "", back: [], forward: [], item: "" }]; tab = 0; back = []; forward = []; arriveAt = ""; folder.path = "" }

    Connections {
        target: pane.folder
        function onPathChanged() { if (win.split && win.leftPane !== pane && pane.folder.path !== "" && !Network.remote(pane.folder.path)) Shell.setPref("splitPath", pane.folder.path) }
        function onLoaded() {
            var i = pane.arriveAt !== "" ? pane.folder.indexOf(pane.arriveAt) : -1
            pane.arriveAt = ""
            if (i >= 0) { view.setCurrent(i); pane.folder.select(i) } else if (view.currentIndex < 0) view.setCurrent(0)
        }
        function onRevealed(row) { view.setCurrent(row) }
        function onGone() {                                     // usunięty albo odłączony dysk: najbliższy istniejący wyżej
            var p = pane.folder.path
            if (p !== "/") pane.show(p.startsWith("/run/media/") ? Places.home : win.parentOf(p), "")
        }
        function onViewChanged() {
            if (!pane.current) return
            Shell.setPref("hidden", pane.folder.showHidden); Shell.setPref("sortKey", pane.folder.sortKey); Shell.setPref("sortDescending", pane.folder.descending)
        }
    }

    TabBar { id: tabBar; width: parent.width; pane: pane }
    FileView {
        id: view
        folder: pane.folder
        y: tabBar.height; width: parent.width; height: parent.height - y
        onActiveFocusChanged: if (activeFocus && !pane.current) { win.pane = pane; win.toolbar.sync() }
    }
}
