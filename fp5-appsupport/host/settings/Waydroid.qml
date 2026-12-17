import QtQuick 2.0
import Sailfish.Silica 1.0
import Nemo.DBus 2.0
import QtQml 2.2
import io.thp.pyotherside 1.5

Page {
    id: root

    property bool serviceRunning
    property bool waydroidAutostart
    property bool ready: false
    property string serviceStatus: serviceRunning ? "active" : "inactive"
    property string serviceName: "waydroid-session.service"

    property bool btBridgeReady: false
    property bool btBridgeAvailable: false
    property bool btSwitching: false
    property bool btSyncing: false
    property string btMode: "shared"
    property bool btPowered: false
    property string btAdapterMac: ""
    property bool androidMediaControl: true
    property bool appsLoading: false
    property bool appsAvailable: true

    ListModel {
        id: androidAppsModel
    }

    function loadUserApps() {
        if (!btBridgeReady) return
        appsLoading = true
        fp5Py.call("fp5_bt_settings.list_user_apps", [], function(res) {
            appsLoading = false
            androidAppsModel.clear()
            if (!res || !res.ok) {
                appsAvailable = false
                return
            }
            appsAvailable = true
            var list = res.apps || []
            for (var i = 0; i < list.length; i++) {
                var a = list[i]
                androidAppsModel.append({
                    "pkg": String(a.pkg || ""),
                    "name": String(a.name || a.pkg || ""),
                    "icon": String(a.icon || ""),
                    "notifEnabled": !!a.enabled
                })
            }
        })
    }

    function applyBtStatus(st) {
        if (!st) return
        btSyncing = true
        btBridgeAvailable = !!st.bridgeAvailable
        btSwitching = !!st.switching
        btMode = st.mode ? st.mode : "shared"
        btPowered = !!st.powered
        btAdapterMac = st.adapterMac ? st.adapterMac : ""
        if (st.androidMediaControl !== undefined) {
            androidMediaControl = !!st.androidMediaControl
        }
        btModeCombo.currentIndex = (btMode === "android") ? 1 : 0
        btSyncing = false
    }

    Python {
        id: fp5Py
        Component.onCompleted: {
            addImportPath("/usr/share/waydroid/settings")
            setHandler("btStatusChanged", function(st) {
                root.applyBtStatus(st)
            })
            importModule("fp5_bt_settings", function() {
                root.btBridgeReady = true
                call("fp5_bt_settings.get_status", [], function(st) {
                    root.applyBtStatus(st)
                })
                root.loadUserApps()
            })
        }
        onError: {
            console.log("FP5 BT settings backend error:", traceback)
        }
    }

    DBusInterface {
        id: waydroidSessionService

        bus: DBus.SessionBus
        service: "org.freedesktop.systemd1"
        iface: "org.freedesktop.systemd1.Unit"
        signalsEnabled: true

        function updateProperties() {
            if (path !== "") {
                var s = waydroidSessionService.getProperty("ActiveState")
                root.serviceRunning = (s === "active")
            } else {
                root.serviceRunning = false
            }
        }
        onPathChanged: updateProperties()
    }

    DBusInterface {
        id: manager

        bus: DBus.SessionBus
        service: "org.freedesktop.systemd1"
        path: "/org/freedesktop/systemd1"
        iface: "org.freedesktop.systemd1.Manager"
        signalsEnabled: true

        signal unitNew(string name)
        signal unitFilesChanged()

        onUnitFilesChanged: {
            updateAutostart()
        }

        Component.onCompleted: {
            updatePath()
            updateAutostart()
        }
        function updateAutostart() {
            manager.typedCall("GetUnitFileState", [{"type": "s", "value": serviceName}],
                              function(state) {
                                  if (state !== "disabled" && state !== "invalid") {
                                      root.waydroidAutostart = true
                                  } else {
                                      root.waydroidAutostart = false
                                      root.serviceRunning = false
                                  }
                              },
                              function() {
                                  root.waydroidAutostart = false
                                  root.serviceRunning = false
                              })
        }

        function setAutostart(isAutostart) {
            if (isAutostart)
                enableWaydroidUnit()
            else
                disableWaydroidUnit()
        }

        function enableWaydroidUnit() {
            manager.typedCall("EnableUnitFiles", [{"type": "as", "value": [serviceName]},
                                                  {"type": "b", "value": false},
                                                  {"type": "b", "value": false}],
                              function() {
                                  root.waydroidAutostart = true
                              },
                              function() {
                                  console.log("Enabling error")
                              })
        }

        function disableWaydroidUnit() {
            manager.typedCall("DisableUnitFiles", [{"type": "as", "value": [serviceName]},
                                                   {"type": "b", "value": false}],
                              function() {
                                  root.waydroidAutostart = false
                              },
                              function() {
                                  console.log("Disabling error")
                              })
        }

        function startWaydroidUnit() {
            manager.typedCall("StartUnit", [{"type": "s", "value": serviceName},
                                            {"type": "s", "value": "fail"}],
                              function() {
                                  waydroidSessionService.updateProperties()
                                  runningUpdateTimer.start()
                              },
                              function() {
                                  console.log("job started failure")
                              })
        }

        function stopWaydroidUnit() {
            manager.typedCall("StopUnit", [{"type": "s", "value": serviceName},
                                           {"type": "s", "value": "replace"}],
                              function() {
                                  waydroidSessionService.updateProperties()
                                  runningUpdateTimer.start()
                              },
                              function() {
                                  console.log("job stopped failure")
                              })
        }

        function updatePath() {
            manager.typedCall("LoadUnit", [{"type": "s", "value": serviceName}])
            manager.typedCall("GetUnit", [{"type": "s", "value": serviceName}], function(unit) {
                waydroidSessionService.path = unit
            }, function() {
                waydroidSessionService.path = ""
            })
        }
    }

    Timer {
        id: runningUpdateTimer
        interval: 2000
        running: root.status === PageStatus.Active
        repeat: true
        onTriggered: {
            manager.updatePath()
            waydroidSessionService.updateProperties()
            if (root.btBridgeReady && !root.btSwitching) {
                fp5Py.call("fp5_bt_settings.get_status", [], function(st) {
                    root.applyBtStatus(st)
                })
            }
        }
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge
        width: parent.width

        VerticalScrollDecorator {}

        Column {
            id: content
            width: parent.width

            PageHeader {
                id: header
                title: qsTr("Waydroid settings")
            }

            TextSwitch {
                id: autostart
                text: qsTr("Start Waydroid session on bootup")
                description: qsTr("When this is off, you won't have access to android applications")
                enabled: root.ready
                automaticCheck: false
                checked: root.waydroidAutostart
                onClicked: {
                    manager.setAutostart(!checked)
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: qsTr("Start/stop Waydroid session daemon.")
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
            }

            Label {
                id: waydroidSystemdStatus
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: qsTr("Waydroid session current status") + " - " + root.serviceStatus
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
            }

            Item {
                width: 1
                height: Theme.paddingLarge
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.paddingLarge

                Button {
                    enabled: root.ready && (!root.serviceRunning)
                    text: qsTr("Start daemon")
                    width: (content.width - 2 * Theme.horizontalPageMargin - parent.spacing) / 2
                    onClicked: manager.startWaydroidUnit()
                }

                Button {
                    enabled: root.ready && (root.serviceRunning)
                    text: qsTr("Stop daemon")
                    width: (content.width - 2 * Theme.horizontalPageMargin - parent.spacing) / 2
                    onClicked: manager.stopWaydroidUnit()
                }
            }

            // --- FP5-AppSupport Bluetooth & Media Bridge Controls ---
            SectionHeader {
                text: "Bluetooth & Media (FP5-AppSupport)"
            }

            ComboBox {
                id: btModeCombo
                width: parent.width
                label: "Bluetooth mode"
                enabled: root.btBridgeReady && root.btBridgeAvailable && !root.btSwitching
                description: (root.btMode === "android")
                             ? "Exclusive hardware Bluetooth 5.2 / BLE for Android apps (Zepp, smartwatches). Sailfish OS BlueZ is paused."
                             : "Sailfish OS owns Bluetooth (headphones, Buds3 Pro, Amazfish, Android media AVRCP)."
                menu: ContextMenu {
                    MenuItem {
                        text: "Sailfish OS (Shared)"
                        onClicked: {
                            if (!root.btSyncing && root.btMode !== "shared") {
                                root.btSwitching = true
                                fp5Py.call("fp5_bt_settings.set_bt_mode", ["sailfish"], function() {})
                            }
                        }
                    }
                    MenuItem {
                        text: "Android (Bluetooth 5.2 / BLE)"
                        onClicked: {
                            if (!root.btSyncing && root.btMode !== "android") {
                                root.btSwitching = true
                                fp5Py.call("fp5_bt_settings.set_bt_mode", ["android"], function() {})
                            }
                        }
                    }
                }
            }

            Row {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.ExtraSmall
                    running: root.btSwitching
                    visible: root.btSwitching
                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width - (root.btSwitching ? Theme.iconSizeExtraSmall + Theme.paddingMedium : 0)
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: root.btBridgeAvailable ? Theme.secondaryHighlightColor : Theme.errorColor
                    text: {
                        if (!root.btBridgeReady) return "Connecting to FP5 Bluetooth bridge..."
                        if (!root.btBridgeAvailable) return "FP5 Bluetooth bridge (fp5-appsupport-btd) is not running."
                        if (root.btSwitching) return "Switching Bluetooth radio ownership..."
                        var modeStr = (root.btMode === "android") ? "Android (Exclusive HCI)" : "Sailfish OS (Shared)"
                        var pwrStr = root.btPowered ? "Radio ON" : "Radio OFF"
                        var macStr = root.btAdapterMac.length > 0 ? (" • " + root.btAdapterMac) : ""
                        return "Active: " + modeStr + " • " + pwrStr + macStr
                    }
                }
            }

            Item {
                width: 1
                height: Theme.paddingMedium
            }

            TextSwitch {
                id: mediaBridgeSwitch
                text: "Control Android media from headphones"
                description: "Route Bluetooth headphone buttons (AVRCP) & Sailfish lockscreen controls to YouTube Music, Spotify, and Android apps"
                enabled: root.btBridgeReady
                automaticCheck: false
                checked: root.androidMediaControl
                onClicked: {
                    fp5Py.call("fp5_bt_settings.set_android_media_control", [!checked], function(st) {
                        root.applyBtStatus(st)
                    })
                }
            }

            // --- Per-App Android Notifications ("Aplikacje") ---
            SectionHeader {
                text: "Aplikacje"
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: "Powiadomienia aplikacji zainstalowanych przez użytkownika (kółko podświetlone = włączone, szare = wyłączone)."
            }

            Item {
                width: 1
                height: Theme.paddingSmall
            }

            Row {
                visible: root.appsLoading
                x: Theme.horizontalPageMargin
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.Small
                    running: root.appsLoading
                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    text: "Wczytywanie listy aplikacji..."
                    font.pixelSize: Theme.fontSizeSmall
                    color: Theme.secondaryColor
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Label {
                visible: !root.appsLoading && androidAppsModel.count === 0
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: root.appsAvailable
                      ? "Brak zainstalowanych aplikacji użytkownika (uruchom Waydroid, aby odświeżyć)."
                      : "Usługa powiadomień (fp5-appsupport-notifd) nie odpowiada."
            }

            Repeater {
                model: androidAppsModel

                delegate: BackgroundItem {
                    id: appRow
                    width: content.width
                    height: Theme.itemSizeMedium

                    onClicked: {
                        var idx = index
                        var targetPkg = model.pkg
                        var nextVal = !model.notifEnabled
                        androidAppsModel.setProperty(idx, "notifEnabled", nextVal)
                        fp5Py.call("fp5_bt_settings.set_app_notifications", [targetPkg, nextVal], function(res) {
                            if (!res || !res.ok) {
                                androidAppsModel.setProperty(idx, "notifEnabled", !nextVal)
                            }
                        })
                    }

                    Row {
                        anchors {
                            left: parent.left
                            right: parent.right
                            verticalCenter: parent.verticalCenter
                            leftMargin: Theme.horizontalPageMargin
                            rightMargin: Theme.horizontalPageMargin
                        }
                        spacing: Theme.paddingMedium

                        // Left notification toggle circle: glowing highlight when enabled, dimmed grey when disabled
                        Item {
                            width: Theme.iconSizeSmall
                            height: Theme.iconSizeSmall
                            anchors.verticalCenter: parent.verticalCenter

                            // Subtle outer glow when enabled
                            Rectangle {
                                anchors.centerIn: parent
                                width: parent.width
                                height: width
                                radius: width / 2
                                color: model.notifEnabled
                                       ? Theme.rgba(Theme.highlightColor, 0.28)
                                       : "#18808080"
                                border.width: 2
                                border.color: model.notifEnabled
                                              ? Theme.highlightColor
                                              : "#557A7A7A"

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: parent.width * 0.52
                                    height: width
                                    radius: width / 2
                                    color: model.notifEnabled
                                           ? Theme.highlightColor
                                           : "#447A7A7A"
                                    opacity: model.notifEnabled ? 1.0 : 0.45
                                }
                            }
                        }

                        // Optional Android app icon
                        Image {
                            visible: model.icon.length > 0
                            width: Theme.iconSizeMedium * 0.72
                            height: width
                            source: model.icon.length > 0 ? ("file://" + model.icon) : ""
                            sourceSize.width: width
                            sourceSize.height: height
                            smooth: true
                            opacity: model.notifEnabled ? 1.0 : 0.45
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Label {
                            width: parent.width
                                   - Theme.iconSizeSmall
                                   - (model.icon.length > 0 ? (Theme.iconSizeMedium * 0.72 + Theme.paddingMedium) : 0)
                                   - statusLbl.implicitWidth
                                   - Theme.paddingMedium * 2
                            text: model.name
                            truncationMode: TruncationMode.Fade
                            font.pixelSize: Theme.fontSizeMedium
                            color: model.notifEnabled
                                   ? (appRow.highlighted ? Theme.highlightColor : Theme.primaryColor)
                                   : Theme.rgba(Theme.secondaryColor, 0.55)
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Label {
                            id: statusLbl
                            text: model.notifEnabled ? "Włączone" : "Wyłączone"
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: model.notifEnabled ? Theme.highlightColor : Theme.rgba(Theme.secondaryColor, 0.45)
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        ready = true
        manager.call("Reload")
    }
}
