import bb.cascades 1.2

// Settings: pushed on the active tab's NavigationPane by
// HaClient::openSettings, so it gets the same native "<" back button as the
// entity detail pages and About.
Page {
    titleBar: TitleBar {
        title: "Settings"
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
            }
        }
    }
}
