import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Lista plików. Siatka i lista to ten sam GridView (lista = jedna kolumna), więc zaznaczanie, klawisze i przeciąganie
// są wspólne. Mysz obsługuje jeden MouseArea w treści widoku; palcem się przewija, przytrzymanie otwiera menu.
FocusScope {
    id: fv
    readonly property bool grid: win.grid
    property alias currentIndex: gv.currentIndex
    readonly property int columns: grid ? Math.max(1, Math.floor(gv.width / (win.iconSize + 56))) : 1
    readonly property var cols: {                                   // x kolumn listy
        if (grid) return {}
        var w = gv.width, size = w - 110
        if (w < 480) return { info: size, time: 0, size: size }      // tylko nazwa i rozmiar
        if (w < 720) return { info: size - 170, time: size - 170, size: size }
        return { info: size - 170 - 190, time: size - 170, size: size }
    }
    property int anchor: 0                                          // początek zaznaczania z Shiftem
    property int dropIndex: -1
    property string typed: ""

    function currentPath() { var e = Folder.get(gv.currentIndex); return e.path || "" }
    function setCurrent(i) { gv.currentIndex = Math.min(i, Folder.count - 1); anchor = gv.currentIndex; if (i >= 0) gv.positionViewAtIndex(gv.currentIndex, GridView.Contain) }
    function indexAt(x, y) {                                        // współrzędne treści
        var c = Math.floor(x / gv.cellWidth), r = Math.floor(y / gv.cellHeight)
        if (c < 0 || c >= columns || r < 0) return -1
        var i = r * columns + c
        return i < Folder.count ? i : -1
    }
    function dropped(e, target) {
        fv.dropIndex = -1
        var paths = Shell.localPaths(e.urls)
        if (!paths.length) return
        // zawsze „kopia” w protokole: program, z którego przeciągnięto, sam niczego nie usuwa
        e.accept(Qt.CopyAction)
        var own = e.source !== null
        if (paths.indexOf(target) >= 0) return                      // katalog upuszczony na samego siebie
        if (target === "trash") { if (own && !Folder.trash) FileOps.trash(paths) }
        else if (own && Folder.trash) FileOps.move(paths, target)
        else FileOps.drop(paths, target, own, Shell.copyKeyHeld())
    }
    function contextMenu(x, y) {
        var n = Folder.selectedCount, sel = Folder.selected, items = []
        var add = (label, icon, run, extra) => items.push(Object.assign({ id: label, label: label, icon: icon, run: run }, extra || {}))
        var line = () => items.push({ separator: true })
        if (Folder.trash) {
            if (n) {
                if (Folder.trashTop) add("Przywróć", "undo", () => FileOps.restore(sel))
                add("Usuń na zawsze", "delete", () => win.deleteSelected(), { danger: true })
            } else add("Opróżnij kosz", "delete", () => win.emptyTrash(), { danger: true, enabled: Folder.count > 0 })
        } else if (n) {
            var one = n === 1 ? Folder.get(Folder.indexOf(sel[0])) : null
            var app = one && !one.isDir ? Apps.defaultFor(Apps.mimeOf(one.path)) : {}
            if (app.id) add("Otwórz w: " + app.name, "", () => win.openSelected(), { image: "image://icon/" + app.icon })
            else add("Otwórz", "external", () => win.openSelected())
            if (one && one.isDir) { add("Otwórz w nowej karcie", "plus", () => win.newTab(one.path, false)); add("Otwórz w nowym oknie", "external", () => Apps.newWindow(one.path)) }
            else add("Otwórz za pomocą…", "defaults", () => dialogs.openWith(sel))
            if (Folder.search !== "" && one) add("Pokaż w katalogu", "folder", () => win.go(win.parentOf(one.path), one.path))
            line()
            add("Wytnij", "cut", () => win.copySelected(true), { enabled: Folder.writable })
            add("Kopiuj", "copy", () => win.copySelected(false))
            if (one && one.isDir) add("Wklej do środka", "paste", () => win.paste(one.path), { enabled: Shell.canPaste })
            add("Kopiuj ścieżkę", "copy", () => Shell.copyText(sel.join("\n")))
            line()
            if (one) add("Zmień nazwę", "edit", () => dialogs.rename(one.path, one.name, one.isDir), { enabled: Folder.writable })
            var arch = sel.filter(p => FileOps.isArchive(Folder.get(Folder.indexOf(p)).mime))
            if (arch.length === n) add("Wypakuj tutaj", "download", () => FileOps.extract(sel, Folder.path), { enabled: win.canCreate })
            add("Spakuj…", "storage", () => dialogs.compress(sel), { enabled: win.canCreate })
            if (one && one.isDir) add("Dodaj do ulubionych", "defaults", () => Places.addBookmark(one.path))
            add("Przenieś do kosza", "trash", () => win.trashSelected(), { enabled: Folder.writable })
            line()
            add("Właściwości", "info", () => dialogs.properties(sel))
        } else {
            add("Nowy katalog", "folder-new", () => dialogs.create(true), { enabled: win.canCreate })
            add("Nowy plik", "document", () => dialogs.create(false), { enabled: win.canCreate })
            line()
            add("Wklej", "paste", () => win.paste(Folder.path), { enabled: Shell.canPaste && win.canCreate })
            add("Zaznacz wszystko", "check", () => Folder.selectAll(), { enabled: Folder.count > 0 })
            line()
            add("Otwórz terminal tutaj", "keyboard", () => { var e = Apps.openTerminal(Folder.path); if (e) win.notify("error", e) })
            add("Dodaj do ulubionych", "defaults", () => Places.addBookmark(Folder.path))
            add("Właściwości", "info", () => dialogs.properties([Folder.path]))
        }
        dialogs.menu(x, y, items)
    }

    // ---------- klawiatura ----------
    function moveTo(i, mods) {
        if (!Folder.count) return
        i = Math.max(0, Math.min(Folder.count - 1, i))
        gv.currentIndex = i
        gv.positionViewAtIndex(i, GridView.Contain)
        if (mods & Qt.ShiftModifier) Folder.selectRange(anchor, i, false)
        else { anchor = i; if (!(mods & Qt.ControlModifier)) Folder.select(i) }
    }
    Timer { id: forget; interval: 900; onTriggered: fv.typed = "" }
    Keys.onPressed: (e) => {
        var ctrl = e.modifiers & Qt.ControlModifier, shift = e.modifiers & Qt.ShiftModifier, alt = e.modifiers & Qt.AltModifier
        var i = gv.currentIndex, page = Math.max(1, Math.floor(gv.height / gv.cellHeight)) * columns
        // pierwsza strzałka tylko zaznacza bieżący, gdy nic nie jest zaznaczone
        var first = Folder.selectedCount === 0 && !ctrl && !shift && i >= 0
        e.accepted = true
        if (alt && e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter) { e.accepted = false; return }
        switch (e.key) {
        case Qt.Key_Left: if (columns > 1) moveTo(first ? i : i - 1, e.modifiers); return
        case Qt.Key_Right: if (columns > 1) moveTo(first ? i : i + 1, e.modifiers); return
        case Qt.Key_Up: moveTo(first ? i : i - columns < 0 ? i : i - columns, e.modifiers); return
        case Qt.Key_Down: moveTo(first ? i : i + columns, e.modifiers); return
        case Qt.Key_PageUp: moveTo(i - page, e.modifiers); return
        case Qt.Key_PageDown: moveTo(i + page, e.modifiers); return
        case Qt.Key_Home: moveTo(0, e.modifiers); return
        case Qt.Key_End: moveTo(Folder.count - 1, e.modifiers); return
        case Qt.Key_Return:
        case Qt.Key_Enter:
            if (alt) { dialogs.properties(Folder.selectedCount ? Folder.selected : [Folder.path]); return }
            if (!Folder.selectedCount && i >= 0) Folder.select(i)
            if (Folder.selectedCount) win.openSelected()
            return
        case Qt.Key_Backspace: win.goUp(); return
        case Qt.Key_Delete: if (shift) win.deleteSelected(); else win.trashSelected(); return
        case Qt.Key_Escape: if (Folder.search !== "" || Folder.filter !== "") { win.toolbar.closeEditors(); Folder.startSearch("") } else Folder.clearSelection(); return
        case Qt.Key_F2:
            if (Folder.selectedCount === 1 && Folder.writable && !Folder.trash) { var s = Folder.get(Folder.indexOf(Folder.selected[0])); dialogs.rename(s.path, s.name, s.isDir) }
            return
        case Qt.Key_Menu: { var p = fv.mapToItem(null, 40, 40); contextMenu(p.x, p.y); return }
        }
        if (ctrl) switch (e.key) {
        case Qt.Key_A: Folder.selectAll(); return
        case Qt.Key_C: win.copySelected(false); return
        case Qt.Key_X: if (!Folder.trash) win.copySelected(true); return
        case Qt.Key_V: if (win.canCreate) win.paste(Folder.path); return
        case Qt.Key_Z: FileOps.undo(); return
        case Qt.Key_H: Folder.showHidden = !Folder.showHidden; return
        case Qt.Key_Space: Folder.toggle(i); return
        }
        if (ctrl && shift && e.key === Qt.Key_N) { if (win.canCreate) dialogs.create(true); return }
        // pisanie początku nazwy
        if (!ctrl && e.text.length && e.text.charCodeAt(0) >= 32 && !(e.key === Qt.Key_Space && typed === "")) {
            typed += e.text
            forget.restart()
            var k = Folder.find(typed, typed.length > 1 ? i : i + 1)
            if (k >= 0) moveTo(k, 0)
            return
        }
        e.accepted = false
    }

    // ---------- nagłówek listy ----------
    Item {
        id: head
        visible: !fv.grid
        width: parent.width; height: visible ? 30 : 0
        Repeater {
            model: [{ key: "name", label: "Nazwa", x: Style.s4 + 22 + Style.s3 }, { key: "type", label: Folder.trashTop ? "Skąd" : Folder.search !== "" ? "Gdzie" : "Typ", x: fv.cols.info },
                    { key: "time", label: "Zmieniony", x: fv.cols.time }, { key: "size", label: "Rozmiar", x: fv.cols.size }]
            Item {
                id: h
                required property var modelData
                visible: modelData.key === "name" || modelData.key === "size" || (modelData.key === "time" ? fv.cols.time > 0 : fv.cols.info < fv.cols.time)
                x: modelData.x || 0; height: head.height
                width: modelData.key === "size" ? head.width - x - Style.s4 : lab.implicitWidth + 24
                Label { id: lab; anchors.verticalCenter: parent.verticalCenter; anchors.right: h.modelData.key === "size" ? parent.right : undefined
                        text: h.modelData.label; level: "caption"; secondary: !ma.containsMouse; wrapMode: Text.NoWrap }
                Icon { visible: Folder.sortKey === h.modelData.key; size: 12; color: Style.subtext; name: Folder.descending ? "chevron-down" : "chevron-up"
                       anchors.verticalCenter: parent.verticalCenter; x: h.modelData.key === "size" ? lab.x - 16 : lab.width + 4 }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: Folder.sortBy(h.modelData.key, Folder.sortKey === h.modelData.key && !Folder.descending) }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.line }
    }

    GridView {
        id: gv
        objectName: "files"
        x: fv.grid ? Style.s2 : 0; y: head.height + (fv.grid ? Style.s1 : 0)
        width: parent.width - 2 * x; height: parent.height - y
        clip: true
        focus: true
        keyNavigationEnabled: false
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: Math.floor(width / fv.columns)
        cellHeight: fv.grid ? win.iconSize + 58 : 32
        cacheBuffer: 400
        highlightFollowsCurrentItem: false
        model: Folder
        delegate: FileItem {
            width: gv.cellWidth; height: gv.cellHeight
            grid: fv.grid
            columns: fv.cols
            current: gv.currentIndex === index && fv.activeFocus
            hovered: mouse.hoverIndex === index && !mouse.banding
            dropTarget: fv.dropIndex === index
        }

        MouseArea {
            id: mouse
            parent: gv.contentItem
            width: gv.width; height: Math.max(gv.contentHeight, gv.height)
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton | Qt.BackButton | Qt.ForwardButton
            hoverEnabled: true
            property int hoverIndex: containsMouse ? fv.indexAt(mouseX, mouseY) : -1
            property int pressIndex: -1
            property real px: 0
            property real py: 0
            property bool grabbed: false        // wciśnięte na elemencie, który da się przeciągnąć
            property bool banding: false
            property bool touch: false
            property bool selectOnRelease: false

            onPressed: (m) => {
                touch = m.source !== Qt.MouseEventNotSynthesized
                preventStealing = !touch        // mysz zaznacza i przeciąga, palec przewija
                fv.forceActiveFocus()
                win.toolbar.editing = false
                px = m.x; py = m.y
                banding = false; selectOnRelease = false
                pressIndex = fv.indexAt(m.x, m.y)
                if (m.button === Qt.BackButton || m.button === Qt.ForwardButton || m.button === Qt.MiddleButton || touch) return
                var item = pressIndex >= 0 ? gv.itemAtIndex(pressIndex) : null, sel = Folder.isSelected(pressIndex)
                grabbed = !!item && (sel || item.grabs(m.x - item.x, m.y - item.y))
                if (m.button === Qt.RightButton) {
                    if (!grabbed) Folder.clearSelection()
                    else if (!sel) { Folder.select(pressIndex); gv.currentIndex = pressIndex; fv.anchor = pressIndex }
                    return
                }
                if (pressIndex < 0) { if (!(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) Folder.clearSelection(); Folder.keepSelection(); return }
                gv.currentIndex = pressIndex
                if (m.modifiers & Qt.ShiftModifier) Folder.selectRange(fv.anchor, pressIndex, m.modifiers & Qt.ControlModifier)
                else {
                    fv.anchor = pressIndex
                    if (m.modifiers & Qt.ControlModifier) Folder.toggle(pressIndex)
                    else if (sel) selectOnRelease = true        // może to początek przeciągania całego zaznaczenia
                    else Folder.select(pressIndex)
                }
                if (!grabbed) Folder.keepSelection()
            }
            onPositionChanged: (m) => {
                if (!pressed || touch || !(m.buttons & Qt.LeftButton)) return
                if (!banding && Math.abs(m.x - px) + Math.abs(m.y - py) < 10) return
                if (grabbed) { if (!banding && Folder.isSelected(pressIndex)) { grabbed = false; selectOnRelease = false; pressIndex = -2; drag2.begin(gv.itemAtIndex(gv.currentIndex)) } return }
                if (pressIndex === -2) return
                banding = true
                band.update(m)
            }
            onReleased: (m) => {
                if (selectOnRelease && !banding) Folder.select(pressIndex)
                banding = false
            }
            onCanceled: banding = false
            onWheel: (w) => {                   // Ctrl+kółko: wielkość ikon; zwykłe przewija lista
                w.accepted = !!(w.modifiers & Qt.ControlModifier)
                if (w.accepted && w.angleDelta.y) { turned += w.angleDelta.y; if (Math.abs(turned) >= 120) { win.zoom(turned > 0 ? 1 : -1); turned = 0 } }
            }
            property real turned: 0
            onClicked: (m) => {
                if (m.button === Qt.BackButton) { win.goBack(); return }
                if (m.button === Qt.ForwardButton) { win.goForward(); return }
                if (m.button === Qt.MiddleButton) { var e = Folder.get(pressIndex); if (e.isDir) win.newTab(e.path, true); return }
                if (m.button === Qt.RightButton) { var p = mapToItem(null, m.x, m.y); fv.contextMenu(p.x, p.y); return }
                if (touch && pressIndex >= 0) {
                    gv.currentIndex = pressIndex; fv.anchor = pressIndex
                    if (Folder.selectedCount > 1) Folder.toggle(pressIndex)
                    else { Folder.select(pressIndex); win.openSelected() }
                } else if (touch) Folder.clearSelection()
            }
            onPressAndHold: (m) => {
                if (!touch) return
                if (pressIndex < 0) Folder.clearSelection()
                else if (!Folder.isSelected(pressIndex)) { gv.currentIndex = pressIndex; Folder.select(pressIndex) }
                var p = mapToItem(null, m.x, m.y)
                fv.contextMenu(p.x, p.y)
            }
            onDoubleClicked: (m) => { if (m.button === Qt.LeftButton && !touch && pressIndex >= 0 && Folder.isSelected(pressIndex)) win.openSelected() }

            Rectangle {
                id: band
                visible: mouse.banding
                color: Style.accentSoft; border.width: 1; border.color: Style.accent
                function update(m) {
                    var mx = Math.max(0, Math.min(mouse.width, m.x)), my = Math.max(0, Math.min(mouse.height, m.y))
                    x = Math.min(mouse.px, mx); y = Math.min(mouse.py, my)
                    width = Math.abs(mx - mouse.px); height = Math.abs(my - mouse.py)
                    Folder.selectBand(Math.floor(x / gv.cellWidth), Math.floor(y / gv.cellHeight), Math.floor((x + width) / gv.cellWidth),
                                      Math.floor((y + height) / gv.cellHeight), fv.columns, m.modifiers & Qt.ControlModifier)
                    scroll.dir = m.y < gv.contentY + 12 ? -1 : m.y > gv.contentY + gv.height - 12 ? 1 : 0
                    scroll.mods = m.modifiers
                }
            }
            Timer {                             // prostokąt przy krawędzi przewija listę
                id: scroll
                property int dir: 0
                property int mods: 0
                interval: 16; repeat: true
                running: mouse.banding && dir !== 0
                onTriggered: {
                    var y = Math.max(0, Math.min(Math.max(0, gv.contentHeight - gv.height), gv.contentY + dir * 14)), d = y - gv.contentY
                    if (!d) return
                    gv.contentY = y
                    band.update({ x: mouse.mouseX, y: mouse.mouseY, modifiers: mods })
                }
            }
        }
    }
    ScrollBar { flickable: gv }

    // przeciągane pliki (także do innych programów)
    Item {
        id: drag2
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
        Drag.proposedAction: Qt.CopyAction
        function begin(item) {
            Drag.mimeData = { "text/uri-list": Shell.uriList(Folder.selected) }
            var start = () => { Drag.active = true; Drag.active = false }
            if (!item || !item.grabToImage((r) => { Drag.imageSource = r.url; start() })) start()
        }
    }
    DropArea {
        anchors.fill: parent
        enabled: !Folder.trash
        keys: ["text/uri-list"]
        onPositionChanged: (e) => {
            var i = fv.indexAt(e.x - gv.x, e.y - gv.y + gv.contentY)
            fv.dropIndex = i >= 0 && Folder.get(i).isDir ? i : -1
        }
        onExited: fv.dropIndex = -1
        onDropped: (e) => { var i = fv.dropIndex; fv.dropped(e, i >= 0 ? Folder.get(i).path : Folder.path) }
    }

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Style.s5, 420)
        spacing: Style.s3
        visible: !Folder.loading && Folder.count === 0
        Icon { anchors.horizontalCenter: parent.horizontalCenter; size: 48; stroke: 1; color: Style.faint
               name: Folder.error !== "" ? "warning" : Folder.search !== "" || Folder.filter !== "" ? "search" : Folder.trash ? "trash" : "folder" }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; secondary: true; level: "subtitle"
                text: Folder.error !== "" ? Folder.error : Folder.search !== "" ? "Nic nie znaleziono."
                    : Folder.filter !== "" ? "Tutaj nic takiego nie ma. Enter szuka też w podkatalogach."
                    : Folder.trashTop ? "Kosz jest pusty." : Folder.hiddenCount ? "Są tu tylko ukryte pliki." : "Katalog jest pusty." }
    }
}
