import QtQuick
import Katana
import QtQuick.Controls

// Exportar um .glb para FiveM: tipo, nome no jogo, lugar (interior e mapa) e o resultado do motor
Column {
    id: fx
    property string path: ""
    property string kind: "prop"
    readonly property bool mine: backend.exportResult.glb === path
    spacing: 10
    onPathChanged: reset()
    Component.onCompleted: reset()
    function reset() { if (!path) return; kind = backend.fivemKind(path); nameF.text = backend.fivemName(path); }
    function go() { backend.exportFivem(path, kind, nameF.text.trim(), placeF.text); }

    component Field: TextField {
        height: 34
        font.family: Theme.sans
        font.pixelSize: 13
        color: Theme.fg
        placeholderTextColor: Theme.mut
        selectByMouse: true
        background: Rectangle { radius: 9; color: Theme.bg; border.color: parent.activeFocus ? Theme.foc : Theme.bd }
        onAccepted: fx.go()
    }

    Flow {
        width: parent.width
        spacing: 6
        Repeater {
            model: [["vehicle", "Veículo"], ["prop", "Objeto"], ["interior", "Construção com interior"], ["map", "Cidade ou terreno"], ["ped", "Pessoa"], ["clothes", "Roupa"]]
            TextButton {
                required property var modelData
                objectName: "fivemKind_" + modelData[0]
                text: modelData[1]
                checked: fx.kind === modelData[0]
                onClicked: fx.kind = modelData[0]
            }
        }
    }
    Flow {
        width: parent.width
        spacing: 6
        Field { id: nameF; objectName: "fivemName"; width: 190; maximumLength: 20; placeholderText: "nome no jogo"; Accessible.name: "Nome no jogo" }
        Field { id: placeF; objectName: "fivemPlace"; visible: fx.kind === "interior" || fx.kind === "map"; width: 270; placeholderText: fx.kind === "map" ? "lugar: x,y,z (vazio: no mar)" : "lugar: x,y,z,direção"; Accessible.name: "Lugar no mapa" }
        TextButton { objectName: "fivemGo"; primary: true; enabled: !backend.exportBusy; text: backend.exportBusy ? "Exportando..." : "Exportar"; onClicked: fx.go() }
        TextButton { objectName: "fivemFolder"; visible: fx.mine && backend.exportResult.ok === true; text: "Abrir pasta do recurso"; onClicked: backend.openPath(backend.exportResult.folder) }
    }
    Text {
        objectName: "fivemStatus"
        visible: fx.mine
        width: parent.width
        wrapMode: Text.Wrap
        font.family: Theme.sans
        font.pixelSize: 13
        color: backend.exportResult.ok ? Theme.fg : Theme.err
        text: !fx.mine ? "" : backend.exportResult.ok ? "Recurso pronto em " + backend.exportResult.folder 
              : (/^written: /m.test(backend.exportResult.text) ? "Os arquivos foram gravados, mas o motor achou defeitos:" : "Não deu para exportar:")
                + (backend.exportResult.text.match(/^DEFECT: .*$/gm) || []).map((l) => "\n• " + l.slice(8)).join("")
    }
    Rectangle {      // o que o motor conferiu, como ele disse
        visible: fx.mine
        width: parent.width
        height: Math.min(150, log.implicitHeight + 16)
        radius: 9
        color: Theme.code
        Flickable {
            anchors.fill: parent
            anchors.margins: 8
            contentHeight: log.implicitHeight
            contentY: Math.max(0, contentHeight - height)
            clip: true
            ScrollBar.vertical: ScrollBar { }
            TextEdit { id: log; objectName: "fivemLog"; width: parent.width - 10; readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap
                font.family: Theme.mono; font.pixelSize: 11; color: Theme.mut; text: fx.mine ? backend.exportResult.text : "" }
        }
    }
}
