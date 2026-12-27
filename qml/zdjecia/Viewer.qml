import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelZdjecia.Core

// Zdjęcia: jedno na cały ekran okna, pod nim pasek z działaniami i miniatury katalogu.
Window {
    id: win
    width: Math.min(1060, Screen.width - 20); height: Math.min(720, Screen.height - 90)
    minimumWidth: 420; minimumHeight: 320
    visible: true
    title: Photos.name
    color: full ? "black" : Style.bg

    SystemLook {}

    readonly property bool full: visibility === Window.FullScreen
    property int before: Window.Windowed                    // do czego wraca pełny ekran
    property bool showInfo: false
    property bool playing: false
    property alias stage: stage
    property string trashed: ""                             // ostatnio usunięte – do cofnięcia
    property string note: ""
    property string noteKind: "info"
    property bool noteUndo: false
    readonly property bool controls: !full || awake.running || menuArea.hovered

    function go(by) {
        if (!Photos.count) return
        const to = Photos.index + by
        if (to < 0 || to >= Photos.count) return
        Photos.index = to
    }
    function setFull(on) {
        if (on === full) return
        if (on) { before = visibility; showFullScreen() } else { play(false); if (before === Window.Maximized) showMaximized(); else showNormal() }
    }
    function play(on) {
        on = on && Photos.count > 1
        if (on === playing) return
        playing = on
        Photos.keepAwake(on)
        if (on) { stage.reset(); setFull(true) }
    }
    function turn(by) { if (stage.ready && !Photos.saving) stage.turns = (stage.turns + by + 4) % 4 }
    function tell(kind, text, undo) { note = text; noteKind = kind; noteUndo = !!undo; hideNote.restart() }
    function remove() {
        if (Photos.path === "" || !Photos.canDelete || FileOps.busy) return
        play(false)
        if (Photos.remote) { confirm.open = true; confirm.forceActiveFocus(); return }
        trashed = Photos.path
        FileOps.trash([Photos.path])
    }
    function undo() {
        if (trashed === "" || FileOps.busy || FileOps.undoText === "") return
        Photos.showLater(trashed)
        trashed = ""
        note = ""
        FileOps.undo()
    }
    function copy() { if (Photos.path === "") return; Shell.setClipboard([Photos.path], false); tell("info", qsTr("Zdjęcie skopiowane – można je wkleić w Plikach.")) }
    function toggleInfo() { showInfo = !showInfo; Shell.setPref("info", showInfo) }

    Component.onCompleted: { width = width; height = height; showInfo = Shell.pref("info", "false").toString() === "true"; keys.forceActiveFocus() }

    property string shown: Photos.source                    // inne zdjęcie albo to samo zapisane na nowo
    onShownChanged: { stage.turns = 0; stage.reset(); if (playing) slide.restart() }

    Connections {
        target: FileOps
        function onFinished(kind, results, errors) {
            if (errors.length) win.tell("error", errors[0])
            else if (kind === FileOps.Trash) win.tell("info", qsTr("Zdjęcie przeniesione do kosza."), true)
        }
    }
    Connections {
        target: Photos
        function onSaved(path, error) { if (error !== "") win.tell("error", error) }
    }
    Timer { id: hideNote; interval: 8000; onTriggered: win.note = "" }
    Timer { id: slide; interval: 5000; running: win.playing && !stage.animated; repeat: true
            onTriggered: if (stage.ready || stage.failed) { if (Photos.index < Photos.count - 1) win.go(1); else Photos.index = 0 } }
    Timer { id: awake; interval: 2500 }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: (e) => {
            e.accepted = true
            const ctrl = e.modifiers & Qt.ControlModifier, shift = e.modifiers & Qt.ShiftModifier
            switch (e.key) {
            case Qt.Key_Left: case Qt.Key_PageUp: case Qt.Key_Backspace: if (stage.zoomed && e.key === Qt.Key_Left) stage.pan(-80, 0); else win.go(-1); return
            case Qt.Key_Right: case Qt.Key_PageDown: if (stage.zoomed && e.key === Qt.Key_Right) stage.pan(80, 0); else win.go(1); return
            case Qt.Key_Up: stage.pan(0, -80); return
            case Qt.Key_Down: stage.pan(0, 80); return
            case Qt.Key_Home: win.go(-Photos.index); return
            case Qt.Key_End: win.go(Photos.count - 1 - Photos.index); return
            case Qt.Key_Plus: case Qt.Key_Equal: stage.zoomBy(1.25); return
            case Qt.Key_Minus: stage.zoomBy(0.8); return
            case Qt.Key_0: stage.reset(); return
            case Qt.Key_1: stage.actual(); return
            case Qt.Key_R: win.turn(shift ? -1 : 1); return
            case Qt.Key_S: if (ctrl && saveBar.visible) Photos.saveTurn(stage.turns); return
            case Qt.Key_I: win.toggleInfo(); return
            case Qt.Key_Delete: win.remove(); return
            case Qt.Key_Z: if (ctrl) win.undo(); return
            case Qt.Key_C: if (ctrl) win.copy(); return
            case Qt.Key_Space: win.play(!win.playing); return
            case Qt.Key_F5: win.play(true); return
            case Qt.Key_F: case Qt.Key_F11: win.setFull(!win.full); return
            case Qt.Key_Escape: if (win.full) win.setFull(false); else win.close(); return
            case Qt.Key_Q: case Qt.Key_W: if (ctrl) win.close(); return
            }
            e.accepted = false
        }

        HoverHandler {
            cursorShape: win.full && !win.controls ? Qt.BlankCursor : undefined
            property point last
            onPointChanged: {
                const p = point.scenePosition
                if (Math.abs(p.x - last.x) + Math.abs(p.y - last.y) < 3) return      // nowe zdjęcie pod nieruchomą myszą to nie ruch
                last = Qt.point(p.x, p.y)
                if (win.full) awake.restart()
            }
        }

        Stage {
            id: stage
            anchors { left: parent.left; top: parent.top; right: info.visible ? info.left : parent.right; bottom: win.full ? parent.bottom : bar.top }
            onSwiped: (by) => win.go(by)
            onDoubleTapped: win.setFull(!win.full)
        }
        Column {
            anchors.centerIn: stage
            visible: !Photos.count || stage.failed
            spacing: Style.s3
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "photo"; size: 64; color: Style.faint }
            Label { anchors.horizontalCenter: parent.horizontalCenter; secondary: true; textFormat: Text.PlainText
                    text: Photos.loading && !Photos.count ? qsTr("Wczytywanie…") : !Photos.count ? qsTr("W tym katalogu nie ma zdjęć.") : qsTr("Nie da się pokazać pliku „%1”.").arg(Photos.name) }
        }

        InfoPanel {
            id: info
            visible: win.showInfo && !win.full && win.width >= 640
            anchors { right: parent.right; top: parent.top; bottom: bar.top }
            onProblem: (text) => win.tell("error", text)
        }

        // strzałki przy krawędziach zdjęcia
        Repeater {
            model: [-1, 1]
            Rectangle {
                id: arrow
                required property int modelData
                readonly property bool can: modelData < 0 ? Photos.index > 0 : Photos.index < Photos.count - 1
                x: modelData < 0 ? Style.s3 : stage.width - width - Style.s3
                y: (stage.height - height) / 2
                width: 44; height: 64
                visible: can && win.controls
                opacity: ama.containsMouse ? 0.95 : 0.6
                color: Style.surface
                Icon { anchors.centerIn: parent; name: arrow.modelData < 0 ? "chevron-left" : "chevron-right"; size: 24 }
                MouseArea { id: ama; anchors.fill: parent; hoverEnabled: true; onClicked: win.go(arrow.modelData) }
            }
        }

        Column {
            anchors { left: stage.left; right: stage.right; bottom: win.full ? parent.bottom : bar.top; bottomMargin: win.full && win.controls ? bar.height : 0 }
            InfoBar {
                id: saveBar
                objectName: "saveBar"
                visible: stage.turns !== 0 && !win.playing && Photos.info.turnable === true
                text: qsTr("Obrót widać na razie tylko tutaj.")
                Button { text: Photos.saving ? qsTr("Zapisywanie…") : qsTr("Zapisz w pliku"); kind: "accent"; activeFocusOnTab: false; enabled: !Photos.saving; onClicked: Photos.saveTurn(stage.turns) }
            }
            InfoBar {
                visible: win.note !== ""
                kind: win.noteKind; text: win.note
                Button { visible: win.noteUndo; text: qsTr("Cofnij"); activeFocusOnTab: false; onClicked: win.undo() }
            }
        }

        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: tools.height + (strip.visible ? strip.height : 0)
            visible: win.controls
            color: Style.surface
            Rectangle { width: parent.width; height: 1; color: Style.line }
            HoverHandler { id: menuArea }
            MouseArea { anchors.fill: parent }
            Item {
                id: tools
                width: parent.width; height: 50
                component Tool: Button { kind: "subtle"; activeFocusOnTab: false; anchors.verticalCenter: parent.verticalCenter }
                Label {
                    x: Style.s4; width: middle.x - 2 * Style.s4; anchors.verticalCenter: parent.verticalCenter
                    visible: width > 60
                    wrapMode: Text.NoWrap; elide: Text.ElideMiddle; textFormat: Text.PlainText; secondary: true
                    text: Photos.count ? qsTr("%1 z %2").arg(Photos.index + 1).arg(Photos.count) + "  ·  " + Photos.name : ""
                }
                Row {
                    id: middle
                    objectName: "middle"
                    x: Math.max(0, Math.min((parent.width - width) / 2, rest.x - width))     // w wąskim oknie obok przycisków z prawej
                    height: parent.height
                    Tool { icon: "minus"; tip: qsTr("Pomniejsz"); enabled: stage.ready && stage.zoom > 0; onClicked: stage.zoomBy(0.8) }
                    Tool { width: 68; text: stage.percent + "%"; tip: stage.zoom > 0 ? qsTr("Dopasuj do okna") : qsTr("Prawdziwy rozmiar"); enabled: stage.ready; onClicked: stage.zoom > 0 ? stage.reset() : stage.actual() }
                    Tool { icon: "plus"; tip: qsTr("Powiększ"); enabled: stage.ready; onClicked: stage.zoomBy(1.25) }
                    Tool { icon: "rotate-left"; tip: qsTr("Obróć w lewo"); enabled: stage.ready; onClicked: win.turn(-1) }
                    Tool { icon: "rotate-right"; tip: qsTr("Obróć w prawo"); enabled: stage.ready; onClicked: win.turn(1) }
                }
                Row {
                    id: rest
                    objectName: "rest"
                    anchors.right: parent.right; anchors.rightMargin: Style.s2
                    height: parent.height
                    Tool { icon: win.playing ? "pause" : "play"; tip: win.playing ? qsTr("Zatrzymaj pokaz") : qsTr("Pokaz slajdów"); enabled: Photos.count > 1; onClicked: win.play(!win.playing) }
                    Tool { icon: "fullscreen"; tip: qsTr("Pełny ekran"); checked: win.full; onClicked: win.setFull(!win.full) }
                    Tool { icon: "info"; tip: qsTr("Dane zdjęcia"); checked: win.showInfo; visible: !win.full; onClicked: win.toggleInfo() }
                    Tool { icon: "trash"; tip: qsTr("Do kosza"); enabled: Photos.path !== "" && Photos.canDelete && !FileOps.busy; onClicked: win.remove() }
                    Tool { id: more; objectName: "more"; icon: "more"; tip: qsTr("Więcej"); visible: !win.full; onClicked: menu.open() }
                }
            }
            ListView {
                id: strip
                objectName: "strip"
                anchors.top: tools.bottom
                width: parent.width; height: 72
                visible: Photos.count > 1 && !win.full && win.height >= 460
                orientation: ListView.Horizontal
                clip: true
                spacing: 4
                leftMargin: Style.s3; rightMargin: Style.s3
                boundsBehavior: Flickable.StopAtBounds
                model: visible ? Photos.thumbs : []
                currentIndex: Photos.index
                highlightMoveDuration: Style.fast
                highlightRangeMode: ListView.ApplyRange
                preferredHighlightBegin: width / 2 - 32; preferredHighlightEnd: width / 2 + 32
                delegate: Item {
                    id: cell
                    required property int index
                    required property string modelData
                    width: 64; height: 64
                    Rectangle {
                        anchors.fill: parent
                        color: Style.control
                        border.width: cell.ListView.isCurrentItem ? 3 : 0; border.color: Style.accentInk
                        Image {
                            id: mini
                            anchors.fill: parent; anchors.margins: 3
                            source: cell.modelData
                            sourceSize: Qt.size(128, 128)
                            fillMode: Image.PreserveAspectCrop
                            clip: true
                        }
                        Icon { anchors.centerIn: parent; visible: mini.status !== Image.Ready; name: "photo"; size: 24; color: Style.faint }
                    }
                    MouseArea { anchors.fill: parent; onClicked: Photos.index = cell.index }
                }
            }
        }

        MouseArea {
            id: menu
            objectName: "menu"
            anchors.fill: parent
            visible: false
            acceptedButtons: Qt.AllButtons
            onPressed: hide()
            onWheel: (w) => w.accepted = true
            function hide() { visible = false; keys.forceActiveFocus() }
            function open() {
                const p = more.mapToItem(menu, more.width, 0)
                list.x = Math.max(4, p.x - list.width); list.y = Math.max(4, p.y - list.height)
                visible = true
                list.forceActiveFocus()
            }
            MenuList {
                id: list
                objectName: "menuList"
                items: [{ id: "copy", label: qsTr("Kopiuj zdjęcie"), icon: "copy", enabled: Photos.path !== "" }, { separator: true }, { id: "about", label: qsTr("O programie"), icon: "about" }]
                Keys.onEscapePressed: menu.hide()
                onTriggered: (item) => { menu.hide(); if (item.id === "copy") win.copy(); else { about.visible = true; aboutBox.forceActiveFocus() } }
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
                anchors.centerIn: parent
                width: Math.min(420, parent.width - 40)
                icon: "qrc:/icons/kafel-zdjecia.svg"; name: qsTr("Zdjęcia"); website: "https://github.com/kacper12gry/Kafel-Pliki"
                description: qsTr("Przeglądarka zdjęć Kafla")
                onClosed: { about.visible = false; keys.forceActiveFocus() }
            }
        }

        Rectangle {
            id: confirm
            property bool open: false
            anchors.fill: parent
            visible: open
            color: Style.scrim
            function done() { open = false; keys.forceActiveFocus() }
            Keys.onEscapePressed: done()
            MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
            Dialog {
                anchors.centerIn: parent
                width: Math.min(460, parent.width - 40)
                danger: true
                title: qsTr("Usunąć na zawsze?")
                text: qsTr("„%1” – tego nie da się cofnąć.").arg(Photos.name)
                buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: qsTr("Usuń na zawsze"), kind: "danger" }]
                onRejected: confirm.done()
                onClicked: (id) => { const p = Photos.path; confirm.done(); if (id === "yes") FileOps.remove([p]) }
            }
        }
    }
    onClosing: Photos.keepAwake(false)
}
