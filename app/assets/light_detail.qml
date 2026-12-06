import bb.cascades 1.2

// 5.2, mockup 02: light detail page — brightness slider + preset buttons.
// The row tap opens it (only lights, only when HA reports brightness
// support); the toggle switch in the row stays on/off only. The command is
// sent on slider release (onValueChanged); 0 % sends light.turn_off.
Page {
    titleBar: TitleBar {
        title: ha.lightCard.name ? ha.lightCard.name : ""
        // no dismissAction: the NavigationPane's own back button ("<" in the
        // bottom bar) pops the page; a title-bar dismiss duplicated it and
        // popped into an empty screen after a stale-page bug
    }
    Container {
        layout: StackLayout {
        }
        topPadding: 30
        leftPadding: 30
        rightPadding: 30

        // state line: "On · 49 %" / "Off"
        Label {
            text: ha.lightCard.display ? ha.lightCard.display : ""
            textStyle.base: SystemDefaults.TextStyles.BodyText
            textStyle.color: Color.Gray
        }

        Container {
            // big percent readout while dragging
            horizontalAlignment: HorizontalAlignment.Fill
            topMargin: 40
            bottomMargin: 10
            Label {
                id: pctLabel
                text: ha.lightBrightness >= 0 ? ha.lightBrightness + " %" : ""
                textStyle.base: SystemDefaults.TextStyles.BigText
                textStyle.fontWeight: FontWeight.Bold
                horizontalAlignment: HorizontalAlignment.Center
            }
        }

        Slider {
            id: brightness
            objectName: "brightnessSlider" // C++ re-syncs value on every open
            fromValue: 0
            toValue: 100
            value: ha.lightBrightness >= 0 ? ha.lightBrightness : 0
            // `ready` skips the initial valueChanged emitted while the
            // binding applies at construction (it would send turn_off)
            property bool ready: false
            onCreationCompleted: {
                ready = true;
            }
            onValueChanged: {
                if (!ready)
                    return;
                ha.setLightBrightness(Math.round(value));
                // a user drag breaks the `value` binding; set the same value
                // back so the next drag starts where the user left it. The
                // stale-page case is handled in C++: openLightDetail sets
                // value on every open (Qt.binding does not exist in
                // Cascades QML 1.2).
                value = ha.lightBrightness >= 0 ? ha.lightBrightness : 0;
            }
            onImmediateValueChanged: {
                // live readout while dragging
                pctLabel.text = Math.round(immediateValue) + " %";
            }
        }

        Container {
            // preset buttons
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            horizontalAlignment: HorizontalAlignment.Fill
            topMargin: 30
            Button {
                text: "25"
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                onClicked: ha.setLightBrightness(25)
            }
            Button {
                text: "50"
                leftMargin: 20
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                onClicked: ha.setLightBrightness(50)
            }
            Button {
                text: "100"
                leftMargin: 20
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                onClicked: ha.setLightBrightness(100)
            }
        }
    }
}
