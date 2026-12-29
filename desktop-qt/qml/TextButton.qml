import QtQuick
import Katana
import QtQuick.Controls

// Botao de texto; primary = acao principal (fundo na cor de destaque), checked = opcao escolhida
AbstractButton {
    id: b
    property bool primary: false
    implicitHeight: 34
    implicitWidth: t.implicitWidth + 28
    hoverEnabled: true
    opacity: enabled ? 1 : 0.5
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    background: Rectangle {
        radius: 9
        readonly property bool on: b.primary || b.checked
        color: on ? Theme.ac : b.hovered ? Theme.bd : Theme.hov
        border.width: b.visualFocus ? 2 : 1
        border.color: b.visualFocus ? Theme.foc : on ? Theme.ac : Theme.bd
    }
    contentItem: Text {
        id: t
        text: b.text
        font.family: Theme.sans
        font.pixelSize: 13
        color: b.primary || b.checked ? Theme.acfg : Theme.fg
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
