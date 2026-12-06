import bb.cascades 1.2

// Step 5: the shared detail page for climate, media_player and vacuum.
// One reused Page (like light_detail): pushed by HaClient::openDetail onto
// the active tab's NavigationPane, popped by its native back button. The
// card is a live C++ property (ha.detailCard), so refreshes update the page.
// Sections show/hide by domain.
Page {
    titleBar: TitleBar {
        title: ha.detailCard.name ? ha.detailCard.name : ""
    }

    property variant card: ha.detailCard
    property variant attrs: card.attributes ? card.attributes : {}

    Container {
        layout: StackLayout {
        }
        topPadding: 30
        leftPadding: 30
        rightPadding: 30

        // state line, same style as the light page
        Label {
            visible: ha.detailCard.domain != ""
            text: ha.detailCard.display ? ha.detailCard.display : ""
            textStyle.base: SystemDefaults.TextStyles.BodyText
            textStyle.color: Color.Gray
        }

        // --- climate: current / target temperature, - and + ---------------
        Container {
            visible: ha.detailCard.domain == "climate"
            horizontalAlignment: HorizontalAlignment.Fill
            topMargin: 40

            Label {
                text: "Current: " + (attrs.current_temperature != undefined
                                     ? attrs.current_temperature + " °C" : "—")
                textStyle.base: SystemDefaults.TextStyles.BodyText
            }
            Label {
                id: targetLabel
                text: attrs.temperature != undefined
                      ? attrs.temperature + " °C" : "—"
                textStyle.base: SystemDefaults.TextStyles.BigText
                textStyle.fontWeight: FontWeight.Bold
                topMargin: 30
            }
            Container {
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: 20

                Button {
                    text: "−"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        var step = attrs.target_temp_step ? attrs.target_temp_step : 0.5;
                        var t = (attrs.temperature != undefined ? attrs.temperature : 20) - step;
                        ha.service("climate", "set_temperature",
                                   { entity_id: ha.detailCard.entity_id,
                                     temperature: Math.round(t * 10) / 10 });
                    }
                }
                Button {
                    text: "+"
                    leftMargin: 20
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        var step = attrs.target_temp_step ? attrs.target_temp_step : 0.5;
                        var t = (attrs.temperature != undefined ? attrs.temperature : 20) + step;
                        ha.service("climate", "set_temperature",
                                   { entity_id: ha.detailCard.entity_id,
                                     temperature: Math.round(t * 10) / 10 });
                    }
                }
            }

            DropDown {
                objectName: "hvacModeDropDown"
                title: "Mode"
                topMargin: 40
            }
        }

        // --- media_player: volume, source; transport in the action bar ----
        Container {
            visible: ha.detailCard.domain == "media_player"
            horizontalAlignment: HorizontalAlignment.Fill
            topMargin: 40

            Label {
                text: ha.detailCard.state == "playing" ? "Playing" : "Volume"
                textStyle.base: SystemDefaults.TextStyles.BodyText
            }
            Label {
                id: volLabel
                text: attrs.volume_level != undefined
                      ? Math.round(attrs.volume_level * 100) + " %" : "—"
                textStyle.base: SystemDefaults.TextStyles.BigText
                textStyle.fontWeight: FontWeight.Bold
                topMargin: 10
            }
            Slider {
                id: volume
                objectName: "volumeSlider" // C++ re-syncs value on every open
                visible: attrs.volume_level != undefined
                fromValue: 0
                toValue: 100
                value: attrs.volume_level != undefined
                       ? Math.round(attrs.volume_level * 100) : 0
                onValueChanged: {
                    ha.service("media_player", "volume_set",
                               { entity_id: ha.detailCard.entity_id,
                                 volume_level: Math.round(value) / 100 });
                    // a user drag breaks the binding; set the value back
                    // (openDetail re-syncs it from C++ on every open;
                    // Qt.binding does not exist in Cascades QML 1.2)
                    value = attrs.volume_level != undefined
                            ? Math.round(attrs.volume_level * 100) : 0;
                }
                onImmediateValueChanged: {
                    volLabel.text = Math.round(immediateValue) + " %";
                }
            }

            DropDown {
                objectName: "sourceDropDown"
                title: "Source"
                visible: attrs.source_list != undefined
                topMargin: 40
            }

            // transport: a button row inside the section (ActionItem in the
            // action bar has no visible property in this Cascades runtime,
            // device slog2: "Cannot assign to non-existent property
            // \"visible\")
            Container {
                visible: attrs.volume_level != undefined
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: 40

                Button {
                    text: "Prev"
                    imageSource: "asset:///images/prev.png"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("media_player", "media_previous_track",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
                Button {
                    imageSource: ha.detailCard.state == "playing"
                                 ? "asset:///images/pause.png"
                                 : "asset:///images/play.png"
                    leftMargin: 20
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("media_player", "media_play_pause",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
                Button {
                    text: "Next"
                    imageSource: "asset:///images/next.png"
                    leftMargin: 20
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("media_player", "media_next_track",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
            }
        }

        // --- vacuum: start / pause / home, fan speed ----------------------
        Container {
            visible: ha.detailCard.domain == "vacuum"
            horizontalAlignment: HorizontalAlignment.Fill
            topMargin: 40

            Container {
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                horizontalAlignment: HorizontalAlignment.Fill

                Button {
                    text: "Start"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("vacuum", "start",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
                Button {
                    text: "Pause"
                    leftMargin: 20
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("vacuum", "pause",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
                Button {
                    text: "Home"
                    leftMargin: 20
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        ha.service("vacuum", "return_to_base",
                                   { entity_id: ha.detailCard.entity_id });
                    }
                }
            }

            DropDown {
                objectName: "fanSpeedDropDown"
                title: "Fan speed"
                topMargin: 40
            }
        }
    }
}
