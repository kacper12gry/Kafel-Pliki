import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Lista plików. Siatka i lista to ten sam GridView (lista = jedna kolumna), więc zaznaczanie, klawisze i przeciąganie
// są wspólne. Mysz obsługuje jeden MouseArea w treści widoku; palcem się przewija, przytrzymanie otwiera menu.
FocusScope {
    id: fv
    required property var folder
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
    // pulpit: kolumny z góry na dół; per – ile plików w kolumnie
    property bool vertical: false
    readonly property int per: Math.max(1, Math.floor(gv.height / gv.cellHeight))
    property int anchor: 0                                          // początek zaznaczania z Shiftem
    property int dropIndex: -1
    property string typed: ""

    function keep(path) { if (!Network.keepFolder(path)) Places.addBookmark(path) }     // ścieżka udziału zmienia się z każdym logowaniem
    function currentPath() { var e = fv.folder.get(gv.currentIndex); return e.path || "" }
    function setCurrent(i) { gv.currentIndex = Math.min(i, fv.folder.count - 1); anchor = gv.currentIndex; if (i >= 0) gv.positionViewAtIndex(gv.currentIndex, GridView.Contain) }
    function indexAt(x, y) {                                        // współrzędne treści
        var c = Math.floor(x / gv.cellWidth), r = Math.floor(y / gv.cellHeight)
        if (c < 0 || r < 0 || (vertical ? r >= per : c >= columns)) return -1
        var i = vertical ? c * per + r : r * columns + c
        return i < fv.folder.count ? i : -1
    }
    function dropped(e, target) {
        fv.dropIndex = -1
        var paths = Shell.localPaths(e.urls)
        if (!paths.length) return
        if (win.choosing) { win.go(win.parentOf(paths[0]), paths[0]); return }       // plik upuszczony z innego okna: pokaż go i zaznacz
        // zawsze „kopia” w protokole: program, z którego przeciągnięto, sam niczego nie usuwa
        e.accept(Qt.CopyAction)
        var own = e.source !== null
        if (paths.indexOf(target) >= 0) return                      // katalog upuszczony na samego siebie
        var fromTrash = own && win.dragFrom && win.dragFrom.trash   // skąd, nie dokąd: mogą to być różne panele
        if (target === "trash") { if (own && !fromTrash && !Network.remote(paths[0])) FileOps.trash(paths) }
        else if (fromTrash) FileOps.move(paths, target)
        else FileOps.drop(paths, target, own, Shell.copyKeyHeld())
    }
    function contextMenu(x, y) {
        var n = fv.folder.selectedCount, sel = fv.folder.selected, items = []
        var add = (label, icon, run, extra) => items.push(Object.assign({ id: label, label: label, icon: icon, run: run }, extra || {}))
        var line = () => items.push({ separator: true })
        if (win.choosing) {
            var chosen = n === 1 ? fv.folder.get(fv.folder.indexOf(sel[0])) : null
            if (chosen && chosen.isDir) add(qsTr("Otwórz"), "folder", () => win.go(chosen.path))
            add(qsTr("Nowy katalog"), "folder-new", () => dialogs.create(true), { enabled: win.canCreate })
            if (chosen) add(qsTr("Zmień nazwę"), "edit", () => dialogs.rename(chosen.path, chosen.name, chosen.isDir), { enabled: fv.folder.writable })
            line()
            add(qsTr("Właściwości"), "info", () => dialogs.properties(n ? sel : [fv.folder.path]))
        } else if (fv.folder.trash) {
            if (n) {
                if (fv.folder.trashTop) add(qsTr("Przywróć"), "undo", () => FileOps.restore(sel))
                add(qsTr("Usuń na zawsze"), "delete", () => win.deleteSelected(), { danger: true })
            } else add(qsTr("Opróżnij kosz"), "delete", () => win.emptyTrash(), { danger: true, enabled: fv.folder.count > 0 })
        } else if (n) {
            var one = n === 1 ? fv.folder.get(fv.folder.indexOf(sel[0])) : null
            var prog = win.desktop && one ? Apps.launcher(one.path) : {}
            var app = one && !one.isDir && !prog.id ? Apps.defaultFor(Apps.mimeOf(one.path)) : {}
            if (app.id) add(qsTr("Otwórz w: %1").arg(app.name), "", () => win.openSelected(), { image: "image://icon/" + app.icon })
            else add(qsTr("Otwórz"), "external", () => win.openSelected())
            if (one && one.isDir) { if (!win.desktop) add(qsTr("Otwórz w nowej karcie"), "plus", () => win.newTab(one.path, false)); if (!win.desktop) add(qsTr("Otwórz w nowym oknie"), "external", () => Apps.newWindow(one.path)) }
            else add(qsTr("Otwórz za pomocą…"), "defaults", () => dialogs.openWith(sel))
            if (one) add(qsTr("Podgląd"), "search", () => dialogs.preview())
            if (fv.folder.search !== "" && one) add(qsTr("Pokaż w katalogu"), "folder", () => win.go(win.parentOf(one.path), one.path))
            line()
            add(qsTr("Wytnij"), "cut", () => win.copySelected(true), { enabled: fv.folder.writable })
            add(qsTr("Kopiuj"), "copy", () => win.copySelected(false))
            if (one && one.isDir) add(qsTr("Wklej do środka"), "paste", () => win.paste(one.path), { enabled: Shell.canPaste })
            if (win.both) {
                add(qsTr("Kopiuj do drugiego panelu"), "copy", () => win.send(false), { enabled: win.canSend })
                add(qsTr("Przenieś do drugiego panelu"), "arrow-right", () => win.send(true), { enabled: win.canSend && fv.folder.writable })
            }
            add(qsTr("Kopiuj ścieżkę"), "copy", () => Shell.copyText(sel.join("\n")))
            line()
            if (one) add(qsTr("Zmień nazwę"), "edit", () => dialogs.rename(one.path, one.name, one.isDir), { enabled: fv.folder.writable })
            else add(qsTr("Zmień nazwy…"), "edit", () => dialogs.renameMany(sel), { enabled: fv.folder.writable })
            var arch = sel.filter(p => FileOps.isArchive(fv.folder.get(fv.folder.indexOf(p)).mime))
            if (arch.length === n) add(qsTr("Wypakuj tutaj"), "download", () => FileOps.extract(sel, fv.folder.path), { enabled: win.canCreate })
            add(qsTr("Spakuj…"), "storage", () => dialogs.compress(sel), { enabled: win.canCreate })
            if (one && one.isDir) add(qsTr("Dodaj do ulubionych"), "defaults", () => fv.keep(one.path))
            var folders = sel.filter(p => fv.folder.get(fv.folder.indexOf(p)).isDir)
            if (win.ownIcons && folders.length === n) add(qsTr("Wygląd katalogu…"), "appearance", () => dialogs.look(folders))
            add(qsTr("Przenieś do kosza"), "trash", () => win.trashSelected(), { enabled: fv.folder.writable })
            line()
            add(qsTr("Właściwości"), "info", () => dialogs.properties(sel))
        } else {
            add(qsTr("Nowy katalog"), "folder-new", () => dialogs.create(true), { enabled: win.canCreate })
            add(qsTr("Nowy plik"), "document", () => dialogs.create(false), { enabled: win.canCreate })
            line()
            add(qsTr("Wklej"), "paste", () => win.paste(fv.folder.path), { enabled: Shell.canPaste && win.canCreate })
            add(qsTr("Zaznacz wszystko"), "check", () => fv.folder.selectAll(), { enabled: fv.folder.count > 0 })
            line()
            if (win.desktop) {
                add(qsTr("Sortuj według"), "", null, { header: true })
                for (const [key, label] of [["name", qsTr("Nazwa")], ["type", qsTr("Typ")], ["time", qsTr("Zmieniony")], ["size", qsTr("Rozmiar")]]) add(label, "", () => win.sort(key), { checked: fv.folder.sortKey === key })
                line()
                add(qsTr("Otwórz w Plikach"), "folder", () => Apps.newWindow(fv.folder.path))
                win.popMenu(x, y, items)
                return
            }
            add(qsTr("Otwórz terminal tutaj"), "keyboard", () => { var e = Apps.openTerminal(fv.folder.path); if (e) win.notify("error", e) })
            add(qsTr("Dodaj do ulubionych"), "defaults", () => fv.keep(fv.folder.path))
            add(qsTr("Właściwości"), "info", () => dialogs.properties([fv.folder.path]))
        }
        if (win.desktop) win.popMenu(x, y, items); else dialogs.menu(x, y, items)
    }

    // ---------- klawiatura ----------
    function moveTo(i, mods) {
        if (!fv.folder.count) return
        i = Math.max(0, Math.min(fv.folder.count - 1, i))
        gv.currentIndex = i
        gv.positionViewAtIndex(i, GridView.Contain)
        if (mods & Qt.ShiftModifier) fv.folder.selectRange(anchor, i, false)
        else { anchor = i; if (!(mods & Qt.ControlModifier)) fv.folder.select(i) }
    }
    Timer { id: forget; interval: 900; onTriggered: fv.typed = "" }
    Keys.onPressed: (e) => {
        var ctrl = e.modifiers & Qt.ControlModifier, shift = e.modifiers & Qt.ShiftModifier, alt = e.modifiers & Qt.AltModifier
        var i = gv.currentIndex, page = Math.max(1, Math.floor(gv.height / gv.cellHeight)) * columns
        // pierwsza strzałka tylko zaznacza bieżący, gdy nic nie jest zaznaczone
        var first = fv.folder.selectedCount === 0 && !ctrl && !shift && i >= 0
        e.accepted = true
        if (alt && e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter) { e.accepted = false; return }
        switch (e.key) {
        case Qt.Key_Left: if (vertical || columns > 1) moveTo(first ? i : !vertical ? i - 1 : i < per ? i : i - per, e.modifiers); return
        case Qt.Key_Right: if (vertical || columns > 1) moveTo(first ? i : i + (vertical ? per : 1), e.modifiers); return
        case Qt.Key_Up: moveTo(first ? i : vertical ? i - 1 : i - columns < 0 ? i : i - columns, e.modifiers); return
        case Qt.Key_Down: moveTo(first ? i : i + (vertical ? 1 : columns), e.modifiers); return
        case Qt.Key_PageUp: moveTo(i - page, e.modifiers); return
        case Qt.Key_PageDown: moveTo(i + page, e.modifiers); return
        case Qt.Key_Home: moveTo(0, e.modifiers); return
        case Qt.Key_End: moveTo(fv.folder.count - 1, e.modifiers); return
        case Qt.Key_Return:
        case Qt.Key_Enter:
            if (alt) { dialogs.properties(fv.folder.selectedCount ? fv.folder.selected : [fv.folder.path]); return }
            if (!fv.folder.selectedCount && i >= 0) fv.folder.select(i)
            if (fv.folder.selectedCount) win.openSelected()
            return
        case Qt.Key_Backspace: win.goUp(); return
        case Qt.Key_Tab: if (win.both && !ctrl) win.switchPane(); else e.accepted = false; return    // Shift+Tab: dalej po oknie
        case Qt.Key_Delete: if (shift) win.deleteSelected(); else win.trashSelected(); return
        case Qt.Key_Escape: if (fv.folder.search !== "" || fv.folder.filter !== "") { win.toolbar.closeEditors(); fv.folder.startSearch("") } else if (win.choosing) Chooser.cancel(); else fv.folder.clearSelection(); return
        case Qt.Key_F2:
            if (fv.folder.selectedCount === 1 && fv.folder.writable && !fv.folder.trash) { var s = fv.folder.get(fv.folder.indexOf(fv.folder.selected[0])); dialogs.rename(s.path, s.name, s.isDir) }
            else if (fv.folder.selectedCount > 1 && fv.folder.writable && !fv.folder.trash && !win.choosing) dialogs.renameMany(fv.folder.selected)
            return
        case Qt.Key_Menu: { var p = fv.mapToItem(null, 40, 40); contextMenu(p.x, p.y); return }
        }
        if (ctrl) switch (e.key) {
        case Qt.Key_A: fv.folder.selectAll(); return
        case Qt.Key_C: win.copySelected(false); return
        case Qt.Key_X: if (!fv.folder.trash) win.copySelected(true); return
        case Qt.Key_V: if (win.canCreate) win.paste(fv.folder.path); return
        case Qt.Key_Z: FileOps.undo(); return
        case Qt.Key_H: fv.folder.showHidden = !fv.folder.showHidden; return
        case Qt.Key_Space: fv.folder.toggle(i); return
        }
        if (ctrl && shift && e.key === Qt.Key_N) { if (win.canCreate) dialogs.create(true); return }
        if (!ctrl && !shift && e.key === Qt.Key_Space && typed === "") { dialogs.preview(); return }
        // pisanie początku nazwy
        if (!ctrl && e.text.length && e.text.charCodeAt(0) >= 32 && !(e.key === Qt.Key_Space && typed === "")) {
            typed += e.text
            forget.restart()
            var k = fv.folder.find(typed, typed.length > 1 ? i : i + 1)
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
            model: [{ key: "name", label: qsTr("Nazwa"), x: Style.s4 + 22 + Style.s3 }, { key: "type", label: fv.folder.trashTop ? qsTr("Skąd") : fv.folder.search !== "" ? qsTr("Gdzie") : qsTr("Typ"), x: fv.cols.info },
                    { key: "time", label: qsTr("Zmieniony"), x: fv.cols.time }, { key: "size", label: qsTr("Rozmiar"), x: fv.cols.size }]
            Item {
                id: h
                required property var modelData
                visible: modelData.key === "name" || modelData.key === "size" || (modelData.key === "time" ? fv.cols.time > 0 : fv.cols.info < fv.cols.time)
                x: modelData.x || 0; height: head.height
                width: modelData.key === "size" ? head.width - x - Style.s4 : lab.implicitWidth + 24
                Label { id: lab; anchors.verticalCenter: parent.verticalCenter; anchors.right: h.modelData.key === "size" ? parent.right : undefined
                        text: h.modelData.label; level: "caption"; secondary: !ma.containsMouse; wrapMode: Text.NoWrap }
                Icon { visible: fv.folder.sortKey === h.modelData.key; size: 12; color: Style.subtext; name: fv.folder.descending ? "chevron-down" : "chevron-up"
                       anchors.verticalCenter: parent.verticalCenter; x: h.modelData.key === "size" ? lab.x - 16 : lab.width + 4 }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: fv.folder.sortBy(h.modelData.key, fv.folder.sortKey === h.modelData.key && !fv.folder.descending) }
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
        flow: fv.vertical ? GridView.FlowTopToBottom : GridView.FlowLeftToRight
        cellWidth: fv.vertical ? win.iconSize + 56 : Math.floor(width / fv.columns)
        cellHeight: fv.grid ? win.iconSize + 58 : 32
        cacheBuffer: 400
        highlightFollowsCurrentItem: false
        model: fv.folder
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
            width: fv.vertical ? Math.max(gv.contentWidth, gv.width) : gv.width; height: fv.vertical ? gv.height : Math.max(gv.contentHeight, gv.height)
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
                var item = pressIndex >= 0 ? gv.itemAtIndex(pressIndex) : null, sel = fv.folder.isSelected(pressIndex)
                grabbed = !!item && (sel || item.grabs(m.x - item.x, m.y - item.y))
                if (m.button === Qt.RightButton) {
                    if (!grabbed) fv.folder.clearSelection()
                    else if (!sel) { fv.folder.select(pressIndex); gv.currentIndex = pressIndex; fv.anchor = pressIndex }
                    return
                }
                if (pressIndex < 0) { if (!(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) fv.folder.clearSelection(); fv.folder.keepSelection(); return }
                gv.currentIndex = pressIndex
                if (m.modifiers & Qt.ShiftModifier) fv.folder.selectRange(fv.anchor, pressIndex, m.modifiers & Qt.ControlModifier)
                else {
                    fv.anchor = pressIndex
                    if (m.modifiers & Qt.ControlModifier) fv.folder.toggle(pressIndex)
                    else if (sel) selectOnRelease = true        // może to początek przeciągania całego zaznaczenia
                    else fv.folder.select(pressIndex)
                }
                if (!grabbed) fv.folder.keepSelection()
            }
            onPositionChanged: (m) => {
                if (!pressed || touch || !(m.buttons & Qt.LeftButton)) return
                if (!banding && Math.abs(m.x - px) + Math.abs(m.y - py) < 10) return
                if (grabbed) { if (!banding && fv.folder.isSelected(pressIndex)) { grabbed = false; selectOnRelease = false; pressIndex = -2; drag2.begin(gv.itemAtIndex(gv.currentIndex)) } return }
                if (pressIndex === -2) return
                banding = true
                band.update(m)
            }
            onReleased: (m) => {
                if (selectOnRelease && !banding) fv.folder.select(pressIndex)
                banding = false
            }
            onCanceled: banding = false
            onWheel: (w) => {                   // Ctrl+kółko: wielkość ikon; zwykłe przewija lista
                w.accepted = fv.vertical || !!(w.modifiers & Qt.ControlModifier)
                if (!(w.modifiers & Qt.ControlModifier)) { if (fv.vertical) gv.contentX = Math.max(0, Math.min(gv.contentWidth - gv.width, gv.contentX - w.angleDelta.y)); return }
                if (w.accepted && w.angleDelta.y) { turned += w.angleDelta.y; if (Math.abs(turned) >= 120) { win.zoom(turned > 0 ? 1 : -1); turned = 0 } }
            }
            property real turned: 0
            onClicked: (m) => {
                if (m.button === Qt.BackButton) { win.goBack(); return }
                if (m.button === Qt.ForwardButton) { win.goForward(); return }
                if (m.button === Qt.MiddleButton) { var e = fv.folder.get(pressIndex); if (e.isDir) win.newTab(e.path, true); return }
                if (m.button === Qt.RightButton) { var p = mapToItem(null, m.x, m.y); fv.contextMenu(p.x, p.y); return }
                if (touch && pressIndex >= 0) {
                    gv.currentIndex = pressIndex; fv.anchor = pressIndex
                    if (fv.folder.selectedCount > 1) fv.folder.toggle(pressIndex)
                    else { fv.folder.select(pressIndex); win.openSelected() }
                } else if (touch) fv.folder.clearSelection()
            }
            onPressAndHold: (m) => {
                if (!touch) return
                if (pressIndex < 0) fv.folder.clearSelection()
                else if (!fv.folder.isSelected(pressIndex)) { gv.currentIndex = pressIndex; fv.folder.select(pressIndex) }
                var p = mapToItem(null, m.x, m.y)
                fv.contextMenu(p.x, p.y)
            }
            onDoubleClicked: (m) => { if (m.button === Qt.LeftButton && !touch && pressIndex >= 0 && fv.folder.isSelected(pressIndex)) win.openSelected() }

            Rectangle {
                id: band
                visible: mouse.banding
                color: Style.accentSoft; border.width: 1; border.color: Style.accent
                function update(m) {
                    var mx = Math.max(0, Math.min(mouse.width, m.x)), my = Math.max(0, Math.min(mouse.height, m.y))
                    x = Math.min(mouse.px, mx); y = Math.min(mouse.py, my)
                    width = Math.abs(mx - mouse.px); height = Math.abs(my - mouse.py)
                    const c0 = Math.floor(x / gv.cellWidth), r0 = Math.floor(y / gv.cellHeight), c1 = Math.floor((x + width) / gv.cellWidth), r1 = Math.floor((y + height) / gv.cellHeight)
                    if (fv.vertical) fv.folder.selectBand(r0, c0, r1, c1, fv.per, m.modifiers & Qt.ControlModifier)
                    else fv.folder.selectBand(c0, r0, c1, r1, fv.columns, m.modifiers & Qt.ControlModifier)
                    scroll.dir = fv.vertical ? 0 : m.y < gv.contentY + 12 ? -1 : m.y > gv.contentY + gv.height - 12 ? 1 : 0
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
            win.dragFrom = fv.folder
            Drag.mimeData = { "text/uri-list": Shell.uriList(fv.folder.selected) }
            var start = () => { Drag.active = true; Drag.active = false }
            if (!item || !item.grabToImage((r) => { Drag.imageSource = r.url; start() })) start()
        }
    }
    DropArea {
        anchors.fill: parent
        enabled: !fv.folder.trash || fv.folder.trashTop && win.dragFrom !== null && win.dragFrom !== fv.folder
        keys: ["text/uri-list"]
        onPositionChanged: (e) => {
            var i = fv.indexAt(e.x - gv.x + gv.contentX, e.y - gv.y + gv.contentY)
            fv.dropIndex = i >= 0 && !fv.folder.trash && fv.folder.get(i).isDir ? i : -1
        }
        onExited: fv.dropIndex = -1
        onDropped: (e) => { var i = fv.dropIndex; fv.dropped(e, i >= 0 ? fv.folder.get(i).path : fv.folder.trash ? "trash" : fv.folder.path) }
    }

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Style.s5, 420)
        spacing: Style.s3
        visible: !fv.vertical && !fv.folder.loading && fv.folder.count === 0
        Icon { anchors.horizontalCenter: parent.horizontalCenter; size: 48; stroke: 1; color: Style.faint
               name: fv.folder.error !== "" ? "warning" : fv.folder.search !== "" || fv.folder.filter !== "" ? "search" : fv.folder.trash ? "trash" : "folder" }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; secondary: true; level: "subtitle"
                text: fv.folder.error !== "" ? fv.folder.error : fv.folder.search !== "" ? qsTr("Nic nie znaleziono.")
                    : fv.folder.filter !== "" ? qsTr("Tutaj nic takiego nie ma. Enter szuka też w podkatalogach.")
                    : fv.folder.trashTop ? qsTr("Kosz jest pusty.") : fv.folder.hiddenCount ? qsTr("Są tu tylko ukryte pliki.") : qsTr("Katalog jest pusty.") }
    }
}
