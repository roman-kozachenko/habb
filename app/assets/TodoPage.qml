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

                // U12: shown when the list has no items at all. NB: ListView
                // has no emptyText in this runtime (device log: "Cannot
                // assign to non-existent property"), so it is a Label driven
                // by the todoEmpty property.
                Label {
                    visible: ha.todoEmpty
                    text: "No items yet"
                    textStyle.base: SystemDefaults.TextStyles.BodyText
                    textStyle.color: Color.Gray
                    horizontalAlignment: HorizontalAlignment.Center
                }

                ListView {
                    id: todoList
                    dataModel: ha.todoModel
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill

                    listItemComponents: [
                        // U9: the "Completed" group header (no background,
                        // like the other section headers)
                        ListItemComponent {
                            type: "todoheader"
                            Container {
                                preferredWidth: Infinity
                                topPadding: 26
                                bottomPadding: 12
                                leftPadding: 10
                                Label {
                                    text: ListItemData.summary + " (" + ListItemData.count + ")"
                                    textStyle.base: SystemDefaults.TextStyles.BodyText
                                    textStyle.fontWeight: FontWeight.Bold
                                }
                            }
                        },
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
                                        // the visible row: check + summary.
                                        // U9: 84 px for a one-line item
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        topPadding: 16
                                        bottomPadding: 16
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }
                                    Container {
                                        // check square (tap toggles done; the
                                        // row-level TapHandler branches on the
                                        // tap coordinate)
                                        preferredWidth: 52
                                        preferredHeight: 52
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
                                                                ListItemData.dueIso);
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
                                                            ListItemData.dueIso);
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
            // "Add item" in the center (Signature placement). No overflow
            // menu: single items are deleted through the edit dialog, the
            // bulk "Delete completed" lives in HaClient::todoDeleteCompleted
            // (no UI yet).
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
                    // no placement: the overflow menu on the RIGHT side of
                    // the bar, opposite "New list". Two-tap confirm: the
                    // first tap arms (title changes for 3 s), the second
                    // within that window deletes the current list.
                    // NB: variant, not int — Date.now() (~1.8e12) overflows
                    // a QML int property (clamps to 2147483647) and the
                    // second tap would never count as armed
                    property variant armedAt: 0
                    title: (Date.now() - armedAt < 3000)
                           ? "Tap again to delete the list" : "Delete list"
                    imageSource: "asset:///images/trash.png"
                    onTriggered: {
                        console.log("habb: delete-list tap, armedAt=" + armedAt
                                    + " now=" + Date.now());
                        if (Date.now() - armedAt < 3000) {
                            ha.todoDeleteList(ha.currentTodoListId);
                            armedAt = 0;
                        } else {
                            armedAt = Date.now();
                        }
                    }
                },
                ActionItem {
                    title: "Add item"
                    imageSource: "asset:///images/plus.png"
                    ActionBar.placement: ActionBarPlacement.Signature
                    onTriggered: {
                        itemSheet.targetItem = null;
                        // reset the picker first: its onValueChanged rewrites
                        // itemDueField.text, which must end up empty
                        duePicker.resetValue();
                        itemField.text = "";
                        itemDescField.text = "";
                        itemDueField.text = "";
                        itemDueField.picking = false;
                        itemSheet.open();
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
                    // ready for the next item; reset the picker first — its
                    // onValueChanged rewrites itemDueField.text
                    duePicker.resetValue();
                    itemField.text = "";
                    itemDescField.text = "";
                    itemDueField.text = "";
                    itemDueField.picking = false;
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
                // ScrollView: with the DateTimePicker expanded the content
                // is taller than the sheet and was cut off at the bottom
                ScrollView {
                    horizontalAlignment: HorizontalAlignment.Fill
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        topPadding: 20
                        leftPadding: 20
                        rightPadding: 20
                        bottomPadding: 20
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
                    // U10в: native date picker instead of a text field. The
                    // container keeps the objectName + `text` property
                    // ("YYYY-MM-DD" or "") — todoOpenEditor() in C++ sets
                    // `text` the same way it did for the old TextField.
                    Container {
                        id: itemDueField
                        objectName: "itemDueField"
                        property string text: ""
                        // "Add due date" tapped: show the picker even while
                        // the text is still empty (it fills on first change)
                        property bool picking: false

                        // The picker's own title duplicated its right-side
                        // value display, so the title stays empty and the
                        // row is only shown when a date is wanted at all.
                        Button {
                            visible: itemDueField.text == ""
                                    && !itemDueField.picking
                            text: "Add due date"
                            onClicked: {
                                duePicker.resetValue();
                                itemDueField.picking = true;
                            }
                        }
                        // DateTime mode: HA todo due supports date+time, the
                        // calendar picker has the same date+time form
                        DateTimePicker {
                            id: duePicker
                            visible: itemDueField.picking
                                    || itemDueField.text != ""
                            expanded: itemDueField.picking // open, not collapsed
                            mode: DateTimePickerMode.DateTime
                            title: ""
                            value: new Date()
                            onValueChanged: {
                                // RFC3339 with the local offset, the form
                                // HA's todo.update_item accepts
                                itemDueField.text =
                                        ha.todoFormatDue(duePicker.value);
                            }
                        }
                        Button {
                            visible: itemDueField.text != ""
                            text: "Clear due date"
                            onClicked: {
                                itemDueField.text = "";
                                itemDueField.picking = false;
                                duePicker.resetValue();
                            }
                        }
                    }
                    } // ScrollView content
                } // ScrollView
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
