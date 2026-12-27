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
    property bool searching: false                      // w wąskim oknie szukanie to przycisk, a otwarte zajmuje miejsce ścieżki

    function editPath() { editing = true; path.text = win.folder.path; path.input.forceActiveFocus(); path.input.selectAll() }
    function focusSearch() { searching = true; search.input.forceActiveFocus(); search.input.selectAll() }
    function sync() { editing = false; search.text = win.folder.search || win.folder.filter; searching = search.text !== "" }      // inny panel – inne szukanie
    function closeEditors() { editing = false; search.text = "" }

    Row {
        id: nav
        x: Style.s3; anchors.verticalCenter: parent.verticalCenter
        Button { kind: "subtle"; icon: "arrow-left"; tip: qsTr("Wstecz"); enabled: win.pane.back.length > 0 || win.folder.search !== ""; onClicked: win.goBack() }
        Button { kind: "subtle"; icon: "arrow-right"; tip: qsTr("Dalej"); enabled: win.pane.forward.length > 0; onClicked: win.goForward() }
        Button { kind: "subtle"; icon: "arrow-up"; tip: qsTr("Katalog wyżej"); enabled: win.canGoUp; onClicked: win.goUp() }
    }

    Item {
        id: where
        visible: !bar.narrow || !bar.searching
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
                    model: win.folder.path === "" ? [] : Places.crumbs(win.folder.path)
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
                            DropArea { id: dropHere; anchors.fill: parent; onDropped: (e) => win.view.dropped(e, crumb.modelData.path === Places.trash ? "trash" : crumb.modelData.path) }
                        }
                    }
                }
            }
        }
        Rectangle {                                     // ucięty początek ścieżki
            visible: crumbs.visible && crumbs.contentX > 0.5
            x: 1; y: 1; width: 28; height: parent.height - 2
            gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: Style.surface }
                                 GradientStop { position: 1; color: Qt.rgba(Style.surface.r, Style.surface.g, Style.surface.b, 0) } }
        }
        TextField {
            id: path
            anchors.fill: parent
            visible: bar.editing
            onAccepted: {
                if (Network.isAddress(text)) { var address = text; bar.editing = false; win.view.forceActiveFocus(); Network.connectTo(address, "", "", false); return }
                var p = Places.resolve(text, win.folder.path)
                bar.editing = false
                win.view.forceActiveFocus()
                win.go(p)
            }
            onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { bar.editing = false; win.view.forceActiveFocus(); e.accepted = true } }
            input.onActiveFocusChanged: if (!input.activeFocus) bar.editing = false
        }
    }

    // pisanie zawęża listę, Enter szuka też w podkatalogach
    TextField {
        id: search
        anchors.right: right.left; anchors.rightMargin: Style.s2
        anchors.verticalCenter: parent.verticalCenter
        visible: !bar.narrow || bar.searching
        width: !bar.narrow ? 210 : bar.searching ? right.x - nav.x - nav.width - 2 * Style.s2 : 0
        input.onActiveFocusChanged: if (!input.activeFocus && text === "") bar.searching = false
        placeholder: qsTr("Szukaj")
        onTextChanged: { if (text === "" && !input.activeFocus) bar.searching = false; if (win.folder.search !== "" && text !== win.folder.search) win.folder.startSearch(""); if (win.folder.search === "") win.folder.filter = text }
        onAccepted: { if (text.trim() !== "" && !win.folder.trash) win.folder.startSearch(text); win.view.forceActiveFocus() }
        onKeyPressed: (e) => {
            if (e.key === Qt.Key_Escape) { text = ""; win.view.forceActiveFocus(); e.accepted = true }
            else if (e.key === Qt.Key_Down) { win.view.forceActiveFocus(); e.accepted = true }
        }
    }

    Row {
        id: right
        anchors.right: parent.right; anchors.rightMargin: Style.s3
        anchors.verticalCenter: parent.verticalCenter
        Button { visible: bar.narrow && !bar.searching; kind: "subtle"; icon: "search"; tip: qsTr("Szukaj"); onClicked: bar.focusSearch() }
        Button { kind: "subtle"; icon: win.grid ? "view-list" : "view-grid"; tip: win.grid ? qsTr("Widok listy") : qsTr("Widok ikon"); onClicked: win.grid = !win.grid }
        Button { kind: "subtle"; icon: "view-split"; tip: qsTr("Dwa panele"); visible: win.canSplit; onClicked: win.toggleSplit() }
        Button {
            id: more
            kind: "subtle"; icon: "chevron-down"; tip: qsTr("Więcej")
            onClicked: {
                var p = more.mapToItem(null, more.width, more.height)
                var sort = (key, label) => ({ id: key, label: label, checked: win.folder.sortKey === key, icon: win.folder.sortKey === key ? (win.folder.descending ? "arrow-down" : "arrow-up") : undefined,
                                              run: () => win.folder.sortBy(key, win.folder.sortKey === key && !win.folder.descending) })
                var items = [
                    { id: "folder", label: qsTr("Nowy katalog"), icon: "folder-new", enabled: win.canCreate, run: () => dialogs.create(true) },
                    { id: "tab", label: qsTr("Nowa karta"), icon: "plus", run: () => win.newTab(win.folder.path, false) },
                    { id: "window", label: qsTr("Nowe okno"), icon: "external", run: () => Apps.newWindow(win.folder.path) },
                    { id: "split", label: qsTr("Dwa panele"), icon: "view-split", checked: win.split, enabled: win.canSplit, run: () => win.toggleSplit() },
                    { id: "server", label: qsTr("Połącz z serwerem…"), icon: "network", run: () => dialogs.server() },
                    { separator: true },
                    { id: "bigger", label: qsTr("Większe ikony"), icon: "plus", enabled: win.grid, run: () => win.zoom(1) },
                    { id: "smaller", label: qsTr("Mniejsze ikony"), icon: "minus", enabled: win.grid, run: () => win.zoom(-1) },
                    { id: "own", label: qsTr("Ikony Kafla"), checked: win.ownIcons, run: () => win.ownIcons = !win.ownIcons },
                    { separator: true }, { header: true, label: qsTr("Sortowanie") },
                    sort("name", qsTr("Nazwa")), sort("time", qsTr("Data zmiany")), sort("size", qsTr("Rozmiar")), sort("type", qsTr("Typ")),
                    { separator: true },
                    { id: "hidden", label: qsTr("Pokaż ukryte pliki"), checked: win.folder.showHidden, run: () => win.folder.showHidden = !win.folder.showHidden },
                    { separator: true },
                    { id: "about", label: qsTr("O programie"), icon: "about", run: () => dialogs.about() }]
                dialogs.menu(p.x - 260, p.y, win.choosing ? items.filter(i => ["tab", "window", "split", "about"].indexOf(i.id) < 0) : items)
            }
        }
    }
}
