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
                                    property variant editSheetRef: editSheet
                                    property variant editFieldRef: editField
                                    visible: ListItemData.ItemType == "todoitem"
                                    preferredWidth: Infinity
                                    topPadding: 8
                                    bottomPadding: 8
                                    leftPadding: 10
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
                                                    todoItem.editSheetRef.targetItem = {
                                                        "entity_id": ListItemData.entity_id,
                                                        "uid": ListItemData.uid
                                                    };
                                                    todoItem.editFieldRef.text = ListItemData.summary
                                                                     ? ListItemData.summary : "";
                                                    todoItem.editSheetRef.open();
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
                            }
                        }
                    ]
                }
            }

            actions: [
                ActionItem {
                    title: "Add item"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        addItemField.text = "";
                        addItemSheet.open();
                    }
                },
                ActionItem {
                    title: "Refresh"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        ha.loadTodos();
                    }
                },
                ActionItem {
                    title: "New list"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        newListSheet.open();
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
        
    attachedObjects: [
        Sheet {
            id: addItemSheet
            Page {
                titleBar: TitleBar {
                    title: "Add item"
                    dismissAction: ActionItem {
                        title: "Cancel"
                        onTriggered: {
                            addItemSheet.close();
                        }
                    }
                    acceptAction: ActionItem {
                        title: "Add"
                        onTriggered: {
                            if (addItemField.text.length > 0) {
                                ha.todoAddItem(ha.currentTodoListId, addItemField.text);
                                addItemField.text = "";
                                addItemSheet.close();
                            }
                        }
                    }
                }
                Container {
                    topPadding: 20
                    leftPadding: 20
                    rightPadding: 20
                    Label {
                        text: "to: " + ha.todoListTitle
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: addItemField
                        hintText: "new item"
                    }
                }
            }
        },

        Sheet {
            id: editSheet
            property variant targetItem: null
            Page {
                titleBar: TitleBar {
                    title: "Edit item"
                    dismissAction: ActionItem {
                        title: "Cancel"
                        onTriggered: {
                            editSheet.close();
                        }
                    }
                    acceptAction: ActionItem {
                        title: "Save"
                        onTriggered: {
                            if (editSheet.targetItem && editField.text.length > 0)
                                ha.todoRename(editSheet.targetItem.entity_id,
                                              editSheet.targetItem.uid, editField.text);
                            editSheet.close();
                        }
                    }
                }
                Container {
                    topPadding: 20
                    leftPadding: 20
                    rightPadding: 20
                    TextField {
                        id: editField
                        hintText: "item"
                    }
                }
                actions: [
                    ActionItem {
                        title: "Delete item"
                        ActionBar.placement: ActionBarPlacement.InOverflow
                        onTriggered: {
                            if (editSheet.targetItem)
                                ha.todoDeleteItem(editSheet.targetItem.entity_id,
                                                  editSheet.targetItem.uid);
                            editSheet.close();
                        }
                    }
                ]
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
