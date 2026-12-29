import QtQuick
import Katana

// Visualizador 3D sobre a conversa: girar, andar ou voar pelo modelo, trocar de versao e exportar
Rectangle {
    id: vw
    objectName: "viewer3d"
    property string path: ""
    property var models: []
    property bool exporting: false
    signal closed()
    signal picked(string path)
    color: Theme.bg
    Keys.onEscapePressed: vw.closed()

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }      // a conversa atras nao recebe nada

    View3D {
        id: view
        objectName: "view3d"
        anchors.fill: parent
        source: vw.path
        dark: Theme.dark
        focus: true
        Component.onCompleted: forceActiveFocus()
    }
    Text {
        objectName: "viewerMessage"
        anchors.centerIn: parent
        width: Math.min(parent.width - 60, 480)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: text.length > 0
        font.family: Theme.sans; font.pixelSize: 15; color: view.status === "error" ? Theme.err : Theme.mut
        text: !view.available ? "O visualizador 3D precisa do OpenGL da placa de vídeo, que não está disponível nesta janela."
            : view.status === "loading" ? "Abrindo o modelo..." : view.status === "error" ? view.error : ""
    }

    component Panel: Rectangle { radius: 12; color: Theme.card; border.color: Theme.bd; opacity: 0.96 }

    Panel {
        id: head
        x: 14; y: 14
        width: headCol.width + 28
        height: headCol.implicitHeight + 20
        Column {
            id: headCol
            x: 14; y: 10
            width: Math.min(320, Math.max(nameT.implicitWidth, infoT.implicitWidth))
            spacing: 2
            Text { id: nameT; width: parent.width; elide: Text.ElideMiddle; text: vw.path.split("/").pop(); font.family: Theme.sans; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.fg }
            Text { id: infoT; objectName: "viewerInfo"; width: parent.width; elide: Text.ElideRight; font.family: Theme.sans; font.pixelSize: 12; color: Theme.mut
                function m(v) { return v.toLocaleString(Qt.locale("pt_BR"), "f", v < 10 ? 2 : 1); }
                text: view.status !== "ready" ? " " : view.triangles.toLocaleString(Qt.locale("pt_BR"), "f", 0) + " triângulos · " + m(view.size.x) + " × " + m(view.size.z) + " × " + m(view.size.y) + " m" }
        }
    }

    Row {
        anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 14
        spacing: 8
        TextButton { objectName: "viewerExport"; text: "Exportar para FiveM"; checked: vw.exporting; onClicked: vw.exporting = !vw.exporting }
        TextButton { objectName: "viewerFolder"; text: "Abrir pasta"; onClicked: backend.openFolderOf(vw.path) }
        IconButton { objectName: "viewerClose"; glyph: "close"; tip: "Fechar (Esc)"; fillColor: Theme.hov; onClicked: vw.closed() }
    }
    Panel {
        visible: vw.exporting
        anchors.right: parent.right; anchors.rightMargin: 14
        y: 58
        width: Math.min(500, parent.width - 28)
        height: fx.implicitHeight + 28
        opacity: 1
        MouseArea { anchors.fill: parent }
        FivemExport { id: fx; x: 14; y: 14; width: parent.width - 28; path: vw.path }
    }

    Column {
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 28
        spacing: 8
        Flickable {      // versoes do mesmo modelo: perto, longe, colisao
            visible: vw.models.length > 1
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, versions.implicitWidth)
            height: 28
            contentWidth: versions.implicitWidth
            clip: true
            Row { id: versions; spacing: 6; Repeater {
                model: vw.models
                TextButton { required property var modelData; objectName: "viewerModel"; implicitHeight: 28; text: modelData.label; checked: modelData.path === vw.path; onClicked: { vw.picked(modelData.path); view.forceActiveFocus(); } }
            } }
        }
        Panel {
            anchors.horizontalCenter: parent.horizontalCenter
            width: bar.width + 16; height: bar.height + 16
            Row {
                id: bar
                x: 8; y: 8
                spacing: 6
                Repeater {
                    model: [["orbit", "Girar"], ["walk", "Andar"], ["fly", "Voar"]]
                    TextButton { required property var modelData; objectName: "viewerMode_" + modelData[0]; text: modelData[1]; checked: view.mode === modelData[0]; onClicked: { view.mode = modelData[0]; view.forceActiveFocus(); } }
                }
                TextButton { objectName: "viewerFrame"; text: "Voltar ao início"; onClicked: { view.frame(); view.forceActiveFocus(); } }
            }
        }
        Panel {
            anchors.horizontalCenter: parent.horizontalCenter
            width: hint.width + 20; height: hint.height + 12
            Text {
                id: hint
                x: 10; y: 6
                width: Math.min(vw.width - 60, implicitWidth)
                elide: Text.ElideRight
                font.family: Theme.sans; font.pixelSize: 12; color: Theme.fg
                text: view.mode === "orbit" ? "Arraste para girar · roda para aproximar · botão direito para mover"
                    : view.mode === "walk" ? "W A S D ou setas para andar · arraste para olhar · Shift corre · as portas deixam passar"
                    : "W A S D para voar · E sobe, Q desce · arraste para olhar · Shift acelera"
            }
        }
    }
}
