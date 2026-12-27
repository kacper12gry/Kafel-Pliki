import QtQuick
import Kafel.Ui
import KafelPliki.Core

// Menu i okna dialogowe w oknie programu. Pytanie o zajętą nazwę może wypaść przy otwartym innym oknie – ma własne miejsce.
Item {
    id: d
    readonly property bool open: menuBox.visible || modal.active || clash.visible
    signal closed()
    property var spec: ({})
    property var clashInfo: ({})
    property bool forAll: false
    property alias item: modal.item             // dla testów

    function menu(x, y, items) { menuBox.items = items; menuBox.at = Qt.point(x, y); menuBox.visible = true; menuBox.forceActiveFocus() }
    function show(comp, s) { spec = s; modal.sourceComponent = comp; modal.active = true; modal.forceActiveFocus() }
    // pytanie o hasło archiwum czeka, aż zamknie się inne okno – operacja stoi, dopóki nie dostanie odpowiedzi
    property var secretAsk: null
    function close() { modal.active = false; Shell.stopMeasuring(); if (secretAsk) show(archiveKey, secretAsk); else if (!open) closed() }
    function askSecret(name, wrong) { secretAsk = { name: name, wrong: wrong }; if (!modal.active) show(archiveKey, secretAsk) }
    function giveSecret(text) { secretAsk = null; close(); FileOps.givePassword(text) }
    function dropSecret() { if (secretAsk) { var shown = spec === secretAsk; secretAsk = null; if (shown) close() } }
    function server(address, user, problem) { show(connecting, { address: address || "", user: user || "", problem: problem || (Network.available() ? "" : qsTr("Do połączenia potrzebny jest pakiet kio-fuse.")) }) }
    readonly property bool connectingNow: modal.active && modal.sourceComponent === connecting
    function about() { show(aboutBox, {}) }
    function ask(s) { show(confirm, s) }        // { title, text, accept, danger, action }
    function errors(title, list) {
        ask({ title: title, text: list.slice(0, 8).join("\n") + (list.length > 8 ? "\n" + qsTr("…i jeszcze %1").arg(list.length - 8) : ""), accept: qsTr("Zamknij"), only: true, action: () => {} })
    }
    function rename(path, name, dir) { show(naming, { title: qsTr("Zmień nazwę"), name: name, dir: dir, accept: qsTr("Zmień"), action: (n) => { var e = FileOps.rename(path, n); if (!e) win.folder.selectLater([win.parentOf(path).replace(/\/$/, "") + "/" + n]); return e } }) }
    function renameMany(paths) { show(manyNames, { paths: paths }) }
    function preview() { if (win.view.currentIndex < 0) return; if (!win.folder.selectedCount) win.folder.select(win.view.currentIndex); show(quickLook, {}) }
    function create(folder) {
        var where = win.folder.path
        show(naming, { title: folder ? qsTr("Nowy katalog") : qsTr("Nowy plik"), name: folder ? qsTr("Nowy katalog") : qsTr("Nowy plik.txt"), dir: folder, accept: qsTr("Utwórz"),
                       action: (n) => { var e = folder ? FileOps.makeFolder(where, n) : FileOps.makeFile(where, n); if (!e) win.folder.selectLater([where.replace(/\/$/, "") + "/" + n]); return e } })
    }
    function compress(paths) {
        var where = win.folder.path.replace(/\/$/, ""), base = paths.length === 1 ? paths[0].split("/").pop() : win.folder.path.split("/").pop() || qsTr("Archiwum")
        show(naming, { title: qsTr("Spakuj"), name: FileOps.freeArchive(where, base), dir: false, accept: qsTr("Spakuj"), hint: qsTr("Format wynika z końcówki: .zip, .7z, .tar.gz, .tar.xz, .tar.zst."), secret: qsTr("Hasło (niekonieczne)"),
                       action: (n, key) => { var e = FileOps.archiveError(n, key); if (!e) FileOps.compress(paths, where + "/" + n, key); return e } })
    }
    function unlock(volume, label) { show(password, { volume: volume, label: label }) }
    function unlockFailed(message) { if (modal.item && modal.item.failed) modal.item.failed(message) }
    function openWith(paths) { show(chooser, { paths: paths, mime: Apps.mimeOf(paths[0]) }) }
    function properties(paths) { Shell.measure(paths); show(props, { paths: paths, info: Shell.details(paths[0]) }) }
    function look(paths) { show(looks, { paths: paths, now: FolderLook.parts(paths[0]) }) }
    function conflict(info) { clashInfo = info; forAll = false; clash.visible = true; clash.forceActiveFocus() }
    function answer(a) { clash.visible = false; FileOps.answer(a, forAll); if (!open) closed() }

    // ---------- menu ----------
    FocusScope {
        id: menuBox
        anchors.fill: parent
        visible: false
        property var items: []
        property point at
        function dismiss() { visible = false; if (!d.open) d.closed() }
        Keys.onEscapePressed: dismiss()
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: menuBox.dismiss(); onWheel: menuBox.dismiss() }
        MenuList {
            focus: true
            items: menuBox.items
            maxHeight: d.height - 2 * Style.s4
            x: Math.max(0, Math.min(menuBox.at.x, d.width - width - Style.s1))
            y: Math.max(0, Math.min(menuBox.at.y, d.height - height - Style.s1))
            onTriggered: (i) => { menuBox.dismiss(); if (i.run) i.run() }
        }
    }

    // ---------- okna ----------
    Rectangle { anchors.fill: parent; visible: modal.active || clash.visible; color: Style.scrim; MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true } }
    Loader { id: modal; active: false; anchors.centerIn: parent; visible: !clash.visible; focus: true }

    Component {
        id: confirm
        Dialog {
            focus: true
            width: Math.min(460, d.width - 2 * Style.s4)
            title: d.spec.title; text: d.spec.text || ""; danger: !!d.spec.danger
            buttons: (d.spec.only ? [] : [{ id: "no", label: qsTr("Anuluj") }]).concat([{ id: "yes", label: d.spec.accept, kind: d.spec.danger ? "danger" : "accent" }])
            function accept() { var a = d.spec.action; d.close(); a() }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            // Enter nie usuwa na zawsze – do tego trzeba wybrać przycisk
            Keys.onReturnPressed: if (!d.spec.danger) accept()
            Keys.onEnterPressed: if (!d.spec.danger) accept()
        }
    }
    Component {
        id: naming
        Dialog {
            id: nd
            property string problem: ""
            width: Math.min(460, d.width - 2 * Style.s4)
            title: d.spec.title
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: d.spec.accept, kind: "accent" }]
            function accept() { problem = d.spec.action(field.text, lockWith.text); if (problem === "") d.close() }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            TextField {
                id: field
                width: parent.width
                text: d.spec.name
                onAccepted: nd.accept()
                onTextChanged: nd.problem = ""
                Component.onCompleted: {                        // zaznaczona nazwa bez rozszerzenia
                    input.forceActiveFocus()
                    var dot = d.spec.dir ? -1 : text.lastIndexOf(".")
                    input.select(0, dot > 0 ? dot : text.length)
                }
            }
            TextField { id: lockWith; objectName: "archivePassword"; visible: !!d.spec.secret; width: parent.width; password: true; placeholder: d.spec.secret || ""; onAccepted: nd.accept(); onTextChanged: nd.problem = "" }
            Label { width: parent.width; visible: text !== ""; text: nd.problem; color: Style.danger }
            Label { width: parent.width; visible: text !== ""; text: d.spec.hint || ""; secondary: true; level: "caption" }
        }
    }
    Component {
        id: aboutBox
        AboutDialog {
            width: Math.min(420, d.width - 2 * Style.s4)
            icon: "qrc:/icons/kafel-pliki.svg"; name: qsTr("Pliki"); website: "https://github.com/kacper12gry/Kafel-Pliki"
            description: qsTr("Menedżer plików Kafla")
            onClosed: d.close()
        }
    }
    Component { id: quickLook; Preview { width: d.width - 2 * Style.s5; height: d.height - 2 * Style.s5; onClosed: d.close() } }
    Component {
        id: manyNames
        Dialog {
            id: mn
            property bool numbers: false
            property string problem: ""
            readonly property var plan: FileOps.plannedNames(d.spec.paths, numbers ? { mode: "number", base: base.text, start: parseInt(start.text) || 0 } : { mode: "replace", find: find.text, with: put.text })
            width: Math.min(560, d.width - 2 * Style.s4)
            title: qsTr("Zmień nazwy %n elementu", "", d.spec.paths.length)
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: qsTr("Zmień"), kind: "accent", enabled: plan.changed > 0 && plan.bad === 0 }]
            function accept() {
                if (!plan.changed || plan.bad) return
                var names = plan.items.map(i => i.name)
                problem = FileOps.renameMany(d.spec.paths, names)
                if (problem !== "") return
                win.folder.selectLater(d.spec.paths.map((p, i) => win.parentOf(p).replace(/\/$/, "") + "/" + names[i]))
                d.close()
            }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            onPlanChanged: problem = ""
            Row {
                spacing: Style.s2
                Button { text: qsTr("Zamień tekst"); checked: !mn.numbers; onClicked: { mn.numbers = false; find.input.forceActiveFocus() } }
                Button { objectName: "renameNumbers"; text: qsTr("Numeruj"); checked: mn.numbers; onClicked: { mn.numbers = true; base.input.forceActiveFocus() } }
            }
            TextField { id: find; visible: !mn.numbers; width: parent.width; placeholder: qsTr("Szukany tekst w nazwie"); onAccepted: mn.accept(); Component.onCompleted: input.forceActiveFocus() }
            TextField { id: put; objectName: "renameWith"; visible: !mn.numbers; width: parent.width; placeholder: qsTr("Zamień na (puste – usuń)"); onAccepted: mn.accept() }
            Row {
                visible: mn.numbers
                width: parent.width; spacing: Style.s2
                TextField { id: base; width: parent.width - start.width - Style.s2; placeholder: qsTr("Nazwa, np. Wakacje ##"); onAccepted: mn.accept() }
                TextField { id: start; width: 90; text: "1"; onAccepted: mn.accept() }
            }
            Label { visible: mn.numbers; width: parent.width; level: "caption"; secondary: true; text: qsTr("Znaki # to miejsce numeru. Obok: od którego zacząć. Kolejność jak na liście.") }
            Rectangle {
                width: parent.width; height: Math.min(list.contentHeight, 168) + 2
                color: Style.bg; border.width: 1; border.color: Style.line
                ListView {
                    id: list
                    x: 1; y: 1; width: parent.width - 2; height: parent.height - 2
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: mn.plan.items
                    delegate: Item {
                        id: line
                        required property var modelData
                        readonly property bool same: modelData.was === modelData.name
                        width: list.width; height: 28
                        Label { x: Style.s2; width: parent.width / 2 - x - Style.s3; anchors.verticalCenter: parent.verticalCenter; text: line.modelData.was; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideMiddle; secondary: true }
                        Icon { x: parent.width / 2 - Style.s2; anchors.verticalCenter: parent.verticalCenter; size: 14; name: "arrow-right"; color: Style.faint }
                        Label { x: parent.width / 2 + Style.s3; width: parent.width / 2 - Style.s3 - Style.s2; anchors.verticalCenter: parent.verticalCenter; text: line.modelData.name; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideMiddle
                                color: line.modelData.error !== "" ? Style.danger : line.same ? Style.subtext : Style.text }
                    }
                }
                ScrollBar { flickable: list; parent: list.parent }
            }
            Label { width: parent.width; visible: text !== ""; color: Style.danger; text: mn.problem || (mn.plan.bad ? mn.plan.items.find(i => i.error !== "").error : "") }
        }
    }
    Component {
        id: password
        Dialog {
            id: pw
            property string problem: ""
            property bool waiting: false
            width: Math.min(460, d.width - 2 * Style.s4)
            title: qsTr("Zaszyfrowany nośnik"); text: qsTr("Podaj hasło do „%1”.").arg(d.spec.label)
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: qsTr("Odblokuj"), kind: "accent", enabled: !waiting }]
            function accept() { if (waiting || secret.text === "") return; waiting = true; problem = ""; Disks.unlock(d.spec.volume, secret.text) }
            function failed(message) { waiting = false; problem = message; secret.input.selectAll() }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            TextField { id: secret; width: parent.width; password: true; onAccepted: pw.accept(); Component.onCompleted: input.forceActiveFocus() }
            Label { width: parent.width; visible: text !== ""; text: pw.problem; color: Style.danger }
        }
    }
    Component {
        id: archiveKey
        Dialog {
            id: ak
            width: Math.min(460, d.width - 2 * Style.s4)
            title: qsTr("Archiwum z hasłem"); text: qsTr("Podaj hasło do „%1”.").arg(d.spec.name)
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: qsTr("Wypakuj"), kind: "accent" }]
            function accept() { if (key.text !== "") d.giveSecret(key.text) }
            onClicked: (id) => { if (id === "yes") accept(); else d.giveSecret("") }
            onRejected: d.giveSecret("")
            TextField { id: key; objectName: "archiveKey"; width: parent.width; password: true; onAccepted: ak.accept(); Component.onCompleted: input.forceActiveFocus() }
            Label { width: parent.width; visible: d.spec.wrong === true && key.text === ""; text: qsTr("To hasło nie pasuje. Spróbuj jeszcze raz."); color: Style.danger }
        }
    }
    Component {
        id: connecting
        Dialog {
            id: cn
            property string problem: d.spec.problem
            property bool waiting: false
            width: Math.min(480, d.width - 2 * Style.s4)
            title: qsTr("Połącz z serwerem")
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: waiting ? qsTr("Łączenie…") : qsTr("Połącz"), kind: "accent", enabled: !waiting }]
            function accept() { if (waiting) return; problem = ""; waiting = true; Network.connectTo(address.text, user.text, secret.text, keep.checked) }
            function failed(message) { waiting = false; problem = message }
            function quit() { Network.giveUp(); d.close() }
            onClicked: (id) => { if (id === "yes") accept(); else quit() }
            onRejected: quit()
            TextField { id: address; objectName: "serverAddress"; width: parent.width; text: d.spec.address; placeholder: "smb://nas/filmy"; onAccepted: cn.accept(); Component.onCompleted: if (text === "") input.forceActiveFocus() }
            Label { width: parent.width; secondary: true; level: "caption"; text: qsTr("smb:// – Windows i NAS, sftp:// – SSH, https:// – WebDAV, a także ftp:// i nfs://") }
            TextField { id: user; objectName: "serverUser"; width: parent.width; text: d.spec.user; placeholder: qsTr("Nazwa użytkownika (jeśli potrzebna)"); onAccepted: cn.accept(); Component.onCompleted: if (address.text !== "" && text === "") input.forceActiveFocus() }
            TextField { id: secret; objectName: "serverPassword"; width: parent.width; password: true; placeholder: qsTr("Hasło"); onAccepted: cn.accept(); Component.onCompleted: if (address.text !== "" && user.text !== "") input.forceActiveFocus() }
            Row {
                spacing: Style.s3
                Switch { id: keep; objectName: "serverKeep"; checked: true; onToggled: checked = !checked }
                Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Zapamiętaj hasło w portfelu") }
            }
            Label { width: parent.width; visible: text !== ""; text: cn.problem; color: Style.danger }
        }
    }
    Component {
        id: chooser
        Dialog {
            id: ch
            focus: true
            width: Math.min(460, d.width - 2 * Style.s4)
            title: qsTr("Otwórz za pomocą")
            property var suited: Apps.appsFor(d.spec.mime)
            property bool all: suited.length === 0
            property string query: ""
            property string chosen: suited.length ? suited[0].id : ""
            readonly property var list: (all ? Apps.allApps() : suited).filter(a => a.name.toLowerCase().indexOf(query.toLowerCase()) >= 0)
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "yes", label: qsTr("Otwórz"), kind: "accent", enabled: chosen !== "" }]
            function accept() {
                if (chosen === "") return
                var id = chosen, spec = d.spec, keep = always.checked
                d.close()
                if (keep && !Apps.setDefault(spec.mime, id)) win.notify("error", qsTr("Nie udało się zapisać domyślnego programu."))
                var e = Apps.openWith(spec.paths, id)
                if (e) win.notify("error", e)
            }
            onClicked: (id) => { if (id === "yes") accept(); else d.close() }
            onRejected: d.close()
            TextField { width: parent.width; visible: ch.all; placeholder: qsTr("Szukaj programu"); onTextChanged: ch.query = text; onAccepted: { if (ch.list.length) ch.chosen = ch.list[0].id; ch.accept() } }
            Rectangle {
                width: parent.width; height: Math.max(80, Math.min(260, d.height - 330))
                color: Style.surface; border.width: 1; border.color: Style.line
                ListView {
                    id: apps
                    anchors.fill: parent; anchors.margins: 1
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: ch.list
                    delegate: Rectangle {
                        id: ar
                        required property var modelData
                        width: apps.width; height: 40
                        color: ch.chosen === modelData.id ? Style.accentSoft : am.containsMouse ? Style.surfaceHover : "transparent"
                        Image { x: Style.s3; width: 24; height: 24; anchors.verticalCenter: parent.verticalCenter; sourceSize: Qt.size(48, 48); source: "image://icon/" + ar.modelData.icon + ",application-x-executable" }
                        Label { x: 48; width: parent.width - x - Style.s3; anchors.verticalCenter: parent.verticalCenter; text: ar.modelData.name; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                        MouseArea { id: am; anchors.fill: parent; hoverEnabled: true; onClicked: ch.chosen = ar.modelData.id; onDoubleClicked: { ch.chosen = ar.modelData.id; ch.accept() } }
                    }
                    ScrollBar { flickable: apps; parent: apps.parent }
                }
            }
            Button { visible: !ch.all; kind: "subtle"; text: qsTr("Pokaż wszystkie programy"); onClicked: ch.all = true }
            Item {
                width: parent.width; height: Style.controlHeight
                Label { anchors.verticalCenter: parent.verticalCenter; width: parent.width - always.width - Style.s3; text: qsTr("Zawsze otwieraj w nim pliki tego typu") }
                Switch { id: always; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: false; onToggled: checked = !checked }
            }
        }
    }
    Component {
        id: looks
        Dialog {
            id: lk
            focus: true
            width: Math.min(460, d.width - 2 * Style.s4)
            title: d.spec.paths.length === 1 ? qsTr("Wygląd katalogu") : qsTr("Wygląd %n katalogu", "", d.spec.paths.length)
            property string symbol: d.spec.now[0]
            property string tint: d.spec.now[1]
            readonly property int cell: 40
            buttons: [{ id: "no", label: qsTr("Anuluj") }, { id: "reset", label: qsTr("Domyślny"), enabled: symbol !== "" || tint !== "" }, { id: "yes", label: qsTr("Zapisz"), kind: "accent" }]
            function accept() {
                var e = FolderLook.set(d.spec.paths, symbol, tint)
                for (var f of [Folder, SecondFolder]) f.refresh()
                d.close()
                if (e) win.notify("error", e)
            }
            onClicked: (id) => { if (id === "yes") accept(); else if (id === "reset") { symbol = ""; tint = "" } else d.close() }
            onRejected: d.close()
            Keys.onReturnPressed: accept()
            Keys.onEnterPressed: accept()
            // pole wyboru: zaznaczone ma ramkę akcentu
            component Choice: Rectangle {
                id: c
                property bool chosen
                default property alias inside: box.data
                signal picked()
                width: lk.cell; height: lk.cell
                color: ca.containsMouse ? Style.controlHover : "transparent"
                border.width: chosen ? 2 : 0; border.color: Style.accentInk
                Item { id: box; anchors.centerIn: parent; width: 24; height: 24 }
                MouseArea { id: ca; anchors.fill: parent; hoverEnabled: true; onClicked: c.picked() }
            }
            FileIcon { anchors.horizontalCenter: parent.horizontalCenter; size: 96; name: "folder/" + (lk.symbol || (d.spec.paths.length === 1 ? Folder.symbolOf(d.spec.paths[0]) : "")) + "/" + lk.tint }
            Label { text: qsTr("Kolor"); secondary: true }
            Flow {
                width: parent.width
                Repeater {
                    model: [""].concat(FolderLook.colors)
                    Choice {
                        required property string modelData
                        objectName: "tint:" + modelData
                        chosen: lk.tint === modelData
                        onPicked: lk.tint = modelData
                        FileIcon { size: 24; name: "folder//" + modelData }
                    }
                }
            }
            Label { text: qsTr("Symbol"); secondary: true }
            Flow {
                width: parent.width
                Repeater {
                    model: [""].concat(FolderLook.symbols)
                    Choice {
                        required property string modelData
                        objectName: "symbol:" + modelData
                        chosen: lk.symbol === modelData
                        onPicked: lk.symbol = modelData
                        Icon { size: 24; name: modelData || "minus"; color: modelData ? Style.text : Style.faint }
                    }
                }
            }
        }
    }
    Component {
        id: props
        Dialog {
            focus: true
            width: Math.min(500, d.width - 2 * Style.s4)
            readonly property bool one: d.spec.paths.length === 1
            title: one ? d.spec.info.name || "/" : qsTr("%n element", "", d.spec.paths.length)
            buttons: [{ id: "no", label: qsTr("Zamknij"), kind: "accent" }]
            onClicked: d.close()
            onRejected: d.close()
            Keys.onReturnPressed: d.close()
            Repeater {
                model: {
                    var i = d.spec.info, r = [[qsTr("Rozmiar"), Shell.measured]]
                    if (one) r = [[qsTr("Typ"), i.type + (i.isDir ? "" : " (" + i.mime + ")")]].concat(r, [[qsTr("Położenie"), i.dir]], i.target ? [[qsTr("Wskazuje na"), i.target]] : [],
                                  [[qsTr("Zmieniony"), Shell.timeText(i.modified)]], i.mine ? [] : [[qsTr("Właściciel"), i.owner], [qsTr("Uprawnienia"), i.rights]])
                    else r.push([qsTr("Położenie"), win.folder.path])
                    return r
                }
                Item {
                    id: pr
                    required property var modelData
                    width: parent.width; height: Math.max(22, val.implicitHeight)
                    Label { width: 110; text: pr.modelData[0]; secondary: true }
                    Label { id: val; x: 118; width: parent.width - x; text: pr.modelData[1]; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
                }
            }
            // uprawnienia do zmiany – tylko we własnym pliku
            function change(e) { if (e) win.notify("error", e); d.spec = Object.assign({}, d.spec, { info: Shell.details(d.spec.paths[0]) }) }
            id: pd
            Repeater {
                model: pd.one && d.spec.info.mine ? [qsTr("Właściciel"), qsTr("Grupa"), qsTr("Inni")] : []
                Item {
                    id: ac
                    required property string modelData
                    required property int index
                    readonly property int bits: (d.spec.info.mode >> (6 - 3 * index)) & 7
                    width: parent.width; height: Style.controlHeight
                    Label { anchors.verticalCenter: parent.verticalCenter; text: ac.modelData; secondary: true }
                    Label { x: 118 + seg.width + Style.s3; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter; secondary: true; wrapMode: Text.NoWrap; elide: Text.ElideRight
                            text: d.spec.info.owner.split(" / ")[ac.index] || "" }
                    Segmented {
                        id: seg
                        x: 118
                        model: [{ id: 0, label: qsTr("Nic") }, { id: 1, label: qsTr("Odczyt") }, { id: 2, label: qsTr("Zapis") }]
                        current: ac.bits & 2 ? 2 : ac.bits & 4 ? 1 : 0
                        onSelected: (level) => pd.change(Shell.setAccess(d.spec.paths[0], ac.index, level))
                    }
                }
            }
            Item {
                visible: pd.one && !!d.spec.info.mine && !d.spec.info.isDir
                width: parent.width; height: Style.controlHeight
                Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Można uruchamiać jako program") }
                Switch { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: !!(d.spec.info.mode & 64)
                         onToggled: pd.change(Shell.setExecutable(d.spec.paths[0], !checked)) }
            }
        }
    }

    // ---------- zajęta nazwa ----------
    Dialog {
        id: clash
        visible: false
        anchors.centerIn: parent
        width: Math.min(520, d.width - 2 * Style.s4)
        readonly property var i: d.clashInfo
        title: i.bothFolders ? qsTr("Katalog o tej nazwie już istnieje") : qsTr("Taka nazwa już istnieje")
        text: qsTr("„%1” jest już w „%2”.").replace("%2", () => i.dir || "").replace("%1", () => i.name || "")
              + (i.bothFolders ? " " + qsTr("Połączenie doda do niego brakujące pliki; o zajęte nazwy zapytam osobno.") : "")
        buttons: (i.canReplace ? [{ id: FileOps.Replace, label: i.bothFolders ? qsTr("Połącz") : qsTr("Zastąp"), kind: i.bothFolders ? "accent" : "danger" }] : [])
                 .concat([{ id: FileOps.KeepBoth, label: qsTr("Zachowaj oba") }, { id: FileOps.Skip, label: qsTr("Pomiń") }, { id: FileOps.Cancel, label: qsTr("Przerwij"), kind: "subtle" }])
        onClicked: (id) => d.answer(id)
        onRejected: d.answer(FileOps.Cancel)
        Label { visible: !clash.i.bothFolders; width: parent.width; secondary: true
                text: visible && clash.i.name ? qsTr("Nowy: ") + Shell.sizeText(clash.i.sourceSize) + ", " + Shell.timeText(clash.i.sourceTime)
                      + "\n" + qsTr("Obecny: ") + Shell.sizeText(clash.i.targetSize) + ", " + Shell.timeText(clash.i.targetTime) : "" }
        Item {
            width: parent.width; height: Style.controlHeight
            Label { anchors.verticalCenter: parent.verticalCenter; text: clash.i.bothFolders ? qsTr("Tak samo z kolejnymi katalogami") : qsTr("Tak samo z kolejnymi plikami") }
            Switch { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: d.forAll; onToggled: d.forAll = !d.forAll }
        }
    }
}
