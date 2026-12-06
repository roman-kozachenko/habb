import bb.cascades 1.2

// Step 3, mockup 05: Assist chat. Bubbles (user right/blue, assistant
// left/grey), "typing..." while the request runs, request field pinned to
// the bottom (DockLayout), "New chat" as a small bar button. The assistant
// (pipeline) is picked in the DropDown filled from C++; the field gets focus
// from C++ when the tab opens.
Page {
    titleBar: TitleBar {
        title: "Assist"
    }
    // Page has no layout property: the StackLayout lives on a Container
    Container {
        layout: StackLayout {
        }

        // assistant (pipeline) picker; filled by HaClient::rebuildPipelineMenu.
        // Fixed-height row at the top: bubbles never overlap it.
        DropDown {
            objectName: "pipelineDropDown"
            title: "Assistant"
            horizontalAlignment: HorizontalAlignment.Fill
            visible: ha.pipelines.length > 1
        }

        // chat area: fills the remaining space, input docked to its bottom
        Container {
            layout: DockLayout {
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }

            ListView {
                objectName: "assistBubbles"
                id: bubbles
                dataModel: ha.assistModel
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill

                listItemComponents: [
                    ListItemComponent {
                        type: ""
                        Container {
                            preferredWidth: Infinity
                            topPadding: 6
                            bottomPadding: 6
                            leftPadding: 16
                            rightPadding: 16

                            Container {
                                id: bubble
                                background: ListItemData.role == "user"
                                            ? Color.create("#00a8df")
                                            : Color.create("#2e2e2e")
                                // NB: horizontalAlignment on the bubble inside the
                                // full-width row
                                horizontalAlignment: ListItemData.role == "user"
                                                     ? HorizontalAlignment.Right
                                                     : HorizontalAlignment.Left
                                leftMargin: ListItemData.role == "user" ? 140 : 0
                                rightMargin: ListItemData.role == "user" ? 0 : 140
                                topPadding: 12
                                bottomPadding: 12
                                leftPadding: 18
                                rightPadding: 18
                                Label {
                                    text: ListItemData.text ? ListItemData.text : ""
                                    textStyle.base: SystemDefaults.TextStyles.BodyText
                                    textStyle.color: Color.White
                                    multiline: true
                                }
                            }
                        }
                    }
                ]
            }

            // bottom dock: typing indicator + request field, always visible
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Bottom
                layout: StackLayout {
                }
                leftPadding: 10
                rightPadding: 10

                Label {
                    visible: ha.assistBusy
                    text: "typing..."
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.fontStyle: FontStyle.Italic
                    textStyle.color: Color.Gray
                    leftMargin: 10
                }

                TextField {
                    id: request
                    objectName: "assistInput"
                    hintText: "Enter a request"
                    horizontalAlignment: HorizontalAlignment.Fill
                    bottomMargin: 10
                    input {
                        submitKey: SubmitKey.Send
                        onSubmitted: {
                            ha.assistSend(request.text);
                            request.text = "";
                        }
                    }
                }
            }
        }
    }

    actions: [
        // small regular bar button (the big Signature button covered the
        // request field)
        ActionItem {
            title: "New chat"
            imageSource: "asset:///images/plus.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: {
                ha.assistNewChat();
            }
        }
    ]
}
