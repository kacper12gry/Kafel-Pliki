import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelZdjecia.Core

// Zdjęcie: dopasowane do okna albo powiększone (kółko, dwa palce, przeciąganie). Najpierw wersja w rozmiarze okna,
// a pełna wczytuje się dopiero przy powiększeniu.
Item {
    id: stage
    objectName: "stage"
    property int turns: 0                          // obrót na ekranie, ćwierćobroty w prawo
    property real zoom: 0                          // 0 = dopasowane; inaczej punkty ekranu na piksel zdjęcia
    signal swiped(int by)
    signal doubleTapped()

    readonly property real dpr: Screen.devicePixelRatio
    readonly property bool known: Photos.info.path === Photos.path && Photos.info.width > 0
    readonly property bool animated: known && Photos.info.animated === true
    readonly property real rawW: known ? Photos.info.width : image.implicitWidth
    readonly property real rawH: known ? Photos.info.height : image.implicitHeight
    readonly property bool side: turns % 2 !== 0
    readonly property real picW: side ? rawH : rawW
    readonly property real picH: side ? rawW : rawH
    readonly property real fit: picW > 0 && picH > 0 ? Math.min(width / picW, height / picH, 1 / dpr) : 1
    readonly property real scale_: zoom > 0 ? zoom : fit
    readonly property real most: Math.max(8 / dpr, fit)
    readonly property int percent: Math.round(scale_ * dpr * 100)
    readonly property bool zoomed: zoom > 0 && (view.contentWidth > width + 1 || view.contentHeight > height + 1)
    readonly property bool failed: image.status === Image.Error
    readonly property bool ready: image.status === Image.Ready
    readonly property bool sharp: full.status === Image.Ready && full.wanted

    function reset() { zoom = 0; view.returnToBounds() }
    // punkt pod kursorem zostaje na miejscu
    function zoomTo(value, x, y) {
        if (!(rawW > 0)) return
        const to = Math.min(most, value)
        const fx = (view.contentX + x - pic.x) / Math.max(1, pic.width), fy = (view.contentY + y - pic.y) / Math.max(1, pic.height)
        zoom = to <= fit * 1.001 ? 0 : to
        view.contentX = Math.max(0, Math.min(view.contentWidth - width, pic.x + fx * pic.width - x))
        view.contentY = Math.max(0, Math.min(view.contentHeight - height, pic.y + fy * pic.height - y))
    }
    function zoomBy(factor) { zoomTo(scale_ * factor, width / 2, height / 2) }
    function actual() { zoomTo(1 / dpr, width / 2, height / 2) }
    function pan(dx, dy) {
        view.contentX = Math.max(0, Math.min(view.contentWidth - width, view.contentX + dx))
        view.contentY = Math.max(0, Math.min(view.contentHeight - height, view.contentY + dy))
    }

    // okno zmieniane myszą nie wczytuje zdjęcia od nowa przy każdym pikselu
    property size box: Qt.size(0, 0)
    function measure() { const s = Math.ceil(Math.max(width, height) * dpr / 256) * 256; if (s > 0) box = Qt.size(s, s) }
    onWidthChanged: later.restart()
    onHeightChanged: later.restart()
    Component.onCompleted: measure()
    Timer { id: later; interval: 200; onTriggered: stage.measure() }

    Flickable {
        id: view
        anchors.fill: parent
        clip: true
        interactive: stage.zoomed
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: Math.max(width, stage.picW * stage.scale_)
        contentHeight: Math.max(height, stage.picH * stage.scale_)
        Item {
            id: pic
            width: stage.picW * stage.scale_; height: stage.picH * stage.scale_
            x: (view.contentWidth - width) / 2; y: (view.contentHeight - height) / 2
            Item {
                anchors.centerIn: parent
                width: stage.rawW * stage.scale_; height: stage.rawH * stage.scale_
                rotation: stage.turns * 90
                Image {
                    id: image
                    objectName: "photo"
                    anchors.fill: parent
                    visible: !stage.animated && !stage.sharp
                    source: stage.box.width > 0 ? Photos.source : ""
                    sourceSize: stage.box
                    mipmap: true
                }
                Image {
                    id: full
                    readonly property bool wanted: !stage.animated && stage.ready && stage.known && stage.zoom > 0
                                                   && Math.max(stage.rawW, stage.rawH) * Math.min(1, stage.scale_ * stage.dpr) > stage.box.width * 1.05
                    anchors.fill: parent
                    visible: stage.sharp
                    source: wanted ? Photos.source : ""
                    sourceSize: Qt.size(8192, 8192)
                    cache: false
                    smooth: stage.scale_ * stage.dpr < 4
                    mipmap: true
                }
                AnimatedImage {
                    anchors.fill: parent
                    visible: stage.animated
                    source: stage.animated ? "file://" + Photos.path.split("/").map(encodeURIComponent).join("/") : ""
                }
            }
        }
    }
    // sąsiednie zdjęcia czekają w pamięci: strzałka pokazuje je od razu
    Repeater {
        model: [1, -1]
        Image {
            required property int modelData
            visible: false
            sourceSize: stage.box
            source: stage.ready && !Photos.remote ? Photos.sourceAt(Photos.index + modelData) : ""
        }
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: (e) => stage.zoomTo(stage.scale_ * Math.pow(1.0015, e.angleDelta.y), e.x, e.y)
    }
    PinchHandler {
        target: null
        property real from: 1
        onActiveChanged: if (active) from = stage.scale_
        onActiveScaleChanged: if (active) stage.zoomTo(from * activeScale, centroid.position.x, centroid.position.y)
    }
    DragHandler {
        target: null
        enabled: !stage.zoomed
        acceptedDevices: PointerDevice.TouchScreen
        yAxis.enabled: false
        property real way: 0
        onActiveTranslationChanged: if (active) way = activeTranslation.x
        onActiveChanged: { if (!active && Math.abs(way) > 60) stage.swiped(way < 0 ? 1 : -1); way = 0 }
    }
    TapHandler { onDoubleTapped: stage.doubleTapped() }
}
