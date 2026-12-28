import QtQuick
import Kafel.Ui

// Szukanie w tym, co wypisał terminal, razem z historią. Enter: wyżej (starsze), Shift+Enter: niżej.
Rectangle {
    id: bar
    property var term
    property bool matchCase: false
    height: Style.controlHeight + 2 * Style.s2
    color: Style.surface
    signal closed()
    function open() { visible = true; what.forceActiveFocus(); what.input.selectAll(); look() }
    function look() { if (term) term.find(visible ? what.text : "", matchCase) }
    function close() { visible = false; look(); closed() }
    onTermChanged: if (visible) look()
    onMatchCaseChanged: look()
    Keys.onEscapePressed: close()

    Rectangle { width: parent.width; height: 1; color: Style.line }
    Row {
        x: Style.s3; y: Style.s2
        spacing: Style.s1
        TextField {
            id: what
            objectName: "what"
            width: Math.max(100, Math.min(320, bar.width - 280))
            placeholder: qsTr("Szukaj")
            onTextChanged: if (bar.visible) bar.look()
            onKeyPressed: (e) => { if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { bar.term.findNext(!(e.modifiers & Qt.ShiftModifier)); e.accepted = true } }
        }
        Button { kind: "subtle"; icon: "chevron-left"; tip: qsTr("Poprzednie"); enabled: !!bar.term && bar.term.found > 0; onClicked: bar.term.findNext(true) }
        Button { kind: "subtle"; icon: "chevron-right"; tip: qsTr("Następne"); enabled: !!bar.term && bar.term.found > 0; onClicked: bar.term.findNext(false) }
        Button { kind: "subtle"; text: "Aa"; tip: qsTr("Rozróżniaj wielkie litery"); Accessible.name: tip; checked: bar.matchCase; onClicked: bar.matchCase = !bar.matchCase }
        Label { anchors.verticalCenter: parent.verticalCenter; leftPadding: Style.s2; wrapMode: Text.NoWrap; secondary: true
                text: what.text === "" || !bar.term ? "" : bar.term.found ? (bar.term.foundAt + 1) + " / " + bar.term.found : qsTr("Nie ma") }
    }
    Button { anchors.right: parent.right; anchors.rightMargin: Style.s2; y: Style.s2; kind: "subtle"; icon: "close"; tip: qsTr("Zamknij"); onClicked: bar.close() }
}
