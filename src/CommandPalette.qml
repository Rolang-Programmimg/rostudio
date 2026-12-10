import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One searchable list for commands and quick-open files. It owns filtering
// and keyboard navigation; the window decides what an accepted item means.
Popup {
    id: root
    anchors.centerIn: Overlay.overlay
    width: 640
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property var items: []
    property string placeholderText: ""
    property var filtered: {
        const query = field.text.trim().toLowerCase();
        if (query.length === 0)
            return root.items;
        return root.items.filter(item => {
            const haystack = ((item.title || "") + " " + (item.subtitle || "")).toLowerCase();
            return haystack.indexOf(query) >= 0;
        }).slice(0, 200);
    }

    signal accepted(var item)

    function openWith(newItems, placeholder) {
        root.items = newItems;
        root.placeholderText = placeholder;
        field.text = "";
        root.open();
    }

    function acceptItem(item) {
        if (!item)
            return;
        root.close();
        root.accepted(item);
    }

    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }

    contentItem: ColumnLayout {
        spacing: 0
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        TextField {
            id: field
            objectName: "paletteField"
            Layout.fillWidth: true
            Layout.margins: 10
            placeholderText: root.placeholderText
            font.pixelSize: 15
            focus: true
            selectByMouse: true
            Material.roundedScale: theme.radius
            onTextChanged: list.currentIndex = root.filtered.length > 0 ? 0 : -1
            onAccepted: root.acceptItem(root.filtered[list.currentIndex])

            Keys.onDownPressed: {
                if (list.count > 0) {
                    list.incrementCurrentIndex();
                    list.positionViewAtIndex(list.currentIndex, ListView.Contain);
                }
                event.accepted = true;
            }
            Keys.onUpPressed: {
                if (list.count > 0) {
                    list.decrementCurrentIndex();
                    list.positionViewAtIndex(list.currentIndex, ListView.Contain);
                }
                event.accepted = true;
            }
            Keys.onEscapePressed: root.close()
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.colors.selection
            opacity: 0.7
        }

        ListView {
            id: list
            objectName: "paletteList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(322, contentHeight)
            clip: true
            spacing: 1
            model: root.filtered
            currentIndex: count > 0 ? 0 : -1

            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 46
                color: ListView.isCurrentItem ? theme.colors.selection : "transparent"

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Label {
                        width: parent.width
                        text: row.modelData.title || ""
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        color: theme.foreground
                    }
                    Label {
                        width: parent.width
                        visible: (row.modelData.subtitle || "").length > 0
                        text: row.modelData.subtitle || ""
                        elide: Text.ElideMiddle
                        font.pixelSize: 10
                        color: theme.colors.muted || theme.foreground
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        list.currentIndex = row.index;
                        root.acceptItem(row.modelData);
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            visible: root.filtered.length === 0
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: qsTr("No matches")
            color: theme.colors.muted || theme.foreground
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 10
            text: qsTr("↑↓ to navigate · Enter to open · Esc to close")
            font.pixelSize: 10
            color: theme.colors.muted || theme.foreground
        }
    }

    onOpened: {
        field.forceActiveFocus();
        field.selectAll();
        list.currentIndex = root.filtered.length > 0 ? 0 : -1;
    }
}
