import QtQuick
import Kafel.Ui
import KafelEdytor.Core

// Tekst jednej karty: numery wierszy, pole i pasek przewijania.
Item {
    id: view
    required property var document
    property bool wrap: true
    property int size: 14
    property alias edit: edit
    readonly property int line: spot.line
    readonly property int column: spot.column
    readonly property var spot: { edit.length; return document.place(edit.cursorPosition) }
    signal menuWanted(real x, real y)

    function paint() {
        document.setColors(Style.subtext, Style.success, Style.warning, Style.accentInk, Qt.rgba(Style.accent.r, Style.accent.g, Style.accent.b, Style.dark ? 0.55 : 0.25))
    }
    function select(start, end) { edit.select(start, end); show() }
    function show() {
        const r = edit.cursorRectangle, top = r.y + edit.y, m = r.height
        if (top < flick.contentY + m) flick.contentY = Math.max(0, top - m)
        else if (top + r.height > flick.contentY + flick.height - m) flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, top + r.height + m - flick.height))
        const x = r.x + edit.x
        if (wrap) flick.contentX = 0
        else if (x < flick.contentX + 20) flick.contentX = Math.max(0, x - 60)
        else if (x > flick.contentX + flick.width - 20) flick.contentX = x - flick.width + 60
    }
    function goTo(line) { edit.cursorPosition = document.lineStart(line); show(); edit.forceActiveFocus() }
    function page(by, keep) {
        const r = edit.cursorRectangle, step = Math.max(r.height, flick.height - 2 * r.height)
        const to = edit.positionAt(r.x, Math.max(0, Math.min(edit.height, r.y + r.height / 2 + by * step)))
        if (keep) edit.moveCursorSelection(to, TextEdit.SelectCharacters); else edit.cursorPosition = to
    }
    function indent(out) {
        const a = edit.selectionStart, b = edit.selectionEnd
        if (!out && document.place(a).line === document.place(b).line) {
            const u = document.unit()
            document.replace(a, b, u === "\t" ? u : " ".repeat(u.length - (document.place(a).column - 1) % u.length))
            return
        }
        const many = a !== b, r = document.shift(a, b, out)
        if (many) edit.select(r.start, r.end)
    }

    readonly property var look: [Style.dark, Style.accent, Style.highContrast]
    onLookChanged: paint()
    onWrapChanged: Qt.callLater(show)
    Component.onCompleted: { paint(); document.attach(edit.textDocument); edit.cursorPosition = 0; gutter.count() }
    Connections {
        target: view.document
        property int at: 0                                  // miejsce kursora i widoku sprzed wczytania pliku na nowo
        property real y: 0
        function onReloading() { at = edit.cursorPosition; y = flick.contentY }
        function onReloaded() { edit.cursorPosition = Math.min(at, edit.length); flick.contentY = Math.max(0, Math.min(y, flick.contentHeight - flick.height)) }
    }

    FontMetrics { id: fm; font: edit.font }
    Rectangle { anchors.fill: parent; color: Style.surface }
    Gutter {
        id: gutter
        property int digits: 3                              // przypisywane, nie wiązane: szerokość zmienia zawijanie, a ono wysokość tekstu
        function count() { digits = Math.max(3, String(view.document.lines()).length) }
        width: Math.ceil(digits * fm.averageCharacterWidth) + 26; height: parent.height
        document: edit.textDocument
        scroll: flick.contentY - edit.y - edit.topPadding
        font: edit.font
        color: Style.faint; currentColor: Style.text
        current: view.line
    }
    Flickable {
        id: flick
        objectName: "flick"
        x: gutter.width; width: parent.width - x; height: parent.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: view.wrap ? width : Math.max(width, edit.contentWidth + 40)
        contentHeight: Math.max(height, edit.height)
        TextEdit {
            id: edit
            objectName: "edit"
            Accessible.name: view.document.name
            width: flick.contentWidth
            height: Math.max(implicitHeight, flick.height)
            topPadding: Style.s2; bottomPadding: Style.s5; leftPadding: 2; rightPadding: Style.s4
            textFormat: TextEdit.PlainText
            wrapMode: view.wrap ? TextEdit.Wrap : TextEdit.NoWrap
            font.family: "monospace"; font.pixelSize: view.size
            tabStopDistance: 4 * fm.advanceWidth(" ")
            color: Style.text; selectionColor: Style.accent; selectedTextColor: Style.accentText
            selectByMouse: true; persistentSelection: true
            onTextChanged: gutter.count()
            onCursorRectangleChanged: if (activeFocus) view.show()
            Keys.onPressed: (e) => {
                const ctrl = e.modifiers & Qt.ControlModifier, shift = e.modifiers & Qt.ShiftModifier, alt = e.modifiers & Qt.AltModifier
                e.accepted = true
                if (!ctrl && !alt) switch (e.key) {
                case Qt.Key_Return: case Qt.Key_Enter: view.document.replace(selectionStart, selectionEnd, view.document.newLine(selectionStart)); return
                case Qt.Key_Tab: view.indent(false); return
                case Qt.Key_Backtab: view.indent(true); return
                case Qt.Key_PageUp: view.page(-1, shift); return
                case Qt.Key_PageDown: view.page(1, shift); return
                }
                e.accepted = false
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                cursorShape: Qt.IBeamCursor
                onPressed: (m) => {
                    edit.forceActiveFocus()
                    const at = edit.positionAt(m.x, m.y)
                    if (at < edit.selectionStart || at > edit.selectionEnd || edit.selectedText === "") edit.cursorPosition = at
                    const p = mapToItem(view, m.x, m.y)
                    view.menuWanted(p.x, p.y)
                }
            }
        }
    }
    ScrollBar { flickable: flick; parent: view }
}
