import bb.cascades 1.2

// 5.2, mockup 02: light detail page — brightness slider + preset buttons.
// The row tap opens it (only lights, only when HA reports brightness
// support); the toggle switch in the row stays on/off only. The command is
// sent on slider release (onValueChanged); 0 % sends light.turn_off.
Page {
    titleBar: TitleBar {
        title: ha.lightCard.name ? ha.lightCard.name : ""
        // the C++-built NavigationPane does not add an automatic back button
        // (probed: the QML one did); pop through the client explicitly
        dismissAction: ActionItem {
            title: "Back"
            imageSource: "asset:///images/prev.png"
            onTriggered: ha.closeLightDetail()
        }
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
                if (ready)
                    ha.setLightBrightness(Math.round(value));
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
