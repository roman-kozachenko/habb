import bb.cascades 1.2

// Root pane. The left menu (the tab drawer, opened with the top-left
// button) is built dynamically in C++: one tab per dashboard and one per
// to-do list — see HaClient::rebuildTabs().
TabbedPane {
    showTabsOnActionBar: false

    Tab {
        title: "HABB"
        DashboardPage {
        }
    }

    attachedObjects: [
        // Settings (mockup 07): server, token state, certificate check,
        // connection status. The toggle binds the C++ verifyTls property.
        Sheet {
            id: settingsSheet
            objectName: "settingsSheet"
            Page {
                titleBar: TitleBar {
                    title: "Settings"
                    acceptAction: ActionItem {
                        title: "Close"
                        onTriggered: {
                            settingsSheet.close();
                        }
                    }
                }
                Container {
                    topPadding: 30
                    leftPadding: 20
                    rightPadding: 20

                    Label {
                        text: "Server"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                    Label {
                        text: ha.loggedIn ? ha.loginUrl : "(not signed in)"
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                    }

                    Label {
                        text: "Connection status"
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                        topMargin: 30
                    }
                    Label {
                        text: ha.status
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                    }

                    Container {
                        topMargin: 40
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Label {
                            text: "Verify TLS certificate"
                            textStyle.base: SystemDefaults.TextStyles.BodyText
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            verticalAlignment: VerticalAlignment.Center
                        }
                        ToggleButton {
                            id: verifyToggle
                            checked: ha.verifyTls
                            onCheckedChanged: {
                                if (checked != ha.verifyTls)
                                    ha.setVerifyTls(checked);
                            }
                        }
                    }
                    Label {
                        text: "Off (default): the certificate is not checked. The BlackBerry SSL library may not accept modern certificate chains."
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                        topMargin: 10
                        multiline: true
                    }

                    Button {
                        text: "Log out"
                        topMargin: 60
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            ha.logout();
                            settingsSheet.close();
                        }
                    }
                }
            }
        },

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
