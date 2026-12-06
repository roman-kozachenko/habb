import bb.cascades 1.2

// Probe: ToggleButton standalone + inside a ListView delegate row (with the
// guard pattern planned for dashboard rows).
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "ToggleButton (standalone)"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    ToggleButton {
        id: standalone
        onCheckedChanged: {
            stateLabel.text = "standalone checked=" + standalone.checked;
            ha.probeLog("standalone toggle -> " + standalone.checked);
        }
    }
    Label {
        id: stateLabel
        text: "standalone checked=false"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    Divider {
    }
    Label {
        text: "ToggleButton inside a ListView delegate (rows in model: "
              + ha.probeModel.size() + ")"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    ListView {
        preferredHeight: 240
        // NB: the model comes from C++ (ha.probeModel, filled in
        // appendProbeTab) — an inline ArrayDataModel + onCreationCompleted
        // rendered nothing inside a dynamically loaded section (found on
        // device, step 0)
        dataModel: ha.probeModel
        listItemComponents: [
            ListItemComponent {
                type: ""
                Container {
                    id: rowRoot
                    property variant rowClient: ha
                    preferredWidth: Infinity
                    leftPadding: 10
                    topPadding: 6
                    bottomPadding: 6
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: ListItemData.title
                    }
                    ToggleButton {
                        id: rowToggle
                        onCheckedChanged: {
                            // guard pattern: react to flips, log the result
                            rowState.text = "row '" + ListItemData.title
                                    + "' checked=" + rowToggle.checked;
                            rowRoot.rowClient.probeLog("delegate toggle "
                                                       + ListItemData.title
                                                       + " -> " + rowToggle.checked);
                        }
                    }
                    gestureHandlers: [
                        TapHandler {
                            onTapped: {
                                rowRoot.rowClient.probeLog("row tapped: "
                                                           + ListItemData.title);
                            }
                        }
                    ]
                }
            }
        ]
    }
    Label {
        id: rowState
        text: "row toggle state: -"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
}
