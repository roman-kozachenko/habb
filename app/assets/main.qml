import bb.cascades 1.2

TabbedPane {
    showTabsOnActionBar: false

    // ---- Dashboard tab ----------------------------------------------------
    Tab {
        title: "Dashboard"
        Page {
            titleBar: TitleBar {
                title: ha.dashboardIndex >= 0 && ha.dashboards.length > 0
                       ? ha.dashboards[ha.dashboardIndex].title : "HABB"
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
                                        // Cascades colors are #AARRGGBB (alpha first)
                                        background: Color.create("#40808080")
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
                                                                 ? "asset:///images/bulb-on.svg"
                                                                 : "asset:///images/bulb-off.svg"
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
                                                                 ? "asset:///images/bulb-on.svg"
                                                                 : "asset:///images/bulb-off.svg"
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
                    title: "Dashboards"
                    ActionBar.placement: ActionBarPlacement.InOverflow
                    onTriggered: {
                        dashboardPickerModel.clear();
                        dashboardPickerModel.append(ha.dashboards);
                        dashboardSheet.open();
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
    }

    // ---- To-do tab ---------------------------------------------------------
    Tab {
        title: "To-do"
        onTriggered: {
            ha.loadTodos();
        }
        Page {
            titleBar: TitleBar {
                title: "To-do"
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
                                    id: listHeader
                                    property variant addSheetRef: addItemSheet
                                    property variant addFieldRef: addItemField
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
                                        contextActions: [
                                            ActionSet {
                                                ActionItem {
                                                    title: "Add item"
                                                    onTriggered: {
                                                        listHeader.addSheetRef.targetList = ListItemData;
                                                        listHeader.addFieldRef.text = "";
                                                        listHeader.addSheetRef.open();
                                                    }
                                                }
                                            }
                                        ]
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
                        addItemSheet.targetList = null; // pick a list in the sheet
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
        }
    }

    attachedObjects: [
        // ---- dashboard picker ----
        Sheet {
            id: dashboardSheet
            Page {
                titleBar: TitleBar {
                    title: "Dashboards"
                    dismissAction: ActionItem {
                        title: "Close"
                        onTriggered: {
                            dashboardSheet.close();
                        }
                    }
                    acceptAction: ActionItem {
                        title: "Reload layout"
                        onTriggered: {
                            ha.reloadLayout();
                        }
                    }
                }
                Container {
                    topPadding: 10
                    ListView {
                        dataModel: ArrayDataModel {
                            id: dashboardPickerModel
                        }
                        listItemComponents: [
                            ListItemComponent {
                                type: ""
                                StandardListItem {
                                    title: ListItemData.title
                                    description: ListItemData.path
                                }
                            }
                        ]
                        onTriggered: {
                            ha.selectDashboard(dashboardPickerModel.value(indexPath).index);
                            dashboardSheet.close();
                        }
                    }
                }
                onCreationCompleted: {
                    dashboardPickerModel.append(ha.dashboards);
                }
            }
        },

        // ---- add item ----
        Sheet {
            id: addItemSheet
            property variant targetList: null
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
                            if (addItemSheet.targetList && addItemField.text.length > 0) {
                                ha.todoAddItem(addItemSheet.targetList.entity_id, addItemField.text);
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
                        text: addItemSheet.targetList
                              ? "to: " + addItemSheet.targetList.title : "pick a list:"
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: addItemField
                        hintText: "new item"
                    }
                    ListView {
                        visible: addItemSheet.targetList ? false : true
                        dataModel: ArrayDataModel {
                            id: addListPickerModel
                        }
                        listItemComponents: [
                            ListItemComponent {
                                type: ""
                                StandardListItem {
                                    title: ListItemData.title
                                    description: ListItemData.entity_id
                                }
                            }
                        ]
                        onTriggered: {
                            addItemSheet.targetList = addListPickerModel.value(indexPath);
                        }
                    }
                }
                onCreationCompleted: {
                    addListPickerModel.append(ha.todoLists);
                    if (addListPickerModel.size() > 0)
                        addItemSheet.targetList = addListPickerModel.value(0);
                }
            }
        },

        // ---- edit item ----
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

        // ---- new list ----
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
        },

        // ---- login (shown at first start or after Log out) ----
        Sheet {
            id: loginSheet
            objectName: "loginSheet"
            Page {
                titleBar: TitleBar {
                    title: "Sign in"
                    acceptAction: ActionItem {
                        title: "Log in"
                        onTriggered: {
                            ha.login(loginUrlField.text, loginTokenField.text);
                        }
                    }
                }
                Container {
                    topPadding: 30
                    leftPadding: 20
                    rightPadding: 20
                    Label {
                        text: "Home Assistant server"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: loginUrlField
                        hintText: "https://ha.example.com"
                        text: ha.loginUrl
                    }
                    Label {
                        text: "Long-lived access token"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                    TextField {
                        id: loginTokenField
                        hintText: "eyJ..."
                        inputMode: TextFieldInputMode.Password
                    }
                    Label {
                        visible: ha.loginError != ""
                        text: ha.loginError
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.Red
                        topMargin: 20
                    }
                }
            }
        }
    ]

    onCreationCompleted: {
        if (ha.loggedIn)
            ha.refresh();
        else
            loginSheet.open();
    }
}
