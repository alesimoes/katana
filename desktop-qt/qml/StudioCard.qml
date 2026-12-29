import QtQuick
import Katana

// Cartao do que uma ferramenta do estudio fez: imagens, miniatura do modelo 3D e os botoes
Rectangle {
    id: card
    objectName: "studioCard"
    property string paths: ""
    property string tool: ""
    property var set: backend.studioSet(paths)
    property int shown: 0
    property bool exporting: false
    readonly property var pictures: set.pictures
    readonly property bool hasModel: set.main.length > 0
    // sem imagem da ferramenta, a miniatura do .glb e desenhada uma vez e guardada
    readonly property string thumb: hasModel && pictures.length === 0 ? backend.thumbPath(set.main) : ""
    property bool thumbReady: thumb.length > 0 && backend.exists(thumb)
    signal openModel(string path, var models)

    height: col.implicitHeight + 24
    radius: 14
    color: Theme.card
    border.color: Theme.bd

    Column {
        id: col
        x: 14; y: 12
        width: parent.width - 28
        spacing: 8
        Text {
            objectName: "studioTitle"
            width: parent.width
            elide: Text.ElideRight
            font.family: Theme.sans; font.pixelSize: 13; font.weight: Font.DemiBold
            color: Theme.fg
            text: card.set.title || "Arquivos do estúdio"
        }
        Image {
            id: pic
            objectName: "studioPicture"
            visible: source != ""
            width: parent.width
            height: status === Image.Ready ? Math.min(460, width * implicitHeight / implicitWidth) : 0
            fillMode: Image.PreserveAspectFit
            sourceSize.width: 1400
            asynchronous: true
            source: card.pictures.length > 0 ? backend.fileUrl(card.pictures[Math.min(card.shown, card.pictures.length - 1)])
                  : card.thumbReady ? backend.fileUrl(card.thumb) : ""
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: card.pictures.length > 0 ? backend.openPath(card.pictures[card.shown]) : card.openModel(card.set.main, card.set.models)
            }
        }
        Loader {      // desenha a miniatura e sai: nada fica na placa
            active: card.thumb.length > 0 && !card.thumbReady
            visible: active
            width: parent.width
            height: active ? width * 9 / 16 : 0
            sourceComponent: Rectangle {
                radius: 9
                color: Theme.code
                clip: true
                View3D {
                    id: mini
                    anchors.fill: parent
                    thumb: true
                    dark: Theme.dark
                    source: card.set.main
                    onDrawnChanged: if (drawn) mini.grabToImage((r) => { if (r.saveToFile(card.thumb)) card.thumbReady = true; }, Qt.size(1280, 720))
                }
                Text {
                    anchors.centerIn: parent
                    visible: !mini.available || mini.status !== "ready"
                    font.family: Theme.sans; font.pixelSize: 13; color: Theme.mut
                    text: !mini.available ? "Modelo 3D pronto" : mini.status === "error" ? mini.error : "Preparando a prévia..."
                }
            }
        }
        Flow {      // mais de uma imagem: escolher qual aparece grande
            visible: card.pictures.length > 1
            width: parent.width
            spacing: 6
            Repeater {
                model: card.pictures.length > 1 ? card.pictures : []
                Rectangle {
                    required property string modelData
                    required property int index
                    objectName: "studioThumb"
                    width: 84; height: 56; radius: 7
                    color: Theme.code
                    border.width: card.shown === index ? 2 : 1
                    border.color: card.shown === index ? Theme.ac : Theme.bd
                    Image { anchors.fill: parent; anchors.margins: 3; asynchronous: true; fillMode: Image.PreserveAspectFit; sourceSize: Qt.size(168, 112); source: backend.fileUrl(modelData) }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: card.shown = index }
                }
            }
        }
        Text { font.family: Theme.sans; color: Theme.mut; font.pixelSize: 11; width: parent.width; elide: Text.ElideMiddle
            text: card.set.main || (card.pictures.length > 0 ? card.pictures[card.shown] : "Os arquivos não existem mais.") }
        Flow {
            width: parent.width
            spacing: 8
            TextButton { objectName: "studioView3d"; visible: card.hasModel; primary: true; text: "Ver em 3D"; onClicked: card.openModel(card.set.main, card.set.models) }
            TextButton { objectName: "studioExport"; visible: card.hasModel; checked: card.exporting; text: "Exportar para FiveM"; onClicked: card.exporting = !card.exporting }
            TextButton { objectName: "studioFolder"; visible: card.set.folder.length > 0; text: "Abrir pasta"; onClicked: backend.openPath(card.set.folder) }
        }
        Loader {
            active: card.exporting
            visible: active
            width: parent.width
            sourceComponent: FivemExport { path: card.set.main }
        }
    }
}
