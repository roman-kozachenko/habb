import bb.cascades 1.2

// Flat Clock-style list: section headers + one full-width row per entity.
// Toggleable entities get a native ToggleSwitch on the right (like an alarm
// row in the Clock app); sensors show their state text.
Page {
            titleBar: TitleBar {
                title: ha.dashboardTitle
            }
            Container {
                layout: StackLayout {
                }

                Label {
                    visible: ha.statusBarVisible
                    text: ha.status
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
                    leftMargin: 20
                }

                ListView {
                    id: dashboardList
                    dataModel: ha.model
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill

                    listItemComponents: [
                        ListItemComponent {
                            type: ""
                            Container {
                                preferredWidth: Infinity

                                // -- section header --
                                Container {
                                    visible: ListItemData.ItemType == "header"
                                    preferredWidth: Infinity
                                    topPadding: 18
                                    bottomPadding: 8
                                    leftPadding: 20
                                    Label {
                                        text: ListItemData.title ? ListItemData.title : ""
                                        textStyle.base: SystemDefaults.TextStyles.SmallText
                                        textStyle.fontWeight: FontWeight.Bold
                                        textStyle.color: Color.Gray
                                    }
                                }

                                // -- one entity row --
                                Container {
                                    id: entityRow
                                    property variant client: ha
                                    visible: ListItemData.ItemType == "entity"
                                    preferredWidth: Infinity
                                    leftPadding: 20
                                    rightPadding: 20
                                    topPadding: 14
                                    bottomPadding: 14
                                    layout: StackLayout {
                                        orientation: LayoutOrientation.LeftToRight
                                    }

                                    Container {
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        Label {
                                            text: ListItemData.e
                                                  ? ListItemData.e.icon + "  " + ListItemData.e.name
                                                  : ""
                                            textStyle.base: SystemDefaults.TextStyles.BodyText
                                            textStyle.color: ListItemData.e
                                                             && ListItemData.e.toggleable
                                                             && ListItemData.e.state == "on"
                                                             ? Color.create("#00a8df") : Color.Default
                                        }
                                    }

                                    // sensors (and anything not toggleable): state text
                                    Label {
                                        visible: ListItemData.e ? !ListItemData.e.toggleable : false
                                        text: ListItemData.e
                                              ? ListItemData.e.state + (ListItemData.e.unit ? " " + ListItemData.e.unit : "")
                                              : ""
                                        textStyle.base: SystemDefaults.TextStyles.BodyText
                                        textStyle.color: Color.Gray
                                        verticalAlignment: VerticalAlignment.Center
                                    }

                                    // toggleable: BB10 Clock-style pill switch.
                                    // This runtime has no ToggleSwitch in QML
                                    // (confirmed on device and in
                                    // plugins.qmltypes), so we render a pair of
                                    // pre-baked PNGs. Taps land on the row's
                                    // TapHandler, which flips the entity.
                                    ImageView {
                                        visible: ListItemData.e ? ListItemData.e.toggleable : false
                                        imageSource: (ListItemData.e && ListItemData.e.state == "on")
                                                     ? "asset:///images/switch-on.png"
                                                     : "asset:///images/switch-off.png"
                                        preferredWidth: 96
                                        preferredHeight: 56
                                        verticalAlignment: VerticalAlignment.Center
                                    }

                                    // NB: gesture handlers inside a
                                    // ListItemComponent only fire when attached
                                    // to the row container itself (confirmed on
                                    // device); tap anywhere on the row flips a
                                    // toggleable entity.
                                    gestureHandlers: [
                                        TapHandler {
                                            onTapped: {
                                                if (!ListItemData.e
                                                        || !ListItemData.e.toggleable)
                                                    return;
                                                entityRow.client.toggleCard(
                                                            ListItemData.e.entity_id,
                                                            ListItemData.e.domain,
                                                            ListItemData.e.state != "on");
                                            }
                                        }
                                    ]
                                }

                                // hairline separator, like the Clock lists
                                Container {
                                    visible: ListItemData.ItemType == "entity"
                                    preferredWidth: Infinity
                                    preferredHeight: 1
                                    background: Color.create("#282828")
                                    leftPadding: 20
                                }
                            }
                        }
                    ]
                }
            }
        }
