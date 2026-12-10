/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kernora.m3

Item {
    id: root

    property ModelInterface modelInterface
    property real maximumHeight: 236
    property real textX: 56

    readonly property var source: modelInterface ? modelInterface.androidData : null
    readonly property bool groupConversation: !!source && !!source.groupConversation
    readonly property string title: modelInterface ? (modelInterface.summary || "") : ""
    readonly property var groups: {
        const list = [];
        if (!source) {
            return list;
        }
        const own = source.selfName || "";
        const items = [];
        (source.messages || []).forEach(message => items.push({ text: message.text || "", sender: message.sender || {} }));
        (source.pending || []).forEach(text => items.push({ text: text, sender: {} }));
        items.forEach(item => {
            const self = !item.sender.name;
            const key = self ? "" : (item.sender.key || item.sender.name);
            let group = list.length > 0 ? list[list.length - 1] : null;
            if (!group || group.key !== key) {
                group = {
                    key: key,
                    self: self,
                    name: self ? own : item.sender.name,
                    icon: self ? "" : root.modelInterface.androidImage(item.sender.icon || ""),
                    texts: [],
                    sending: false
                };
                list.push(group);
            }
            group.texts.push(item.text);
        });
        if (source.spinner && list.length > 0 && list[list.length - 1].self) {
            list[list.length - 1].sending = true;
        }
        list.forEach((group, index) => {
            group.showName = root.groupConversation || group.self || group.name !== root.title;
            group.showAvatar = root.groupConversation && !group.self;
        });
        return list;
    }
    readonly property bool leadHidden: groups.length > 0 && !groups[0].showName

    implicitHeight: Math.min(column.implicitHeight, maximumHeight)
    clip: column.implicitHeight > maximumHeight

    Column {
        id: column
        width: root.width
        y: Math.min(0, root.height - implicitHeight)
        spacing: 14

        Repeater {
            model: root.groups

            Item {
                id: group

                required property var modelData

                width: column.width
                height: Math.max(modelData.showAvatar ? 40 : 0, lines.implicitHeight)

                ConversationIcon {
                    width: 40
                    height: 40
                    visible: group.modelData.showAvatar
                    badged: false
                    modelInterface: root.modelInterface
                    personName: group.modelData.name || "?"
                    personIcon: group.modelData.icon
                }

                Column {
                    id: lines
                    x: root.textX
                    width: group.width - root.textX - (group.modelData.sending ? 36 : 0)
                    spacing: 2

                    MText {
                        width: parent.width
                        visible: group.modelData.showName
                        role: "bodyMedium"
                        font.weight: Font.Medium
                        color: M3.surfaceContent
                        maximumLineCount: 1
                        elide: Text.ElideRight
                        text: group.modelData.name
                    }

                    Repeater {
                        model: group.modelData.texts

                        MText {
                            required property string modelData

                            width: lines.width
                            role: "bodyMedium"
                            color: M3.surfaceVariantContent
                            wrapMode: Text.Wrap
                            maximumLineCount: 4
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: modelData
                        }
                    }
                }

                MCircularProgress {
                    anchors.right: parent.right
                    y: 0
                    width: 20
                    height: 20
                    wavy: false
                    visible: group.modelData.sending
                    running: visible
                }
            }
        }
    }
}
