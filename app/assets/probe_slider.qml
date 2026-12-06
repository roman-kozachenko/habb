import bb.cascades 1.2

// Probe: Slider — value (on release) vs immediateValue (while dragging),
// both watched through bindings.
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "Slider (release = value, drag = immediate)"
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
    Slider {
        id: probeSlider
        fromValue: 0
        toValue: 100
        value: 40
    }
    Label {
        text: "value=" + probeSlider.value + "  immediate=" + probeSlider.immediateValue
        textStyle.base: SystemDefaults.TextStyles.SmallText
    }
}
