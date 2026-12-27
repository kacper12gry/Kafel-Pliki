import QtQuick
import Kafel.Ui
import KafelEdytor.Core

// Szukanie i zamiana w bieżącej karcie.
Rectangle {
    id: bar
    property var view                                       // TextView
    property bool replacing: false
    property bool matchCase: false
    property int found: 0
    height: rows.height + 2 * Style.s2
    color: Style.surface
    signal closed()
    signal told(string text)

    function open(replace) {
        replacing = replace
        const s = view.edit.selectedText
        if (s !== "" && s.indexOf("\u2029") < 0) what.text = s
        visible = true
        what.forceActiveFocus(); what.input.selectAll()
        refresh()
    }
    function refresh() {
        if (!view) return
        view.document.highlight(visible ? what.text : "", matchCase)
        found = visible ? view.document.count(what.text, matchCase) : 0
    }
    function go(back) {
        const e = view.edit, r = view.document.find(what.text, back ? e.selectionStart : e.selectionEnd, back, matchCase)
        if (r.start !== undefined) view.select(r.start, r.end)
    }
    function first() {                                      // w trakcie pisania: od początku zaznaczenia, nie za nim
        const r = view.document.find(what.text, view.edit.selectionStart, false, matchCase)
        if (r.start !== undefined) view.select(r.start, r.end)
    }
    function replaceOne() {
        const e = view.edit, r = view.document.find(what.text, e.selectionStart, false, matchCase)
        if (r.start === undefined) return
        if (r.start === e.selectionStart && r.end === e.selectionEnd) { view.document.replace(r.start, r.end, by.text); e.deselect() }
        go(false)
    }
    function replaceAll() { const n = view.document.replaceAll(what.text, by.text, matchCase); told(qsTr("Zamienione miejsca: %1").arg(n)) }
    function close() { visible = false; refresh(); closed() }

    onViewChanged: refresh()
    onMatchCaseChanged: refresh()
    Connections { target: bar.visible && bar.view ? bar.view.edit : null; function onTextChanged() { later.restart() } }
    Timer { id: later; interval: 200; onTriggered: bar.refresh() }
    Keys.onEscapePressed: close()

    Rectangle { width: parent.width; height: 1; color: Style.line }
    Column {
        id: rows
        x: Style.s3; y: Style.s2; width: parent.width - 2 * Style.s3
        spacing: Style.s2
        readonly property real field: Math.min(320, width - 260)
        Row {
            spacing: Style.s1
            TextField {
                id: what
                objectName: "what"
                width: rows.field
                placeholder: qsTr("Szukaj")
                onTextChanged: if (bar.visible) { bar.refresh(); bar.first() }
                onKeyPressed: (e) => { if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { bar.go(e.modifiers & Qt.ShiftModifier); e.accepted = true } }
            }
            Button { kind: "subtle"; icon: "chevron-left"; tip: qsTr("Poprzednie"); enabled: bar.found > 0; onClicked: bar.go(true) }
            Button { kind: "subtle"; icon: "chevron-right"; tip: qsTr("Następne"); enabled: bar.found > 0; onClicked: bar.go(false) }
            Button { kind: "subtle"; text: "Aa"; tip: qsTr("Rozróżniaj wielkie litery"); Accessible.name: tip; checked: bar.matchCase; onClicked: bar.matchCase = !bar.matchCase }
            Label { anchors.verticalCenter: parent.verticalCenter; leftPadding: Style.s2; wrapMode: Text.NoWrap; secondary: true
                    text: what.text === "" ? "" : bar.found ? qsTr("Znalezione: %1").arg(bar.found) : qsTr("Nie ma") }
        }
        Row {
            visible: bar.replacing
            spacing: Style.s1
            TextField { id: by; objectName: "by"; width: rows.field; placeholder: qsTr("Zamień na"); onAccepted: bar.replaceOne() }
            Button { text: qsTr("Zamień"); enabled: bar.found > 0; onClicked: bar.replaceOne() }
            Button { text: qsTr("Zamień wszystkie"); enabled: bar.found > 0; onClicked: bar.replaceAll() }
        }
    }
    Button { anchors.right: parent.right; anchors.rightMargin: Style.s2; y: Style.s2; kind: "subtle"; icon: "close"; tip: qsTr("Zamknij"); onClicked: bar.close() }
}
