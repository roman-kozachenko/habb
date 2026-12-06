import bb.cascades 1.2

// Probe verdict: SystemToast does not work in this runtime — the QML type
// does not exist ("SystemToast is not a type") and the C++ SystemToast::show()
// crashes the app (confirmed on device, step 0). Error feedback will be an
// in-app banner instead (step 1, C7 of the review).
Container {
    layout: StackLayout {
    }
    topMargin: 20
    Label {
        text: "SystemToast: NOT USABLE in this runtime (crashes)."
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Red
    }
    Label {
        text: "Errors will be shown in an in-app banner (step 1)."
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.Gray
    }
}
