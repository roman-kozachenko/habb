import bb.cascades 1.2

Page {
            titleBar: TitleBar {
                title: ha.todoListTitle
            }
            Container {
                layout: StackLayout {
                }
                topPadding: 10
                leftPadding: 10
                rightPadding: 10

                Label {
                    visible: ha.statusBarVisible
                    text: ha.todoStatus
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
                }

                ListView {
                    id: todoList
                    dataModel: ha.todoModel
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill

                    listItemComponents: [
                        ListItemComponent {
                            type: ""
                            Container {
                                preferredWidth: Infinity

                                // -- list header --
                                Container {
                                    visible: ListItemData.ItemType == "todolist"
                                    preferredWidth: Infinity
                                    topMargin: 14
                                    bottomMargin: 6
                                    Container {
                                        preferredWidth: Infinity
                                        topPadding: 7
                                        bottomPadding: 7
                                        leftPadding: 10
                                        Label {
                                            text: (ListItemData.title ? ListItemData.title : "")
                                                  + " (" + (ListItemData.count ? ListItemData.count : 0) + ")"
                                            textStyle.base: SystemDefaults.TextStyles.TitleText
                                            textStyle.fontWeight: FontWeight.Bold
                                        }
                                    }
                                }

                                // -- one item --
                                Container {
                                    id: todoItem
                                    property variant client: ha
                                    property variant itemSheetRef: itemSheet
                                    property variant itemFieldRef: itemField
                                    visible: ListItemData.ItemType == "todoitem"
                                    preferredWidth: Infinity
                                    leftPadding: 10
                                    Container {
                                        // the visible row: check + summary
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        topPadding: 8
                                        bottomPadding: 8
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }
                                    Container {
                                        preferredWidth: 46
                                        preferredHeight: 46
                                        topMargin: 4
                                        background: ListItemData.done ? Color.create("#ffe6871e") : Color.create("#33808080")
                                        Label {
                                            horizontalAlignment: HorizontalAlignment.Center
                                            verticalAlignment: VerticalAlignment.Center
                                            text: ListItemData.done ? "\u2713" : ""
                                            textStyle.base: SystemDefaults.TextStyles.BodyText
                                            textStyle.fontWeight: FontWeight.Bold
                                            textStyle.color: Color.White
                                        }
                                    }
                                    Label {
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        leftMargin: 14
                                        text: ListItemData.summary ? ListItemData.summary : ""
                                        textStyle.base: SystemDefaults.TextStyles.BodyText
                                        textStyle.color: ListItemData.done ? Color.Gray : Color.Default
                                    }
                                    gestureHandlers: [
                                        TapHandler {
                                            onTapped: {
                                                todoItem.client.todoToggle(ListItemData.entity_id, ListItemData.uid,
                                                              !ListItemData.done);
                                            }
                                        }
                                    ]
                                    contextActions: [
                                        ActionSet {
                                            ActionItem {
                                                title: "Edit"
                                                onTriggered: {
                                                    todoItem.itemSheetRef.targetItem = {
                                                        "entity_id": ListItemData.entity_id,
                                                        "uid": ListItemData.uid
                                                    };
                                                    todoItem.itemFieldRef.text = ListItemData.summary
                                                                     ? ListItemData.summary : "";
                                                    todoItem.itemSheetRef.open();
                                                }
                                            }
                                            ActionItem {
                                                title: "Delete"
                                                onTriggered: {
                                                    todoItem.client.todoDeleteItem(ListItemData.entity_id, ListItemData.uid);
                                                }
                                            }
                                        }
                                    ]
                                    }
                                    Container {
                                        // hairline separator, like the Clock lists
                                        preferredWidth: Infinity
                                        preferredHeight: 1
                                        background: Color.create("#282828")
                                    }
                                }
                            }
                        }
                    ]
                }
            }

            actions: [
                ActionItem {
                    title: "Add item"
                    ActionBar.placement: ActionBarPlacement.OnBar
                    imageSource: "asset:///images/plus.png"
                    onTriggered: {
                        itemSheet.targetItem = null;
                        itemField.text = "";
                        itemSheet.open();
                    }
                },
                ActionItem {
                    title: "New list"
                    imageSource: "asset:///images/playlist-plus.png"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        newListSheet.open();
                    }
                }
            ]

        
    attachedObjects: [
        // ---- add / edit item -------------------------------------------
        // Add mode: Enter appends the item and keeps the sheet open, so a
        // whole shopping list can be typed in one go; the "Add" button
        // appends and closes. Edit mode (targetItem set): "Save"/Enter
        // renames and closes.
        Sheet {
            id: itemSheet
            property variant targetItem: null

            function submit(closeAfter) {
                if (itemField.text.length == 0)
                    return;
                if (itemSheet.targetItem) {
                    ha.todoRename(itemSheet.targetItem.entity_id,
                                  itemSheet.targetItem.uid, itemField.text);
                    itemSheet.targetItem = null;
                    itemSheet.close();
                } else {
                    ha.todoAddItem(ha.currentTodoListId, itemField.text);
                    itemField.text = ""; // ready for the next item
                    itemField.requestFocus();
                    if (closeAfter === true)
                        itemSheet.close();
                }
            }

            Page {
                titleBar: TitleBar {
                    title: itemSheet.targetItem ? "Edit item" : "Add items"
                    dismissAction: ActionItem {
                        title: "Close"
                        onTriggered: {
                            itemSheet.targetItem = null;
                            itemSheet.close();
                        }
                    }
                    acceptAction: ActionItem {
                        title: itemSheet.targetItem ? "Save" : "Add"
                        onTriggered: {
                            itemSheet.submit(true); // Add: append and close
                        }
                    }
                }
                Container {
                    topPadding: 20
                    leftPadding: 20
                    rightPadding: 20
                    Label {
                        text: itemSheet.targetItem
                              ? "rename item" : "to: " + ha.todoListTitle
                              + "  (enter adds one by one)"
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: itemField
                        hintText: "new item"
                        input {
                            submitKey: SubmitKey.Submit
                            onSubmitted: {
                                itemSheet.submit();
                            }
                        }
                    }
                }
            }
        },
        Sheet {
            id: newListSheet
            Page {
                titleBar: TitleBar {
                    title: "New list"
                    dismissAction: ActionItem {
                        title: "Cancel"
                        onTriggered: {
                            newListSheet.close();
                        }
                    }
                    acceptAction: ActionItem {
                        title: "Create"
                        onTriggered: {
                            if (newListField.text.length > 0) {
                                ha.todoNewList(newListField.text);
                                newListField.text = "";
                                newListSheet.close();
                            }
                        }
                    }
                }
                Container {
                    topPadding: 20
                    leftPadding: 20
                    rightPadding: 20
                    TextField {
                        id: newListField
                        hintText: "list name"
                    }
                }
            }
        }
    ]
}
