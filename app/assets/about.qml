import bb.cascades 1.2

// About: pushed on the active tab's NavigationPane by HaClient::showAbout,
// so it gets the same native "<" back button as the entity detail pages.
Page {
    titleBar: TitleBar {
        title: "About"
    }
    Container {
        topPadding: 30
        leftPadding: 30
        rightPadding: 30

        Label {
            text: "HABB"
            textStyle.base: SystemDefaults.TextStyles.BigText
            textStyle.fontWeight: FontWeight.Bold
        }
        Label {
            text: "version " + ha.appVersion
            textStyle.base: SystemDefaults.TextStyles.BodyText
            topMargin: 10
        }
        Label {
            text: "Home Assistant client for BlackBerry 10"
            textStyle.base: SystemDefaults.TextStyles.BodyText
            textStyle.color: Color.Gray
            topMargin: 10
        }
        Label {
            text: "server: " + (ha.loggedIn ? ha.loginUrl : "(not signed in)")
            textStyle.base: SystemDefaults.TextStyles.BodyText
            textStyle.color: Color.Gray
            topMargin: 10
        }
    }
}
