import bb.cascades 1.2

// Probe: DropDown — options and selected option through bindings.
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "DropDown"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    DropDown {
        id: probeDrop
        title: "Choose one"
        Option {
            text: "Alpha"
            description: "first option"
        }
        Option {
            text: "Beta"
            description: "second option"
            selected: true
        }
    }
    Label {
        text: "selected=" + (probeDrop.selectedOption ? probeDrop.selectedOption.text : "none")
        textStyle.base: SystemDefaults.TextStyles.SmallText
    }
}
