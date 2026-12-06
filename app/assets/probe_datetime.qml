import bb.cascades 1.2

// Probe: DateTimePicker in date mode; the chosen date shown through binding.
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "DateTimePicker (date)"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    DateTimePicker {
        id: probeDate
        mode: DateTimePickerMode.Date
        title: "Due date"
    }
    Label {
        text: "value=" + Qt.formatDate(probeDate.value, "yyyy-MM-dd")
        textStyle.base: SystemDefaults.TextStyles.SmallText
    }
}
