import QtQuick
import Kafel.Ui
import KafelTerminal.Core

// Zawartość karty: terminal, pasek przewijania i wiadomość po programie, który nie ruszył.
Item {
    id: tab
    property var command: []
    property string dir
    property alias term: term
    property string ended: ""                               // co się stało, gdy program skończył błędem zaraz po starcie
    signal done()
    signal menuWanted(real x, real y)
    signal zoom(int by)

    Component.onCompleted: {
        const error = term.start(command, dir)
        if (error !== "") ended = qsTr("Nie udało się uruchomić „%1”: %2").arg(command.length ? command[0] : qsTr("powłoka")).arg(error)
    }

    Terminal {
        id: term
        objectName: "terminal"
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: info.visible ? info.top : parent.bottom }
        ink: Style.text; paper: Style.highContrast ? Style.bg : Style.dark ? "#17171a" : "#ffffff"; accent: Style.accent
        still: Style.reduceMotion
        focus: true
        Accessible.role: Accessible.EditableText
        Accessible.name: title
        Accessible.focusable: true
        onFinished: (code, atOnce) => { if (atOnce) tab.ended = qsTr("Program zakończył się z kodem %1.").arg(code); else tab.done() }
        onMenuWanted: (x, y) => tab.menuWanted(x, y)
        onOpenUrl: (url) => Qt.openUrlExternally(url)
        Keys.onReturnPressed: (e) => { if (tab.ended !== "") tab.done(); else e.accepted = false }
        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            property real sum: 0
            onWheel: (w) => { sum += w.angleDelta.y; if (Math.abs(sum) >= 120) { tab.zoom(sum > 0 ? 1 : -1); sum = 0 } }
        }
    }

    Item {                                                  // Kafel.Ui.ScrollBar wymaga Flickable, a tu przewijają się wiersze
        id: bar
        anchors { right: parent.right; top: term.top; bottom: term.bottom }
        width: 12
        visible: term.scrollMax > 0
        readonly property real size: Math.max(30, height * term.rows / (term.rows + term.scrollMax))
        Rectangle {
            id: handle
            objectName: "handle"
            readonly property bool wide: area.containsMouse || area.pressed
            anchors.right: parent.right; anchors.rightMargin: 2
            width: wide ? 8 : 4; height: bar.size
            y: (bar.height - height) * term.scrollTop / Math.max(1, term.scrollMax)
            color: wide ? Style.subtext : Style.lineStrong
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true; preventStealing: true
            property real grab: 0
            onPressed: (m) => {
                grab = m.y >= handle.y && m.y <= handle.y + handle.height ? m.y - handle.y : -1
                if (grab < 0) term.scrollPages(m.y < handle.y ? -1 : 1)
            }
            onPositionChanged: (m) => { if (pressed && grab >= 0) term.scrollTop = (m.y - grab) / Math.max(1, bar.height - handle.height) * term.scrollMax }
        }
    }

    Rectangle {                                             // dokąd naprawdę prowadzi odnośnik
        visible: term.hoverUrl !== ""
        anchors { left: term.left; bottom: term.bottom }
        width: Math.min(url.implicitWidth + 2 * Style.s2, parent.width - 20); height: 26
        color: Style.surface; border.width: 1; border.color: Style.lineStrong
        Label { id: url; x: Style.s2; width: parent.width - 2 * x; anchors.verticalCenter: parent.verticalCenter; text: term.hoverUrl; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideMiddle }
    }

    InfoBar {
        id: info
        objectName: "ended"
        anchors.bottom: parent.bottom
        visible: tab.ended !== ""
        kind: "error"
        text: tab.ended
        Button { text: qsTr("Zamknij"); onClicked: tab.done() }
    }
}
