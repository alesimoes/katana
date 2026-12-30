import QtQuick
import Katana
import QtQuick.Controls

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

    // movimentos do arquivo
    readonly property bool moves: view.clips.length > 0
    property bool listOpen: width > 760
    property var shut: ({})            // grupos fechados na lista
    property string query: ""
    function plain(s) { return s.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, ""); }
    readonly property var found: {     // posicoes em view.clips que passam na busca
        const q = plain(query).split(/\s+/).filter(w => w.length > 0), out = [];
        for (let i = 0; i < view.clips.length; i++) {
            const c = view.clips[i], t = plain(c.number + " " + c.name + " " + c.family + " " + c.say + " " + c.weapon);
            if (q.every(w => t.includes(w))) out.push(i);
        }
        return out;
    }
    readonly property var rows: {
        const out = [];
        let head = null;
        for (const i of found) {
            const f = view.clips[i].family;
            if (!head || head.family !== f) { head = { family: f, clip: -1, count: 0 }; out.push(head); }
            head.count++;
            if (query.length > 0 || !shut[f]) out.push({ family: f, clip: i, count: 0 });
        }
        return out;
    }
    function go(step) {
        if (found.length === 0) return;
        const at = found.indexOf(view.clip);
        pick(found[at < 0 ? 0 : (at + step + found.length) % found.length]);
    }
    function pick(i) {
        const f = view.clips[i].family;
        if (shut[f]) { const s = Object.assign({}, shut); delete s[f]; shut = s; }
        view.clip = i;
        const r = rows.findIndex(x => x.clip === i);
        if (r >= 0) list.positionViewAtIndex(r, ListView.Contain);
    }
    function secs(t) { return t.toLocaleString(Qt.locale("pt_BR"), "f", 2); }
    Keys.onPressed: (e) => {
        if (!vw.moves || view.mode !== "orbit") return;
        if (e.key === Qt.Key_Right || e.key === Qt.Key_Down) vw.go(1);
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_Up) vw.go(-1);
        else if (e.key === Qt.Key_Space) { if (!e.isAutoRepeat) view.playing = !view.playing; }
        else return;
        e.accepted = true;
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }      // a conversa atras nao recebe nada

    View3D {
        id: view
        objectName: "view3d"
        anchors.fill: parent
        source: vw.path
        dark: Theme.dark
        focus: true
        freeArea: {
            if (!vw.moves) return Qt.rect(0, 0, 0, 0);
            const x = side.visible ? side.x + side.width : 0, y = 56;
            return Qt.rect(x, y, width - x, bottomBar.y - y);
        }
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

    Panel {      // lista de movimentos
        id: side
        objectName: "movePanel"
        visible: vw.moves && vw.listOpen
        anchors.top: head.bottom; anchors.topMargin: 8
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        x: 14
        width: 270
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }
        TextField {
            id: search
            objectName: "moveSearch"
            x: 10; y: 10
            width: parent.width - 20; height: 32
            leftPadding: 10; rightPadding: 10
            placeholderText: "Buscar movimento"
            placeholderTextColor: Theme.mut
            font.family: Theme.sans; font.pixelSize: 13
            color: Theme.fg; selectionColor: Theme.ac; selectedTextColor: Theme.acfg
            selectByMouse: true
            Accessible.name: placeholderText
            onTextChanged: { vw.query = text.trim(); list.positionViewAtBeginning(); }
            background: Rectangle { radius: 8; color: Theme.bg; border.color: search.activeFocus ? Theme.foc : Theme.bd }
            Keys.onDownPressed: vw.go(1)
            Keys.onUpPressed: vw.go(-1)
            Keys.onReturnPressed: { if (vw.found.length > 0 && vw.found.indexOf(view.clip) < 0) vw.go(1); view.forceActiveFocus(); }
            Keys.onEscapePressed: { if (text.length > 0) text = ""; view.forceActiveFocus(); }
        }
        ListView {
            id: list
            objectName: "moveList"
            anchors.top: search.bottom; anchors.topMargin: 6
            anchors.bottom: parent.bottom; anchors.bottomMargin: 8
            x: 6; width: parent.width - 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: vw.rows
            ScrollBar.vertical: ScrollBar { }
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool isHead: modelData.clip < 0
                readonly property var info: isHead ? null : view.clips[modelData.clip]
                readonly property bool on: !isHead && modelData.clip === view.clip
                objectName: isHead ? "moveFamily" : "moveItem"
                width: ListView.view.width - 8
                height: isHead ? 30 : 28
                radius: 7
                color: on ? Theme.ac : hover.hovered ? Theme.hov : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: left.text
                Text {
                    id: left
                    anchors.verticalCenter: parent.verticalCenter
                    x: row.isHead ? 6 : 18
                    width: parent.width - x - right.width - 14
                    elide: Text.ElideRight
                    text: row.isHead ? (vw.shut[row.modelData.family] && vw.query.length === 0 ? "+ " : "- ") + row.modelData.family : row.info ? row.info.number + "  " + row.info.name : ""
                    font.family: Theme.sans; font.pixelSize: 13; font.weight: row.isHead ? Font.DemiBold : Font.Normal
                    color: row.on ? Theme.acfg : Theme.fg
                }
                Text {
                    id: right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right; anchors.rightMargin: 8
                    text: row.isHead ? row.modelData.count : row.info ? vw.secs(row.info.time) + " s" : ""
                    font.family: Theme.sans; font.pixelSize: 11
                    color: row.on ? Theme.acfg : Theme.mut
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: {
                    if (!row.isHead) vw.pick(row.modelData.clip);
                    else { const s = Object.assign({}, vw.shut), y = list.contentY; if (s[row.modelData.family]) delete s[row.modelData.family]; else s[row.modelData.family] = true; vw.shut = s; list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height)); }
                    view.forceActiveFocus();
                } }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: vw.found.length === 0
            text: "Nenhum movimento com esse nome"
            font.family: Theme.sans; font.pixelSize: 12; color: Theme.mut
        }
    }

    Row {
        anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 14
        spacing: 8
        TextButton { objectName: "viewerMoves"; visible: vw.moves; text: "Movimentos (" + view.clips.length + ")"; checked: vw.listOpen; onClicked: { vw.listOpen = !vw.listOpen; view.forceActiveFocus(); } }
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
        id: bottomBar
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        x: side.visible ? side.x + side.width + 14 : 14
        width: parent.width - x - 14
        spacing: 8
        Panel {      // tocar, pausar, tempo e velocidade
            objectName: "movePlayer"
            visible: vw.moves
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, 660); height: player.implicitHeight + 16
            MouseArea { anchors.fill: parent }
            Column {
                id: player
                x: 10; y: 8
                width: parent.width - 20
                spacing: 4
                readonly property var info: view.clip >= 0 && view.clip < view.clips.length ? view.clips[view.clip] : null
                Row {
                    width: parent.width
                    spacing: 10
                    Text { id: moveName; objectName: "moveName"; text: player.info ? player.info.number + "  " + player.info.name : ""; font.family: Theme.sans; font.pixelSize: 13; font.weight: Font.DemiBold; color: Theme.fg }
                    Text {
                        objectName: "moveInfo"
                        width: parent.width - moveName.width - 10
                        elide: Text.ElideRight
                        anchors.baseline: moveName.baseline
                        text: [player.info ? player.info.say : "", view.weapon.length > 0 ? "arma: " + view.weapon : ""].filter(s => s.length > 0).join(" · ")
                        font.family: Theme.sans; font.pixelSize: 12; color: Theme.mut
                    }
                }
                Row {
                    width: parent.width
                    spacing: 4
                    IconButton { id: b1; objectName: "movePrev"; glyph: "left"; tip: "Movimento anterior (seta para a esquerda)"; onClicked: { vw.go(-1); view.forceActiveFocus(); } }
                    IconButton { id: b2; objectName: "movePlay"; glyph: view.playing ? "pause" : "play"; tip: view.playing ? "Pausar (espaço)" : "Tocar (espaço)"; onClicked: { view.playing = !view.playing; view.forceActiveFocus(); } }
                    IconButton { id: b3; objectName: "moveNext"; glyph: "right"; tip: "Próximo movimento (seta para a direita)"; onClicked: { vw.go(1); view.forceActiveFocus(); } }
                    Slider {
                        id: bar3
                        objectName: "moveTime"
                        property bool resume: false
                        width: parent.width - 3 * 38 - clock.width - rates.width - 8
                        height: 34
                        from: 0; to: Math.max(0.001, view.duration)
                        value: view.time
                        focusPolicy: Qt.NoFocus
                        Accessible.name: "Tempo do movimento"
                        onMoved: view.time = value
                        onPressedChanged: {      // arrastar para no ponto; ao soltar continua como estava
                            if (pressed) { resume = view.playing; view.playing = false; }
                            else { view.time = value; view.playing = resume; value = Qt.binding(() => view.time); view.forceActiveFocus(); }
                        }
                        background: Rectangle {
                            x: bar3.leftPadding; y: bar3.height / 2 - 2
                            width: bar3.availableWidth; height: 4; radius: 2; color: Theme.bd
                            Rectangle { width: bar3.visualPosition * parent.width; height: 4; radius: 2; color: Theme.ac }
                        }
                        handle: Rectangle { x: bar3.leftPadding + bar3.visualPosition * (bar3.availableWidth - width); y: bar3.height / 2 - 7; width: 14; height: 14; radius: 7; color: Theme.ac }
                    }
                    Text { id: clock; objectName: "moveClock"; width: 92; height: 34; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: vw.secs(view.time) + " / " + vw.secs(view.duration); font.family: Theme.sans; font.pixelSize: 12; color: Theme.mut }
                    Row {
                        id: rates
                        spacing: 4
                        Repeater {
                            model: [0.25, 0.5, 1, 2]
                            TextButton { required property var modelData; objectName: "moveSpeed_" + modelData; implicitWidth: 46; leftPadding: 0; rightPadding: 0; text: String(modelData).replace(".", ",") + "x"; checked: Math.abs(view.speed - modelData) < 0.001; onClicked: { view.speed = modelData; view.forceActiveFocus(); } }
                        }
                    }
                }
            }
        }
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
                width: Math.min(bottomBar.width - 20, implicitWidth)
                elide: Text.ElideRight
                font.family: Theme.sans; font.pixelSize: 12; color: Theme.fg
                text: view.mode === "orbit" && vw.moves ? "Setas: outro movimento · espaço: pausa · arraste: girar · roda: zoom"
                    : view.mode === "orbit" ? "Arraste para girar · roda para aproximar · botão direito para mover"
                    : view.mode === "walk" ? "W A S D ou setas para andar · arraste para olhar · Shift corre · as portas deixam passar"
                    : "W A S D para voar · E sobe, Q desce · arraste para olhar · Shift acelera"
            }
        }
    }
}
