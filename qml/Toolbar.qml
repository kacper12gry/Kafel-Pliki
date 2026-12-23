import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Wstecz/dalej/wyżej, ścieżka (klik obok nazw albo Ctrl+L – wpisywanie), szukanie i widok.
Item {
    id: bar
    height: 54
    property bool editing: false
    property alias pathField: path
    property alias searchField: search
    readonly property bool narrow: width < 620

    function editPath() { editing = true; path.text = Folder.path; path.input.forceActiveFocus(); path.input.selectAll() }
    function focusSearch() { search.input.forceActiveFocus(); search.input.selectAll() }
    function closeEditors() { editing = false; search.text = "" }

    Row {
        id: nav
        x: Style.s3; anchors.verticalCenter: parent.verticalCenter
        Button { kind: "subtle"; icon: "arrow-left"; enabled: win.back.length > 0 || Folder.search !== ""; onClicked: win.goBack() }
        Button { kind: "subtle"; icon: "arrow-right"; enabled: win.forward.length > 0; onClicked: win.goForward() }
        Button { kind: "subtle"; icon: "arrow-up"; enabled: win.canGoUp; onClicked: win.goUp() }
    }

    Item {
        id: where
        anchors.left: nav.right; anchors.leftMargin: Style.s2
        anchors.right: search.left; anchors.rightMargin: Style.s2
        anchors.verticalCenter: parent.verticalCenter
        height: Style.controlHeight
        Rectangle { anchors.fill: parent; color: Style.surface; border.width: 1; border.color: Style.line }
        MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onClicked: bar.editPath() }
        Flickable {
            id: crumbs
            visible: !bar.editing
            anchors.fill: parent; anchors.margins: 1
            clip: true
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: row.width
            onContentWidthChanged: contentX = Math.max(0, contentWidth - width)         // widoczny koniec ścieżki
            onWidthChanged: contentX = Math.max(0, contentWidth - width)
            Row {
                id: row
                height: crumbs.height
                Repeater {
                    model: Folder.path === "" ? [] : Places.crumbs(Folder.path)
                    Row {
                        id: crumb
                        required property var modelData
                        required property int index
                        height: row.height
                        Label { visible: crumb.index > 0; text: "›"; color: Style.faint; font.pixelSize: 18; wrapMode: Text.NoWrap; anchors.verticalCenter: parent.verticalCenter }
                        Rectangle {
                            height: parent.height
                            width: Math.min(220, t.implicitWidth) + 2 * Style.s2
                            color: area.pressed ? Style.controlPressed : area.containsMouse || dropHere.containsDrag ? Style.controlHover : "transparent"
                            Label { id: t; x: Style.s2; width: parent.width - 2 * x; anchors.verticalCenter: parent.verticalCenter
                                    text: crumb.modelData.label; wrapMode: Text.NoWrap; elide: Text.ElideMiddle }
                            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: win.go(crumb.modelData.path) }
                            DropArea { id: dropHere; anchors.fill: parent; onDropped: (e) => view.dropped(e, crumb.modelData.path === Places.trash ? "trash" : crumb.modelData.path) }
                        }
                    }
                }
            }
        }
        TextField {
            id: path
            anchors.fill: parent
            visible: bar.editing
            onAccepted: {
                var p = Places.resolve(text, Folder.path)
                bar.editing = false
                view.forceActiveFocus()
                win.go(p)
            }
            onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { bar.editing = false; view.forceActiveFocus(); e.accepted = true } }
            input.onActiveFocusChanged: if (!input.activeFocus) bar.editing = false
        }
    }

    // pisanie zawęża listę, Enter szuka też w podkatalogach
    TextField {
        id: search
        anchors.right: right.left; anchors.rightMargin: Style.s2
        anchors.verticalCenter: parent.verticalCenter
        width: bar.narrow ? 120 : 210
        placeholder: "Szukaj"
        onTextChanged: { if (Folder.search !== "" && text !== Folder.search) Folder.startSearch(""); if (Folder.search === "") Folder.filter = text }
        onAccepted: { if (text.trim() !== "" && !Folder.trash) Folder.startSearch(text); view.forceActiveFocus() }
        onKeyPressed: (e) => {
            if (e.key === Qt.Key_Escape) { text = ""; view.forceActiveFocus(); e.accepted = true }
            else if (e.key === Qt.Key_Down) { view.forceActiveFocus(); e.accepted = true }
        }
    }

    Row {
        id: right
        anchors.right: parent.right; anchors.rightMargin: Style.s3
        anchors.verticalCenter: parent.verticalCenter
        Button { kind: "subtle"; icon: win.grid ? "view-list" : "view-grid"; onClicked: win.grid = !win.grid }
        Button {
            id: more
            kind: "subtle"; icon: "chevron-down"
            onClicked: {
                var p = more.mapToItem(null, more.width, more.height)
                var sort = (key, label) => ({ id: key, label: label, checked: Folder.sortKey === key, icon: Folder.sortKey === key ? (Folder.descending ? "arrow-down" : "arrow-up") : undefined,
                                              run: () => Folder.sortBy(key, Folder.sortKey === key && !Folder.descending) })
                dialogs.menu(p.x - 260, p.y, [
                    { id: "folder", label: "Nowy katalog", icon: "folder-new", enabled: win.canCreate, run: () => dialogs.create(true) },
                    { id: "tab", label: "Nowa karta", icon: "plus", run: () => win.newTab(Folder.path, false) },
                    { id: "window", label: "Nowe okno", icon: "external", run: () => Apps.newWindow(Folder.path) },
                    { separator: true },
                    { id: "bigger", label: "Większe ikony", icon: "plus", enabled: win.grid, run: () => win.zoom(1) },
                    { id: "smaller", label: "Mniejsze ikony", icon: "minus", enabled: win.grid, run: () => win.zoom(-1) },
                    { separator: true }, { header: true, label: "Sortowanie" },
                    sort("name", "Nazwa"), sort("time", "Data zmiany"), sort("size", "Rozmiar"), sort("type", "Typ"),
                    { separator: true },
                    { id: "hidden", label: "Pokaż ukryte pliki", checked: Folder.showHidden, run: () => Folder.showHidden = !Folder.showHidden }])
            }
        }
    }
}
