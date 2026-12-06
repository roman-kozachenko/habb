import bb.cascades 1.2

// Step 0 probe (temporary): controls check page. Each control lives in its
// own section file (probe_*.qml) loaded separately by C++, so a missing
// runtime type only fails its section instead of the whole page.
NavigationPane {
    id: probeNav

    Page {
        id: probePage
        titleBar: TitleBar {
            title: "Probe (step 0)"
        }
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            Container {
                layout: StackLayout {
                }
                topPadding: 10
                leftPadding: 10
                rightPadding: 10
                Label {
                    id: shortcutLabel
                    text: "shortcut: not pressed (press R)"
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
                }
                Container {
                    objectName: "probeSections"
                    layout: StackLayout {
                    }
                }
            }
        }
        actions: [
            ActionItem {
                title: "Push page"
                imageSource: "asset:///images/plus.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: {
                    ha.probePush();
                }
            }
        ]
        shortcuts: [
            Shortcut {
                key: "r"
                onTriggered: {
                    shortcutLabel.text = "shortcut: R pressed";
                    ha.probeLog("shortcut R fired");
                }
            }
        ]
    }
}
