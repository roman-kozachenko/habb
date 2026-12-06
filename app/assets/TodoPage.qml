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

                                // -- one item --
                                Container {
                                    id: todoItem
                                    property variant client: ha
                                    // NB: a ListItemComponent delegate cannot
                                    // see document ids (itemSheet, itemField…
                                    // → ReferenceError, confirmed in slog2),
                                    // so the edit dialog is opened through the
                                    // C++ client: ha.todoOpenEditor(...)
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
                                        // check square (tap toggles done; the
                                        // row-level TapHandler branches on the
                                        // tap coordinate)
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
                                    Container {
                                        // the name (tap opens edit) + description
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        leftMargin: 14
                                        Label {
                                            text: ListItemData.summary ? ListItemData.summary : ""
                                            textStyle.base: SystemDefaults.TextStyles.BodyText
                                            textStyle.color: ListItemData.done ? Color.Gray : Color.Default
                                        }
                                        // optional description from HA
                                        Label {
                                            visible: ListItemData.description ? true : false
                                            text: ListItemData.description ? ListItemData.description : ""
                                            textStyle.base: SystemDefaults.TextStyles.SmallText
                                            textStyle.color: Color.Gray
                                        }
                                    }
                                    Label {
                                        // optional due date, right
                                        visible: ListItemData.due ? true : false
                                        text: ListItemData.due ? ListItemData.due : ""
                                        textStyle.base: SystemDefaults.TextStyles.SmallText
                                        textStyle.color: Color.Gray
                                    }

                                    // NB: gesture handlers inside a
                                    // ListItemComponent only fire when attached
                                    // to the row container itself (confirmed on
                                    // device: handlers on child containers do
                                    // not receive taps). One TapHandler serves
                                    // both zones: left of ~66px is the check
                                    // square (toggle done), the rest opens the
                                    // edit dialog. NB: the runtime's
                                    // LongPressHandler has only the
                                    // longPressed signal (checked in
                                    // longpresshandler.h).
                                    gestureHandlers: [
                                        TapHandler {
                                            onTapped: {
                                                console.log("habb: todo tap x=" + event.x
                                                            + " uid=" + ListItemData.uid);
                                                if (event.x <= 66) {
                                                    todoItem.client.todoToggle(
                                                                ListItemData.entity_id,
                                                                ListItemData.uid,
                                                                !ListItemData.done);
                                                } else {
                                                    todoItem.client.todoOpenEditor(
                                                                ListItemData.entity_id,
                                                                ListItemData.uid,
                                                                ListItemData.summary,
                                                                ListItemData.description,
                                                                ListItemData.due);
                                                }
                                            }
                                        },
                                        LongPressHandler {
                                            onLongPressed: {
                                                todoItem.client.todoOpenEditor(
                                                            ListItemData.entity_id,
                                                            ListItemData.uid,
                                                            ListItemData.summary,
                                                            ListItemData.description,
                                                            ListItemData.due);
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

            // Clock-style bottom bar: New list (left), big round protruding
            // "Add item" in the center (Signature placement). "Delete
            // completed" does not fit on the bar next to them (U11) — it
            // lives in the page's overflow ("...") menu.
            actions: [
                ActionItem {
                    title: "New list"
                    imageSource: "asset:///images/playlist-plus.png"
                    ActionBar.placement: ActionBarPlacement.OnBar
                    onTriggered: {
                        newListSheet.open();
                    }
                },
                ActionItem {
                    title: "Add item"
                    imageSource: "asset:///images/plus.png"
                    ActionBar.placement: ActionBarPlacement.Signature
                    onTriggered: {
                        itemSheet.targetItem = null;
                        itemField.text = "";
                        itemDescField.text = "";
                        itemDueField.text = "";
                        itemSheet.open();
                    }
                },
                ActionItem {
                    title: "Delete completed"
                    imageSource: "asset:///images/trash.png"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.todoDeleteCompleted();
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
            objectName: "itemSheet"
            property variant targetItem: null

            function submit(closeAfter) {
                console.log("habb: itemSheet submit target="
                            + (itemSheet.targetItem ? itemSheet.targetItem.uid : "null"));
                if (itemField.text.length == 0)
                    return;
                if (itemSheet.targetItem) {
                    ha.todoRename(itemSheet.targetItem.entity_id,
                                  itemSheet.targetItem.uid, itemField.text,
                                  itemDescField.text, itemDueField.text);
                    itemSheet.targetItem = null;
                    itemSheet.close();
                } else {
                    ha.todoAddItem(ha.currentTodoListId, itemField.text,
                                   itemDescField.text, itemDueField.text);
                    itemField.text = ""; // ready for the next item
                    itemDescField.text = "";
                    itemDueField.text = "";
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
                        // U10: nothing to save while the summary is empty
                        enabled: itemField.text.length > 0
                        onTriggered: {
                            itemSheet.submit(true); // Add: append and close
                        }
                    }
                }
                actions: [
                    ActionItem {
                        // NB: ActionItem has no "visible" property in this
                        // runtime; in add mode the action is disabled (U10),
                        // the trigger guards on edit mode as well
                        title: "Delete item"
                        imageSource: "asset:///images/trash.png"
                        ActionBar.placement: ActionBarPlacement.OnBar
                        enabled: itemSheet.targetItem ? true : false
                        onTriggered: {
                            if (!itemSheet.targetItem)
                                return; // add mode: nothing selected
                            ha.todoDeleteItem(itemSheet.targetItem.entity_id,
                                              itemSheet.targetItem.uid);
                            itemSheet.targetItem = null;
                            itemSheet.close();
                        }
                    }
                ]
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
                        objectName: "itemField"
                        hintText: "new item"
                        input {
                            submitKey: SubmitKey.Submit
                            onSubmitted: {
                                itemSheet.submit();
                            }
                        }
                    }
                    // extra HA item properties (both add and edit mode)
                    Label {
                        text: "Description"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                    TextArea {
                        id: itemDescField
                        objectName: "itemDescField"
                        hintText: "description (markdown)"
                        preferredHeight: 120
                    }
                    Label {
                        text: "Due date"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: itemDueField
                        objectName: "itemDueField"
                        hintText: "2026-12-06"
                        inputMode: TextFieldInputMode.NumbersAndPunctuation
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
