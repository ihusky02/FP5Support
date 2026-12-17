import QtQuick 2.6
import QtQuick.Window 2.1
import Sailfish.Silica 1.0
import Sailfish.Lipstick 1.0
import io.thp.pyotherside 1.5

ApplicationWindow {
    id: appRoot

    cover: undefined
    allowedOrientations: Orientation.Portrait
    _defaultPageOrientations: Orientation.Portrait
    _proxyWindow: callDialog

    property string callState: "ringing" // "ringing" | "active" | "ended"
    property string callKey: ""
    property string callPkg: "com.whatsapp"
    property string appName: "WhatsApp"
    property string callerName: "WhatsApp"
    property string subtitleText: ""
    property bool isVideo: false
    property bool canAnswer: true
    property bool canDecline: true
    property bool canHangup: false
    property bool actionBusy: false
    property int activeSeconds: 0
    property bool quitting: false
    property string uiLang: Qt.locale().name.slice(0, 2).toLowerCase()

    function trCall(key) {
        var dict = {
            "video": {
                "pl": "Połączenie wideo", "de": "Videoanruf", "fr": "Appel vidéo",
                "es": "Videollamada", "it": "Videochiamata", "cs": "Videohovor",
                "fi": "Videopuhelu", "sv": "Videosamtal", "nl": "Videogesprek",
                "en": "Video call"
            },
            "voice": {
                "pl": "Połączenie głosowe", "de": "Sprachanruf", "fr": "Appel vocal",
                "es": "Llamada de voz", "it": "Chiamata vocale", "cs": "Hlasový hovor",
                "fi": "Äänipuhelu", "sv": "Röstsamtal", "nl": "Spraakoproep",
                "en": "Voice call"
            },
            "active": {
                "pl": "Trwa rozmowa", "de": "Anruf aktiv", "fr": "Appel en cours",
                "es": "En llamada", "it": "Chiamata in corso", "cs": "Probíhá hovor",
                "fi": "Puhelu käynnissä", "sv": "Samtal pågår", "nl": "In gesprek",
                "en": "In call"
            },
            "incoming": {
                "pl": "Połączenie przychodzące…", "de": "Eingehender Anruf…", "fr": "Appel entrant…",
                "es": "Llamada entrante…", "it": "Chiamata in arrivo…", "cs": "Příchozí hovor…",
                "fi": "Saapuva puhelu…", "sv": "Inkommande samtal…", "nl": "Inkomende oproep…",
                "en": "Incoming call…"
            },
            "decline": {
                "pl": "Odrzuć", "de": "Ablehnen", "fr": "Refuser",
                "es": "Rechazar", "it": "Rifiuta", "cs": "Odmítnout",
                "fi": "Hylkää", "sv": "Avvisa", "nl": "Weigeren",
                "en": "Decline"
            },
            "answer": {
                "pl": "Odbierz", "de": "Annehmen", "fr": "Répondre",
                "es": "Responder", "it": "Rispondi", "cs": "Přijmout",
                "fi": "Vastaa", "sv": "Svara", "nl": "Beantwoorden",
                "en": "Answer"
            },
            "hangup": {
                "pl": "Rozłącz", "de": "Auflegen", "fr": "Raccrocher",
                "es": "Colgar", "it": "Chiudi", "cs": "Zavěsit",
                "fi": "Lopeta", "sv": "Lägg på", "nl": "Ophangen",
                "en": "Hang up"
            }
        }
        var e = dict[key]
        if (!e) return key
        return e[uiLang] || e["en"]
    }

    function quitCleanly() {
        if (quitting) return
        quitting = true
        pollTimer.stop()
        callClockTimer.stop()
        ringWatchdog.stop()
        try {
            callDialog.lower()
            callDialog.close()
        } catch (e) {}
        Qt.quit()
    }

    function formatDuration(sec) {
        var m = Math.floor(sec / 60)
        var s = sec % 60
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s
    }

    function applyState(st) {
        if (!st || typeof st !== "object") return
        var ns = st.state ? String(st.state) : "ended"
        if (ns === "ended" || ns === "") {
            quitCleanly()
            return
        }
        if (ns === "active" && callState !== "active") {
            activeSeconds = 0
            actionBusy = false
            ringWatchdog.stop()
            callClockTimer.start()
        } else if (ns === "ringing" && callState !== "ringing") {
            callClockTimer.stop()
            ringWatchdog.restart()
        }
        callState = ns
        if (st.key !== undefined) callKey = String(st.key)
        if (st.pkg !== undefined) callPkg = String(st.pkg)
        if (st.app) appName = String(st.app)
        if (st.caller) callerName = String(st.caller)
        if (st.subtitle !== undefined) subtitleText = String(st.subtitle)
        isVideo = !!st.isVideo
        canAnswer = st.canAnswer !== false
        canDecline = st.canDecline !== false
        canHangup = !!st.canHangup

        if (st.close_overlay === true) {
            quitCleanly()
        }
    }

    function sendCallAction(act) {
        if (actionBusy || quitting) return
        actionBusy = true
        py.call("fp5_call_backend.send_action", [act, callKey], function(res) {
            actionBusy = false
            if (act === "decline" || act === "hangup") {
                quitCleanly()
            } else if (res && res.close_overlay) {
                quitCleanly()
            }
        })
    }

    // Hide the default sailfish-qml QQuickView surface so ONLY SystemDialogWindow.Call
    // appears on Lipstick's alarmLayer (over both Home Screen and Lock Screen).
    Connections {
        target: appRoot.Window.window || null
        ignoreUnknownSignals: true
        onVisibleChanged: {
            if (appRoot.Window.window && appRoot.Window.window.visible) {
                appRoot.Window.window.hide()
            }
        }
    }

    Component.onCompleted: {
        if (appRoot.Window.window) {
            appRoot.Window.window.hide()
        }
        callDialog.showFullScreen()
        callDialog.raise()
    }

    Python {
        id: py

        Component.onCompleted: {
            addImportPath(Qt.resolvedUrl("."))
            importModule("fp5_call_backend", function() {
                pollTimer.start()
                py.call("fp5_call_backend.read_state", [], function(st) {
                    applyState(st)
                })
            })
        }

        onError: {
            console.warn("[fp5-call-ui] Python error:", traceback)
        }
    }

    Timer {
        id: pollTimer
        interval: 350
        repeat: true
        running: false
        onTriggered: {
            if (quitting) return
            py.call("fp5_call_backend.read_state", [], function(st) {
                applyState(st)
            })
        }
    }

    Timer {
        id: callClockTimer
        interval: 1000
        repeat: true
        running: false
        onTriggered: activeSeconds += 1
    }

    Timer {
        id: ringWatchdog
        interval: 95000
        repeat: false
        running: true
        onTriggered: {
            if (callState === "ringing") {
                quitCleanly()
            }
        }
    }

    SystemDialogWindow {
        id: callDialog

        title: appRoot.appName + " Call"
        category: SystemDialogWindow.Call
        width: Screen.width
        height: Screen.height

        onClosing: {
            if (!appRoot.quitting) {
                appRoot.quitCleanly()
            }
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#F20B171E" }
                GradientStop { position: 0.55; color: "#F50D2228" }
                GradientStop { position: 1.0; color: "#FA071015" }
            }

            // Top status badge
            Column {
                id: topHeader
                anchors {
                    top: parent.top
                    topMargin: Theme.itemSizeLarge * 1.4
                    left: parent.left
                    right: parent.right
                    leftMargin: Theme.horizontalPageMargin
                    rightMargin: Theme.horizontalPageMargin
                }
                spacing: Theme.paddingMedium

                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: {
                        var kind = appRoot.isVideo ? appRoot.trCall("video") : appRoot.trCall("voice")
                        if (appRoot.callState === "active") {
                            return appRoot.appName + " • " + appRoot.trCall("active")
                        }
                        return appRoot.appName + " • " + kind
                    }
                    font.pixelSize: Theme.fontSizeMedium
                    color: "#25D366"
                    font.bold: true
                }

                // Pulsing avatar / call emblem
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.itemSizeHuge * 1.6
                    height: width

                    Rectangle {
                        id: pulseOuter
                        anchors.centerIn: parent
                        width: parent.width
                        height: width
                        radius: width / 2
                        color: "transparent"
                        border.width: 3
                        border.color: appRoot.callState === "active" ? "#4025D366" : "#6625D366"
                        visible: appRoot.callState === "ringing"

                        SequentialAnimation on scale {
                            running: appRoot.callState === "ringing" && !appRoot.quitting
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.78; to: 1.08; duration: 1100; easing.type: Easing.OutCubic }
                            NumberAnimation { from: 1.08; to: 0.78; duration: 1100; easing.type: Easing.InCubic }
                        }
                        SequentialAnimation on opacity {
                            running: appRoot.callState === "ringing" && !appRoot.quitting
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.85; to: 0.15; duration: 1100 }
                            NumberAnimation { from: 0.15; to: 0.85; duration: 1100 }
                        }
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width * 0.72
                        height: width
                        radius: width / 2
                        color: "#2625D366"
                        border.width: 2
                        border.color: "#AA25D366"

                        Label {
                            anchors.centerIn: parent
                            text: appRoot.callerName.length > 0
                                  ? appRoot.callerName.charAt(0).toUpperCase()
                                  : "W"
                            font.pixelSize: Theme.fontSizeHuge * 1.2
                            font.bold: true
                            color: "#FFFFFF"
                        }
                    }
                }

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: appRoot.callerName
                    font.pixelSize: Theme.fontSizeExtraLarge
                    font.bold: true
                    color: "#FFFFFF"
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: appRoot.callState === "active"
                          ? appRoot.formatDuration(appRoot.activeSeconds)
                          : (appRoot.subtitleText.length > 0 ? appRoot.subtitleText : appRoot.trCall("incoming"))
                    font.pixelSize: Theme.fontSizeLarge
                    color: appRoot.callState === "active" ? "#25D366" : "#CCFFFFFF"
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }

            // Bottom action buttons (Ringing: Decline + Answer; Active on Lockscreen: Hangup)
            Item {
                id: controlsBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    bottomMargin: Theme.itemSizeLarge * 1.2
                    leftMargin: Theme.horizontalPageMargin * 1.5
                    rightMargin: Theme.horizontalPageMargin * 1.5
                }
                height: Theme.itemSizeHuge * 1.35

                // RINGING CONTROLS
                Row {
                    visible: appRoot.callState === "ringing"
                    anchors.centerIn: parent
                    spacing: Math.min(parent.width * 0.24, Theme.itemSizeHuge * 1.4)

                    // DECLINE BUTTON
                    Column {
                        spacing: Theme.paddingMedium
                        anchors.verticalCenter: parent.verticalCenter

                        Rectangle {
                            id: declineBtn
                            width: Theme.itemSizeHuge * 0.92
                            height: width
                            radius: width / 2
                            color: declineMouse.pressed ? "#B71C1C" : "#E53935"
                            opacity: appRoot.actionBusy ? 0.5 : 1.0
                            scale: declineMouse.pressed ? 0.93 : 1.0
                            Behavior on scale { NumberAnimation { duration: 90 } }

                            Image {
                                anchors.centerIn: parent
                                width: Theme.iconSizeLarge
                                height: width
                                source: "image://theme/icon-m-dismiss?#FFFFFF"
                            }

                            MouseArea {
                                id: declineMouse
                                anchors.fill: parent
                                enabled: !appRoot.actionBusy
                                onClicked: appRoot.sendCallAction("decline")
                            }
                        }

                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: appRoot.trCall("decline")
                            font.pixelSize: Theme.fontSizeMedium
                            color: "#EEFFFFFF"
                        }
                    }

                    // ANSWER BUTTON
                    Column {
                        spacing: Theme.paddingMedium
                        anchors.verticalCenter: parent.verticalCenter

                        Rectangle {
                            id: answerBtn
                            width: Theme.itemSizeHuge * 0.92
                            height: width
                            radius: width / 2
                            color: answerMouse.pressed ? "#1B8E46" : "#25D366"
                            opacity: appRoot.actionBusy ? 0.5 : 1.0
                            scale: answerMouse.pressed ? 0.93 : 1.0
                            Behavior on scale { NumberAnimation { duration: 90 } }

                            Image {
                                anchors.centerIn: parent
                                width: Theme.iconSizeLarge
                                height: width
                                source: "image://theme/icon-m-answer?#FFFFFF"
                            }

                            MouseArea {
                                id: answerMouse
                                anchors.fill: parent
                                enabled: !appRoot.actionBusy
                                onClicked: appRoot.sendCallAction("answer")
                            }
                        }

                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: appRoot.trCall("answer")
                            font.pixelSize: Theme.fontSizeMedium
                            color: "#EEFFFFFF"
                        }
                    }
                }

                // ACTIVE CALL CONTROLS (shown when answered from Lock Screen)
                Column {
                    visible: appRoot.callState === "active"
                    anchors.centerIn: parent
                    spacing: Theme.paddingMedium

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.itemSizeHuge * 0.92
                        height: width
                        radius: width / 2
                        color: hangupMouse.pressed ? "#B71C1C" : "#E53935"
                        opacity: appRoot.actionBusy ? 0.5 : 1.0
                        scale: hangupMouse.pressed ? 0.93 : 1.0
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        Image {
                            anchors.centerIn: parent
                            width: Theme.iconSizeLarge
                            height: width
                            source: "image://theme/icon-system-end-call?#FFFFFF"
                        }

                        MouseArea {
                            id: hangupMouse
                            anchors.fill: parent
                            enabled: !appRoot.actionBusy
                            onClicked: appRoot.sendCallAction("hangup")
                        }
                    }

                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: appRoot.trCall("hangup")
                        font.pixelSize: Theme.fontSizeMedium
                        color: "#EEFFFFFF"
                    }
                }
            }
        }
    }
}
