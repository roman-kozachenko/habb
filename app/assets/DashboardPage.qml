import bb.cascades 1.2

// Flat Clock-style list: section headers + one full-width row per entity.
// Row: PNG icon (U1), name + grey state line (U3), native ToggleButton for
// toggleable entities (U2), state text for sensors. Tapping a light row with
// brightness support pushes the brightness page (5.2); any other toggleable
// row toggles on tap.
Page {
    // set from C++ (rebuildTabs): this page's position in the dashboard list
    property int dashIndex: 0

            titleBar: TitleBar {
                title: ha.dashboardTitleAt(dashIndex)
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
                    dataModel: ha.dashboardModel(dashIndex)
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
                                    topPadding: 12
                                    bottomPadding: 12
                                    layout: StackLayout {
                                        orientation: LayoutOrientation.LeftToRight
                                    }

                                    // U1: bundled MDI PNG per domain/device_class
                                    ImageView {
                                        visible: ListItemData.e
                                                 && ListItemData.e.icon_asset ? true : false
                                        imageSource: ListItemData.e
                                                     ? ListItemData.e.icon_asset : ""
                                        verticalAlignment: VerticalAlignment.Center
                                    }
                                    // fallback: text glyph (no PNG for the domain)
                                    Label {
                                        visible: ListItemData.e
                                                 && ListItemData.e.icon_asset ? false : true
                                        text: ListItemData.e ? ListItemData.e.icon : ""
                                        verticalAlignment: VerticalAlignment.Center
                                    }

                                    // U3: two lines — name, grey state line
                                    Container {
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        leftMargin: 16
                                        Label {
                                            text: ListItemData.e ? ListItemData.e.name : ""
                                            textStyle.base: SystemDefaults.TextStyles.BodyText
                                        }
                                        Label {
                                            visible: ListItemData.e ? true : false
                                            text: ListItemData.e ? ListItemData.e.display : ""
                                            textStyle.base: SystemDefaults.TextStyles.SmallText
                                            textStyle.color: ListItemData.e
                                                             && ListItemData.e.toggleable
                                                             && ListItemData.e.state == "on"
                                                             ? Color.create("#00a8df") : Color.Gray
                                        }
                                    }

                                    // U2: native BB10 toggle (probe: works inside
                                    // a ListItemComponent delegate). checked is a
                                    // binding; a user tap breaks it, so the
                                    // handler restores it after sending the toggle.
                                    ToggleButton {
                                        visible: ListItemData.e ? ListItemData.e.toggleable : false
                                        checked: ListItemData.e
                                                 ? ListItemData.e.state == "on" : false
                                        onCheckedChanged: {
                                            if (!ListItemData.e || !ListItemData.e.toggleable)
                                                return;
                                            if (checked == (ListItemData.e.state == "on"))
                                                return; // model sync, not a user tap
                                            entityRow.client.toggleCard(
                                                        ListItemData.e.entity_id,
                                                        ListItemData.e.domain, checked);
                                            // no Qt.binding() restore here: it does
                                            // not exist in Cascades QML 1.2 (device
                                            // log: "Qt.binding [undefined]"), and the
                                            // declarative `checked:` binding survives
                                            // both taps and model updates
                                        }
                                        verticalAlignment: VerticalAlignment.Center
                                    }

                                    // NB: gesture handlers inside a
                                    // ListItemComponent only fire when attached
                                    // to the row container itself (confirmed on
                                    // device). Tapping a brightness-capable
                                    // light row opens the detail page, other
                                    // toggleable rows toggle (the switch itself
                                    // consumes its own taps).
                                    gestureHandlers: [
                                        TapHandler {
                                            onTapped: {
                                                if (!ListItemData.e)
                                                    return;
                                                var d = ListItemData.e.domain;
                                                if (d == "light"
                                                        && ListItemData.e.toggleable
                                                        && ListItemData.e.state != "unavailable") {
                                                    entityRow.client.openLightDetail(
                                                                ListItemData.e);
                                                } else if (d == "climate"
                                                        || d == "media_player"
                                                        || d == "vacuum") {
                                                    // step 5: shared detail page
                                                    entityRow.client.openDetail(
                                                                ListItemData.e);
                                                } else if (ListItemData.e.toggleable) {
                                                    entityRow.client.toggleCard(
                                                                ListItemData.e.entity_id,
                                                                d,
                                                                ListItemData.e.state != "on");
                                                }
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

            // mockup 01, pos 3: Assist button in the signature (center) spot
            actions: [
                ActionItem {
                    title: "Assist"
                    imageSource: "asset:///images/mdi/comment-processing-outline.png"
                    ActionBar.placement: ActionBarPlacement.Signature
                    onTriggered: {
                        ha.openAssist();
                    }
                }
            ]
        }
