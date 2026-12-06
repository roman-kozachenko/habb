import bb.cascades 1.2

Page {
            titleBar: TitleBar {
                title: ha.dashboardTitle
            }
            Container {
                layout: StackLayout {
                }
                topPadding: 10
                leftPadding: 10
                rightPadding: 10

                Label {
                    text: ha.status
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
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
                                    topMargin: 14
                                    bottomMargin: 6
                                    Container {
                                        preferredWidth: Infinity
                                        topPadding: 7
                                        bottomPadding: 7
                                        leftPadding: 10
                                        Label {
                                            text: ListItemData.title ? ListItemData.title : ""
                                            textStyle.base: SystemDefaults.TextStyles.TitleText
                                            textStyle.fontWeight: FontWeight.Bold
                                        }
                                    }
                                }

                                // -- a row of two cards --
                                Container {
                                    visible: ListItemData.ItemType == "pair"
                                    preferredWidth: Infinity
                                    layout: StackLayout {
                                        orientation: LayoutOrientation.LeftToRight
                                    }

                                    // a card
                                    Container {
                                        id: cardA
                                        // ListItemComponent delegates run in an
                                        // isolated context: alias the document
                                        // context property via a binding
                                        property variant client: ha
                                        visible: ListItemData.a ? ListItemData.a.entity_id ? true : false : false
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        layout: DockLayout {
                                        }
                                        topMargin: 8
                                        bottomMargin: 8
                                        rightMargin: 6
                                        leftMargin: 1
                                        preferredHeight: 130

                                        // rounded background with a thin border
                                        ImageView {
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            verticalAlignment: VerticalAlignment.Fill
                                            imageSource: ListItemData.a && ListItemData.a.toggleable
                                                         ? (ListItemData.a.state == "on"
                                                            ? "asset:///images/card-on.png"
                                                            : "asset:///images/card-off.png")
                                                         : "asset:///images/card-idle.png"
                                        }

                                        Container {
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            topPadding: 14
                                            bottomPadding: 12
                                            leftPadding: 14
                                            rightPadding: 12
                                            Container {
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }
                                                Label {
                                                    layoutProperties: StackLayoutProperties {
                                                        spaceQuota: 1
                                                    }
                                                    text: ListItemData.a
                                                          ? (ListItemData.a.domain == "light"
                                                             ? ListItemData.a.name
                                                             : ListItemData.a.icon + " " + ListItemData.a.name)
                                                          : ""
                                                    textStyle.base: SystemDefaults.TextStyles.BodyText
                                                    textStyle.fontWeight: FontWeight.Bold
                                                    textStyle.color: ListItemData.a && ListItemData.a.toggleable
                                                                     && ListItemData.a.state == "on" ? Color.White : Color.Default
                                                }
                                                ImageView {
                                                    visible: ListItemData.a ? ListItemData.a.domain == "light" : false
                                                    imageSource: ListItemData.a && ListItemData.a.state == "on"
                                                                 ? "asset:///images/bulb-on.png"
                                                                 : "asset:///images/bulb-off.png"
                                                    preferredWidth: 34
                                                    preferredHeight: 34
                                                    verticalAlignment: VerticalAlignment.Center
                                                }
                                            }
                                            Label {
                                                visible: ListItemData.a ? !ListItemData.a.toggleable : false
                                                text: ListItemData.a
                                                      ? ListItemData.a.state + (ListItemData.a.unit ? " " + ListItemData.a.unit : "")
                                                      : ""
                                                textStyle.base: SystemDefaults.TextStyles.SmallText
                                                textStyle.color: Color.Gray
                                                topMargin: 4
                                            }
                                        }

                                        gestureHandlers: [
                                            TapHandler {
                                                onTapped: {
                                                    var card = ListItemData.a;
                                                    if (card && card.toggleable)
                                                        cardA.client.toggleCard(card.entity_id, card.domain, card.state != "on");
                                                }
                                            }
                                        ]
                                    }

                                    // b card
                                    Container {
                                        id: cardB
                                        property variant client: ha
                                        visible: ListItemData.b ? ListItemData.b.entity_id ? true : false : false
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        layout: DockLayout {
                                        }
                                        topMargin: 8
                                        bottomMargin: 8
                                        leftMargin: 6
                                        rightMargin: 1
                                        preferredHeight: 130

                                        // rounded background with a thin border
                                        ImageView {
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            verticalAlignment: VerticalAlignment.Fill
                                            imageSource: ListItemData.b && ListItemData.b.toggleable
                                                         ? (ListItemData.b.state == "on"
                                                            ? "asset:///images/card-on.png"
                                                            : "asset:///images/card-off.png")
                                                         : "asset:///images/card-idle.png"
                                        }

                                        Container {
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            topPadding: 14
                                            bottomPadding: 12
                                            leftPadding: 14
                                            rightPadding: 12
                                            Container {
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }
                                                Label {
                                                    layoutProperties: StackLayoutProperties {
                                                        spaceQuota: 1
                                                    }
                                                    text: ListItemData.b
                                                          ? (ListItemData.b.domain == "light"
                                                             ? ListItemData.b.name
                                                             : ListItemData.b.icon + " " + ListItemData.b.name)
                                                          : ""
                                                    textStyle.base: SystemDefaults.TextStyles.BodyText
                                                    textStyle.fontWeight: FontWeight.Bold
                                                    textStyle.color: ListItemData.b && ListItemData.b.toggleable
                                                                     && ListItemData.b.state == "on" ? Color.White : Color.Default
                                                }
                                                ImageView {
                                                    visible: ListItemData.b ? ListItemData.b.domain == "light" : false
                                                    imageSource: ListItemData.b && ListItemData.b.state == "on"
                                                                 ? "asset:///images/bulb-on.png"
                                                                 : "asset:///images/bulb-off.png"
                                                    preferredWidth: 34
                                                    preferredHeight: 34
                                                    verticalAlignment: VerticalAlignment.Center
                                                }
                                            }
                                            Label {
                                                visible: ListItemData.b ? !ListItemData.b.toggleable : false
                                                text: ListItemData.b
                                                      ? ListItemData.b.state + (ListItemData.b.unit ? " " + ListItemData.b.unit : "")
                                                      : ""
                                                textStyle.base: SystemDefaults.TextStyles.SmallText
                                                textStyle.color: Color.Gray
                                                topMargin: 4
                                            }
                                        }

                                        gestureHandlers: [
                                            TapHandler {
                                                onTapped: {
                                                    var card = ListItemData.b;
                                                    if (card && card.toggleable)
                                                        cardB.client.toggleCard(card.entity_id, card.domain, card.state != "on");
                                                }
                                            }
                                        ]
                                    }
                                }
                            }
                        }
                    ]
                }
            }

            actions: [
                ActionItem {
                    title: "Refresh"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.refresh();
                    }
                },
                ActionItem {
                    title: "Reload layout"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.reloadLayout();
                    }
                },
                ActionItem {
                    title: "About"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.showAbout();
                    }
                },
                ActionItem {
                    title: "Log out"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.logout();
                        loginSheet.open();
                    }
                }
            ]
        }