import bb.cascades 1.2

// Probe: pushed page — proves NavigationPane built from C++ accepts push().
Page {
    titleBar: TitleBar {
        title: "Pushed"
    }
    Container {
        topPadding: 20
        leftPadding: 20
        rightPadding: 20
        Label {
            text: "NavigationPane.push() works: this page was created in C++ and pushed onto a NavigationPane used as Tab content."
            multiline: true
        }
    }
}
