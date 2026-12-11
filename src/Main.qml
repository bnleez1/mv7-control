import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 860
    height: 720
    minimumWidth: 620
    minimumHeight: 490
    visible: true
    title: qsTr("MV7 Control")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property color panelColor: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.042))
    readonly property color lineColor: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.16))
    readonly property color dimColor: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.72))
    readonly property int textSize: theme.textSize
    readonly property bool rightToLeft: translator.rightToLeft
    font.pixelSize: win.textSize + 2
    readonly property bool hasMute: has("micMute")
    readonly property bool muted: hasMute && current("micMute") === 1

    function current(key: string): var { return backend.values[key] }
    function has(key: string): bool { return current(key) !== undefined }
    function canEdit(key: string): bool { return backend.connected && !backend.busy && has(key) }
    function levelText(value: real): string {
        const language = translator.language
        return qsTr("%1 dB").arg(Number(value).toLocaleString(Qt.locale(language), "f", 0))
    }
    function mixText(value: real): string {
        const language = translator.language
        return qsTr("%1%").arg(Number(Math.round(100 * value / 26)).toLocaleString(Qt.locale(language), "f", 0))
    }
    function toggleMute() {
        if (canEdit("micMute"))
            backend.setValue("micMute", muted ? 0 : 1)
    }

    Shortcut { sequence: "M"; enabled: !help.opened && win.canEdit("micMute"); onActivated: win.toggleMute() }
    Shortcut { sequence: "Space"; enabled: !help.opened && content.activeFocus && win.canEdit("micMute"); onActivated: win.toggleMute() }
    Shortcut { sequence: "R"; enabled: !help.opened && !backend.busy; onActivated: backend.refresh() }
    Shortcut { sequence: "I"; enabled: !help.opened && win.hasMute && !backend.busy; onActivated: backend.identify() }
    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !help.opened; onActivated: win.close() }

    component Panel: Frame {
        Layout.fillWidth: true
        Layout.fillHeight: true
        padding: 20
        background: Rectangle {
            color: win.panelColor
            radius: theme.radius
            border.color: win.lineColor
        }
    }

    component SectionTitle: Label {
        Layout.fillWidth: true
        font.pixelSize: win.textSize + 5
        font.weight: Font.DemiBold
        wrapMode: Text.WordWrap
    }

    component Level: ColumnLayout {
        id: level
        required property string settingKey
        required property string caption
        required property int low
        required property int high
        property bool blend: false
        readonly property var hardwareValue: win.current(settingKey)
        readonly property bool hasValue: hardwareValue !== undefined && hardwareValue >= low
        Layout.fillWidth: true
        spacing: 3

        RowLayout {
            Label {
                text: level.caption
                Layout.fillWidth: true
                font.pixelSize: win.textSize + 2
                wrapMode: Text.WordWrap
            }
            Label {
                text: !level.hasValue ? "—" : (level.blend ? win.mixText(fader.value) : win.levelText(fader.value))
                color: level.hasValue ? theme.accent : win.dimColor
                font.pixelSize: win.textSize + 2
                font.weight: Font.DemiBold
            }
        }
        Slider {
            id: fader
            objectName: level.settingKey
            Layout.fillWidth: true
            Layout.preferredHeight: 43
            from: level.low
            to: level.high
            stepSize: 1
            snapMode: Slider.SnapOnRelease
            value: level.hasValue ? level.hardwareValue : (level.blend ? 13 : from)
            enabled: win.canEdit(level.settingKey)
            Accessible.name: level.caption
            function commit() {
                if (enabled && value !== level.hardwareValue)
                    backend.setValue(level.settingKey, value)
            }
            onMoved: if (!pressed) commit()
            onPressedChanged: if (!pressed) commit()
        }
        RowLayout {
            visible: level.blend
            Layout.fillWidth: true
            Label { text: qsTr("Microphone"); color: win.dimColor; font.pixelSize: win.textSize }
            Item { Layout.fillWidth: true }
            Label { text: qsTr("Computer"); color: win.dimColor; font.pixelSize: win.textSize }
        }
    }

    component Selection: ColumnLayout {
        id: selection
        required property string caption
        required property string settingKey
        required property list<string> choices
        Layout.fillWidth: true
        spacing: 0
        Label { text: selection.caption; font.pixelSize: win.textSize + 2 }
        ComboBox {
            Layout.fillWidth: true
            objectName: selection.settingKey
            Layout.preferredHeight: 47
            model: selection.choices
            enabled: win.canEdit(selection.settingKey)
            currentIndex: win.has(selection.settingKey) ? win.current(selection.settingKey) : -1
            displayText: currentIndex >= 0 ? currentText : (enabled ? qsTr("Custom") : "—")
            onActivated: index => backend.setValue(selection.settingKey, index)
            Accessible.name: selection.caption
            Material.roundedScale: theme.radius
        }
    }

    component SettingSwitch: Switch {
        required property string settingKey
        Layout.fillWidth: true
        objectName: settingKey
        Layout.minimumHeight: 42
        enabled: win.canEdit(settingKey)
        checked: win.current(settingKey) === 1
        onToggled: backend.setValue(settingKey, checked ? 1 : 0)
        font.pixelSize: win.textSize + 2
    }

    Item {
        id: content
        focus: true
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 15

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    Label {
                        text: "Shure MV7"
                        font.pixelSize: win.textSize + 22
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.preferredWidth: 7
                            Layout.preferredHeight: 7
                            radius: width / 2
                            color: win.hasMute ? theme.accent : win.dimColor
                        }
                        Label {
                            objectName: "connectionStatus"
                            Layout.fillWidth: true
                            text: backend.status
                            color: win.dimColor
                            font.pixelSize: win.textSize + 2
                            wrapMode: Text.WordWrap
                        }
                    }
                }
                Button {
                    text: qsTr("Identify")
                    enabled: win.hasMute && !backend.busy
                    onClicked: backend.identify()
                    Material.roundedScale: theme.radius
                }
                Button {
                    text: qsTr("Refresh")
                    enabled: !backend.busy
                    onClicked: backend.refresh()
                    Material.roundedScale: theme.radius
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    width: parent.width
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Panel {
                            Layout.preferredWidth: 1
                            contentItem: ColumnLayout {
                                spacing: 12
                                SectionTitle { text: qsTr("Microphone") }
                                Button {
                                    id: muteButton
                                    objectName: "muteButton"
                                    Layout.fillWidth: true
                                    enabled: win.canEdit("micMute")
                                    text: !win.hasMute ? qsTr("Mic mute") : (win.muted ? qsTr("Unmute microphone") : qsTr("Mute microphone"))
                                    highlighted: win.muted
                                    Material.roundedScale: theme.radius
                                    onClicked: win.toggleMute()
                                    background: Rectangle {
                                        radius: theme.radius
                                        border.color: muteButton.activeFocus ? theme.accent : win.lineColor
                                        color: win.muted && muteButton.enabled ? theme.accent
                                             : Qt.tint(win.panelColor, Qt.alpha(theme.foreground,
                                                       muteButton.pressed ? 0.16 : muteButton.hovered ? 0.10 : 0.05))
                                    }
                                    contentItem: Label {
                                        text: muteButton.text
                                        color: muteButton.enabled ? (win.muted ? theme.accentForeground : theme.foreground) : win.dimColor
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                        font.pixelSize: win.textSize + 2
                                    }
                                }
                                Level { caption: qsTr("Input gain"); settingKey: "gain"; low: 0; high: 36 }
                                Item { Layout.fillHeight: true }
                            }
                        }
                        Panel {
                            Layout.preferredWidth: 1
                            contentItem: ColumnLayout {
                                spacing: 8
                                SectionTitle { text: qsTr("Headphone monitoring") }
                                Level { caption: qsTr("Headphone volume"); settingKey: "headphones"; low: -24; high: 0 }
                                Level { caption: qsTr("Monitor mix"); settingKey: "mix"; low: 0; high: 26; blend: true }
                                SettingSwitch { text: qsTr("Mute computer playback"); settingKey: "playbackMute" }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Panel {
                            Layout.preferredWidth: 3
                            contentItem: ColumnLayout {
                                spacing: 8
                                SectionTitle { text: qsTr("Voice processing") }
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: win.width >= 730 ? 2 : 1
                                    columnSpacing: 14
                                    rowSpacing: 6
                                    Selection {
                                        caption: qsTr("EQ")
                                        settingKey: "eq"
                                        choices: [qsTr("Flat"), qsTr("High-pass"), qsTr("Presence"), qsTr("High-pass + presence")]
                                    }
                                    Selection {
                                        caption: qsTr("Compressor")
                                        settingKey: "compressor"
                                        choices: [qsTr("Off"), qsTr("Light"), qsTr("Medium"), qsTr("Heavy")]
                                    }
                                    Selection {
                                        caption: qsTr("Auto gain")
                                        settingKey: "autoGain"
                                        choices: [qsTr("Off"), win.levelText(18), win.levelText(24), win.levelText(30)]
                                    }
                                    Selection {
                                        caption: qsTr("Auto-level tone")
                                        settingKey: "voicing"
                                        choices: [qsTr("Off"), qsTr("Near · Natural"), qsTr("Near · Dark"), qsTr("Near · Bright"),
                                                  qsTr("Far · Natural"), qsTr("Far · Dark"), qsTr("Far · Bright")]
                                    }
                                }
                                SettingSwitch { text: qsTr("Limiter"); settingKey: "limiter" }
                            }
                        }
                        Panel {
                            Layout.preferredWidth: 2
                            contentItem: ColumnLayout {
                                spacing: 7
                                SectionTitle { text: qsTr("Touch panel") }
                                SettingSwitch { text: qsTr("Live meter"); settingKey: "liveMeter" }
                                SettingSwitch { text: qsTr("Night mode"); settingKey: "night" }
                                SettingSwitch { text: qsTr("Panel lock"); settingKey: "lock" }
                                Item { Layout.fillHeight: true }
                            }
                        }
                    }
                }
            }

            Label {
                visible: backend.error.length > 0
                Layout.fillWidth: true
                text: backend.error
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: win.has("firmware") ? qsTr("Firmware package %1").arg(win.current("firmware")) : "USB 14ed:1012"
                    color: win.dimColor
                    font.pixelSize: win.textSize + 1
                }
                Button {
                    text: qsTr("Shortcuts")
                    flat: true
                    onClicked: help.open()
                    Material.roundedScale: theme.radius
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 22
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: win.lineColor
            radius: theme.radius
        }
        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 10
            SectionTitle { text: qsTr("Keyboard shortcuts") }
            Label { text: qsTr("M or Space   Toggle microphone mute") }
            Label { text: qsTr("R   Refresh from microphone") }
            Label { text: qsTr("I   Flash microphone LEDs") }
            Label { text: qsTr("?   Toggle shortcuts") }
            Label { text: qsTr("Q   Quit") }
        }
    }
}
