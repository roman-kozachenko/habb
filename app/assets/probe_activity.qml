import bb.cascades 1.2

// Probe: ActivityIndicator (0 string hits in the device lib — expect
// this section to fail; then BusyIndicator or a Label fallback is used).
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "ActivityIndicator"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    ActivityIndicator {
        id: probeActivity
        preferredWidth: 60
        preferredHeight: 60
        onCreationCompleted: {
            probeActivity.start();
        }
    }
}
