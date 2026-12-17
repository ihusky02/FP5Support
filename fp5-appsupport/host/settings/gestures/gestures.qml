/*
 * Copyright (c) 2013 - 2022 Jolla Ltd.
 * Copyright (c) 2019 Open Mobile Platform LLC.
 *
 * License: Proprietary
 * Extended with native hardware Double-Tap to Wake toggle for Fairphone 5.
 */

import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.settings 1.0
import com.jolla.settings.system 1.0
import org.nemomobile.systemsettings 1.0
import Nemo.Configuration 1.0
import org.nemomobile.lipstick 0.1

Page {
    id: page

    readonly property bool hasOrientationSensor: (deviceInfo.hasFeature(DeviceInfo.FeatureAccelerationSensor)
                                                  || deviceInfo.hasFeature(DeviceInfo.FeatureGyroSensor))
    readonly property bool flipoverGestureSupported: hasOrientationSensor
    readonly property string uiLang: Qt.locale().name.slice(0, 2).toLowerCase()
    readonly property var dt2wDict: ({
        "section": {
            "pl": "Wybudzanie ekranu", "de": "Bildschirm aufwecken", "fr": "Réveil de l'écran",
            "es": "Activación de pantalla", "it": "Risveglio schermo", "cs": "Probuzení obrazovky",
            "fi": "Näytön herätys", "sv": "Väckning av skärm", "nl": "Scherm wekken", "en": "Screen wakeup"
        },
        "title": {
            "pl": "Wybudzanie podwójnym dotknięciem", "de": "Durch Doppeltippen aufwecken",
            "fr": "Appuyer deux fois pour réveiller", "es": "Doble toque para encender",
            "it": "Doppio tocco per riattivare", "cs": "Probuzení dvojitým klepnutím",
            "fi": "Herätä kaksoisnapautuksella", "sv": "Dubbeltryck för att väcka",
            "nl": "Dubbeltikken om te wekken", "en": "Double-tap to wake"
        },
        "desc": {
            "pl": "Dwukrotnie dotknij wygaszony ekran, aby go wybudzić (z ochroną czujnika zbliżeniowego w kieszeni)",
            "de": "Zweimal auf den ausgeschalteten Bildschirm tippen zum Aufwecken (mit Näherungssensor-Schutz)",
            "fr": "Appuyez deux fois sur l'écran éteint pour le réveiller (protégé par le capteur de proximité)",
            "es": "Toca dos veces la pantalla apagada para despertarla (con protección de bolsillo)",
            "it": "Tocca due volte lo schermo spento per riattivarlo (protetto dal sensore di prossimità)",
            "cs": "Dvojitým klepnutím na zhasnutou obrazovku ji probudíte (s ochranou v kapse)",
            "fi": "Herätä sammutettu näyttö kaksoisnapauttamalla (läheisyystunnistimen suojauksella)",
            "sv": "Dubbeltryck på släckt skärm för att väcka den (med närhetssensorskydd)",
            "nl": "Tik tweemaal op het uitgeschakelde scherm om het te wekken (met nabijheidsbescherming)",
            "en": "Double-tap the turned-off display to wake it up (with pocket proximity protection)"
        }
    })

    function trDt2w(key) {
        var entry = dt2wDict[key]
        if (!entry) return ""
        return entry[uiLang] || entry["en"]
    }

    SilicaFlickable {

        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge

        Column {
            id: content

            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                //% "Gestures"
                title: qsTrId("settings_display-he-gestures")
            }

            SectionHeader {
                text: page.trDt2w("section")
            }

            TextSwitch {
                id: doubleTapWakeSwitch
                automaticCheck: false
                checked: displaySettings.doubleTapMode !== DisplaySettings.DoubleTapWakeupNever
                text: page.trDt2w("title")
                description: page.trDt2w("desc")
                onClicked: {
                    displaySettings.doubleTapMode = checked
                        ? DisplaySettings.DoubleTapWakeupNever
                        : DisplaySettings.DoubleTapWakeupNoProximity
                }
            }

            SectionHeader {
                //% "Edge swipes"
                text: qsTrId("settings_shortcuts-la-edge_swipes")
            }

            TextSwitch {
                automaticCheck: false
                checked: desktopSettings.left_peek_to_events
                //% "Quick Events access"
                text: qsTrId("settings_display-la-left_peek_at_events")
                //% "A left edge swipe always goes to Events instead of Home"
                description: qsTrId("settings_shortcuts-la-left_peek_at_events_hint")
                onClicked: desktopSettings.left_peek_to_events = !desktopSettings.left_peek_to_events
            }

            TextSwitch {
                automaticCheck: false
                checked: desktopSettings.lock_screen_camera
                //% "Quick access to Camera"
                text: qsTrId("settings_display-la-quick_access_to_camera")
                //% "A bottom edge swipe opens the Camera app from the lock screen"
                description: qsTrId("settings_shortcuts-la-quick_access_to_camera_hint")
                onClicked: desktopSettings.lock_screen_camera = !desktopSettings.lock_screen_camera
            }

            SectionHeader {
                visible: flipoverGestureSupported
                //% "Sensor gestures"
                text: qsTrId("settings_shortcuts-la-sensor_gestures")
            }

            TextSwitch {
                visible: flipoverGestureSupported
                automaticCheck: false
                checked: displaySettings.flipoverGestureEnabled
                //% "Flip to silence calls and alarms"
                text: qsTrId("settings_display-la-flip_to_silence")
                onClicked: displaySettings.flipoverGestureEnabled = !displaySettings.flipoverGestureEnabled

                //% "Turn the device face down to mute incoming call ringtones and alarm alerts"
                description: qsTrId("settings_display-la-flip_to_silence_description")
            }

            SectionHeader {
                //% "Hints and tips"
                text: qsTrId("settings_shortcuts-he-hints_and_tips")
            }

            ListItem {
                id: hintsItem

                contentHeight: hintsSwitch.height + Theme.paddingMedium
                TextSwitch {
                    id: hintsSwitch

                    //% "Show hints and tips"
                    text: qsTrId("settings_shortcuts-la-show_hints_and_tips")
                    //% "Animated hints are often played when you use an app or a feature for the first time"
                    description: qsTrId("settings_shortcuts-la-animated_hints_first_time")
                    automaticCheck: false
                    checked: hintsEnabled.value
                    onClicked: hintsEnabled.value = !hintsEnabled.value
                    onPressAndHold: hintsItem.openMenu()
                }

                ConfigurationValue {
                    id: hintsEnabled

                    key: "/desktop/sailfish/silica/hints_enabled"
                    defaultValue: true
                }

                menu: Component {
                    ContextMenu {
                        MenuItem {
                            //% "Reset hints"
                            text: qsTrId("settings_shortcuts-me-reset_hints")
                            onDelayedClick: hintReset.reset()
                        }
                    }
                }

                ConfigurationValue {
                    id: hintReset

                    function reset() {
                        for (var i = 0; i < hints.length; i++) {
                            key = hints[i]
                            value = 0
                        }
                        //% "Resetting some hints may require a reboot"
                        Notices.show(qsTrId("settings_shortcuts-la-reseting_may_require_reboot"))
                    }

                    property var hints: [
                        // JB#46278: Restructure hint keys so reseting is easier
                        "/desktop/lipstick-jolla-home/close_all_apps_hint_count",
                        "/desktop/sailfish/hints/close_app_hint_count",
                        "/desktop/sailfish/hints/coordination_state",
                        "/desktop/sailfish/hints/return_to_home_hint_count",
                        "/desktop/sailfish/hints/remorse_swipe_hint_count",
                        "/desktop/sailfish/hints/remorse_disappear_hint_count",
                        "/sailfish/accounts/settings_autosave_hint_count",
                        "/sailfish/calculator/scientific_calculator_hint_count",
                        "/sailfish/calendar/change_month_hint_count",
                        "/sailfish/camera/camera_mode_hint_count",
                        "/sailfish/camera/camera_roll_hint_count",
                        "/sailfish/email/folder_access_hint_count",
                        "/sailfish/gallery/vertical_page_back_hint",
                        "/sailfish/maps/explore_map_hint_count",
                        "/sailfish/messages/access_contact_card_hint_count",
                        "/sailfish/store/categories_attached_page_hint_count",
                        "/sailfish/store/download_upgrade_hint_count",
                        "/sailfish/text_input/switch_keyboard_hint_count",
                        "/sailfish/text_input/close_keyboard_hint_count",
                        "/sailfish/text_input/close_keyboard_hint_date",
                        "/sailfish/voicecall/incoming_call_hint_count",
                        "/sailfish/weather/pull_down_to_add_another_location_hint_count",
                        "/desktop/lipstick-jolla-home/pinned_launcher_hint_count"
                    ]
                }
            }
        }
    }

    ConfigurationGroup {
        id: desktopSettings

        path: "/desktop/lipstick-jolla-home"

        property bool left_peek_to_events: false
        property bool lock_screen_camera: true
    }

    DisplaySettings { id: displaySettings }

    DeviceInfo { id: deviceInfo }
}
