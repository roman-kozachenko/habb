import bb.cascades 1.2

// Root pane. The left menu (the tab drawer, opened with the top-left
// button) is built dynamically in C++: one tab per dashboard and one per
// to-do list — see HaClient::rebuildTabs().
TabbedPane {
    showTabsOnActionBar: false

    // swipe-down menu (like Clock's Help / Bedside Mode / Clock Settings)
    MenuDefinition {
        ActionItem {
            title: "Refresh"
            onTriggered: {
                ha.refresh();
            }
        }
        ActionItem {
            title: "Reload layout"
            onTriggered: {
                ha.reloadLayout();
            }
        }
        ActionItem {
            title: "About"
            onTriggered: {
                ha.showAbout();
            }
        }
        ActionItem {
            title: "Log out"
            onTriggered: {
                ha.logout();
                loginSheet.open();
            }
        }
    }

    Tab {
        title: "HABB"
        DashboardPage {
        }
    }

    attachedObjects: [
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
}
