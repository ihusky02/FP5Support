/*
 * Copyright (C) 2018 Jolla Ltd.
 * Hourly battery usage chart & Top 5 process impact extension for Fairphone 5 Sailfish OS.
 */
import QtQuick 2.0
import Sailfish.Silica 1.0
import org.nemomobile.systemsettings 1.0
import io.thp.pyotherside 1.5

Page {
    id: root

    // TODO: This list should be queried from mce. The related setting
    // is /system/osso/dsm/energymanagement/possible_psm_thresholds
    readonly property var thresholdOptions: [-1, 5, 10, 15, 20]

    readonly property int effectivePowerSaveModeThreshold: displaySettings.powerSaveModeEnabled
                                                           ? displaySettings.powerSaveModeThreshold : -1

    readonly property var chargingModeOptions: [BatteryStatus.EnableCharging,
                                                //BatteryStatus.DisableCharging,
                                                BatteryStatus.ApplyChargingThresholds,
                                                //BatteryStatus.ApplyChargingThresholdsAfterFull,
                                               ]
    property alias chargingThresholdsSupported: batteryStatus.chargingSuspendendable
    readonly property var chargingThresholdOptions: [80, 90]
    readonly property int chargingThresholdDelta: 3
    readonly property bool chargingThresholdsAreValid: batteryStatus.chargeEnableLimit < batteryStatus.chargeDisableLimit
    readonly property bool chargingThresholdsAreSimple: batteryStatus.chargeEnableLimit + chargingThresholdDelta == batteryStatus.chargeDisableLimit
    readonly property bool chargingThresholdsAreRelevant: batteryStatus.chargingMode == BatteryStatus.ApplyChargingThresholds
                                                          || batteryStatus.chargingMode == BatteryStatus.ApplyChargingThresholdsAfterFull
    readonly property bool forcedChargingIsRelevant: batteryStatus.chargerStatus == BatteryStatus.Connected
                                                     && batteryStatus.status != BatteryStatus.Full
                                                     && batteryStatus.chargingMode != BatteryStatus.EnableCharging
    property alias forcedChargingIsActive: batteryStatus.chargingForced

    // --- Hourly battery analytics & Top 5 processes state ---
    property bool statsReady: false
    property bool statsLoading: false
    property bool isPl: true
    property int liveCapacity: batteryStatus.chargePercentage
    property string liveStatus: ""
    property bool liveCharging: batteryStatus.chargerStatus == BatteryStatus.Connected
    property int liveCurrentMa: 0
    property real livePowerW: 0.0
    property real liveTempC: 0.0
    property int liveFullMah: 0
    property string liveUptime: ""
    property string statsUpdatedAt: ""
    property int recordedHours: 0
    property var hourlyBuckets: []
    property int selectedHourIndex: -1

    ListModel {
        id: topProcessesModel
    }

    function refreshBatteryStats() {
        if (!statsReady || statsLoading) return
        statsLoading = true
        batteryPy.call("fp5_battery_stats.get_battery_report", [24], function(rep) {
            statsLoading = false
            if (!rep || !rep.ok) return
            isPl = !!rep.pl
            liveCapacity = rep.capacity !== undefined ? rep.capacity : batteryStatus.chargePercentage
            liveStatus = String(rep.status || "")
            liveCharging = !!rep.charging
            liveCurrentMa = rep.currentMa !== undefined ? rep.currentMa : 0
            livePowerW = rep.powerW !== undefined ? rep.powerW : 0.0
            liveTempC = rep.tempC !== undefined ? rep.tempC : 0.0
            liveFullMah = rep.fullMah !== undefined ? rep.fullMah : 0
            liveUptime = String(rep.uptimeText || "")
            statsUpdatedAt = String(rep.updatedAt || "")
            recordedHours = rep.recordedHours !== undefined ? rep.recordedHours : 0
            hourlyBuckets = rep.hourly || []

            // Select the latest hour with data by default (or preserve valid selection)
            if (selectedHourIndex < 0 || selectedHourIndex >= hourlyBuckets.length) {
                selectedHourIndex = hourlyBuckets.length > 0 ? hourlyBuckets.length - 1 : -1
            }

            topProcessesModel.clear()
            var procs = rep.topProcesses || []
            for (var i = 0; i < procs.length && i < 5; i++) {
                var p = procs[i]
                topProcessesModel.append({
                    "rank": p.rank || (i + 1),
                    "name": String(p.name || ""),
                    "subtitle": String(p.subtitle || ""),
                    "platform": String(p.platform || ""),
                    "sharePct": Number(p.sharePct || 0),
                    "cpuTimeText": String(p.cpuTimeText || ""),
                    "liveCpuPct": Number(p.liveCpuPct || 0),
                    "rssMb": Number(p.rssMb || 0)
                })
            }
            hourlyChart.requestPaint()
        })
    }

    function selectedHourSummary() {
        if (!hourlyBuckets || hourlyBuckets.length === 0) {
            return isPl ? "Zbieranie danych baterii..." : "Collecting battery data..."
        }
        var idx = selectedHourIndex
        if (idx < 0 || idx >= hourlyBuckets.length) idx = hourlyBuckets.length - 1
        var b = hourlyBuckets[idx]
        if (!b || !b.hasData) {
            return (b ? b.rangeLabel + "  •  " : "")
                   + (isPl ? "Brak próbek z tej godziny" : "No samples for this hour")
        }
        var deltaStr = b.delta > 0 ? ("+" + b.delta + "%") : (b.delta + "%")
        var stateTxt = b.charging
                       ? (isPl ? "Ładowanie" : "Charging")
                       : (b.drain > 0 ? (isPl ? "Zużycie" : "Drain") : (isPl ? "Stabilnie" : "Steady"))
        return b.rangeLabel + "  •  " + b.startLevel + "% → " + b.endLevel + "% (" + deltaStr + ", " + stateTxt + ")"
    }

    Python {
        id: batteryPy
        Component.onCompleted: {
            addImportPath("/usr/share/jolla-settings/pages/battery")
            importModule("fp5_battery_stats", function() {
                root.statsReady = true
                root.refreshBatteryStats()
            })
        }
        onError: {
            root.statsLoading = false
            console.log("FP5 battery stats backend error:", traceback)
        }
    }

    onStatusChanged: {
        if (status === PageStatus.Active && statsReady) {
            refreshBatteryStats()
        }
    }

    function thresholdText(threshold) {
        if (threshold < 0 ) {
            //% "Not in use"
            return qsTrId("settings_battery-la-battery_saving_mode_not_in_use")
        }
        //% "Battery %1%"
        return qsTrId("settings_battery-la-battery_level").arg(Math.min(threshold, 100))
    }
    function setThreshold(threshold) {
        if (threshold < 0) {
            displaySettings.powerSaveModeEnabled = false
        } else {
            displaySettings.powerSaveModeThreshold = threshold
            displaySettings.powerSaveModeEnabled = true
        }
    }

    function chargingModeText(mode) {
        if (mode == BatteryStatus.EnableCharging) {
            //% "Normal"
            return qsTrId("settings_battery-la-charging_always_enabled")
        }
        if (mode == BatteryStatus.DisableCharging) {
            //% "Disabled"
            return qsTrId("settings_battery-la-charging_always_disabled")
        }
        if (mode == BatteryStatus.ApplyChargingThresholds) {
            //% "Apply thresholds"
            return qsTrId("settings_battery-la-charging_apply_thresholds")
        }
        if (mode == BatteryStatus.ApplyChargingThresholdsAfterFull) {
            //% "Charge to full, then apply thresholds"
            return qsTrId("settings_battery-la-charging_apply_thresholds_after_full")
        }
        //% "Unknown"
        return qsTrId("settings_battery-la-charging_unknown_mode")
    }
    function chargingModeDescription(mode) {
        if (mode == BatteryStatus.EnableCharging) {
            //% "Charge whenever a charger is connected"
            return qsTrId("settings_battery-la-charging_always_enabled_description")
        }
        if (mode == BatteryStatus.DisableCharging) {
            //% "Charge only when battery is close to empty"
            return qsTrId("settings_battery-la-charging_always_disabled_description")
        }
        if (mode == BatteryStatus.ApplyChargingThresholds
                || mode == BatteryStatus.ApplyChargingThresholdsAfterFull) {
            if (chargingThresholdsAreSimple) {
                //% "Stop charging at specified value"
                return qsTrId("settings_battery-la-charging_apply_thresholds_description_value")
            }
            //% "Keep battery level within specified range"
            return qsTrId("settings_battery-la-charging_apply_thresholds_description_range")
        }
        return ""
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge

        PullDownMenu {
            busy: root.statsLoading
            MenuItem {
                text: root.isPl ? "Odśwież statystyki baterii" : "Refresh battery stats"
                enabled: root.statsReady && !root.statsLoading
                onClicked: root.refreshBatteryStats()
            }
        }

        VerticalScrollDecorator {}

        Column {
            id: content

            width: parent.width

            PageHeader {
                //% "Battery"
                title: qsTrId("settings_system-he-battery")
                description: root.liveStatus.length > 0
                             ? (root.liveCapacity + "% • " + root.liveStatus)
                             : ""
            }

            // --- Hourly Battery Usage Section ---
            SectionHeader {
                text: root.isPl ? "Zużycie baterii (ostatnie 24 h)" : "Battery usage (last 24h)"
            }

            // Live telemetry summary row
            Item {
                width: parent.width
                height: summaryRow.height + Theme.paddingMedium

                Row {
                    id: summaryRow
                    x: Theme.horizontalPageMargin
                    width: parent.width - Theme.horizontalPageMargin * 2
                    spacing: Theme.paddingMedium

                    Label {
                        id: bigPctLabel
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.liveCapacity + "%"
                        font.pixelSize: Theme.fontSizeHuge
                        color: root.liveCharging
                               ? "#55e088"
                               : (root.liveCapacity <= 15 ? "#ff5555" : Theme.highlightColor)
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - bigPctLabel.width - parent.spacing
                        spacing: Theme.paddingSmall / 3

                        Label {
                            width: parent.width
                            text: root.liveStatus + (root.livePowerW > 0 ? (" • " + root.livePowerW.toFixed(2) + " W") : "")
                            font.pixelSize: Theme.fontSizeSmall
                            color: Theme.primaryColor
                            truncationMode: TruncationMode.Fade
                        }

                        Label {
                            width: parent.width
                            text: {
                                var parts = []
                                if (root.liveCurrentMa !== 0) parts.push(root.liveCurrentMa + " mA")
                                if (root.liveTempC > 0) parts.push(root.liveTempC.toFixed(1) + "°C")
                                if (root.liveUptime.length > 0) {
                                    parts.push((root.isPl ? "Praca: " : "Uptime: ") + root.liveUptime)
                                }
                                return parts.join(" • ")
                            }
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: Theme.secondaryColor
                            truncationMode: TruncationMode.Fade
                        }
                    }
                }
            }

            // 24-Hour Interactive Canvas Chart
            Item {
                id: chartContainer
                x: Theme.horizontalPageMargin
                width: parent.width - Theme.horizontalPageMargin * 2
                height: Math.round(Theme.itemSizeHuge * 2.15)

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.paddingSmall
                    color: Theme.rgba(Theme.highlightBackgroundColor, 0.12)
                }

                Canvas {
                    id: hourlyChart
                    anchors.fill: parent
                    anchors.margins: Theme.paddingSmall

                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        var w = width
                        var h = height
                        if (w <= 20 || h <= 20) return

                        var leftPad = Math.round(Theme.fontSizeExtraSmall * 3.1)
                        var rightPad = Theme.paddingMedium
                        var topPad = Math.round(Theme.fontSizeExtraSmall * 1.15)
                        var bottomPad = Math.round(Theme.fontSizeExtraSmall * 2.0)
                        var plotW = Math.max(10, w - leftPad - rightPad)
                        var plotH = Math.max(10, h - topPad - bottomPad)

                        // Horizontal grid lines (100%, 50%, 0%)
                        ctx.font = Math.round(Theme.fontSizeExtraSmall * 0.85) + "px sans-serif"
                        ctx.textBaseline = "middle"
                        ctx.textAlign = "right"
                        var levels = [100, 50, 0]
                        for (var g = 0; g < levels.length; g++) {
                            var lv = levels[g]
                            var gy = topPad + plotH * (1.0 - lv / 100.0)
                            ctx.strokeStyle = Theme.rgba(Theme.primaryColor, lv === 0 ? 0.25 : 0.12)
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(leftPad, gy)
                            ctx.lineTo(leftPad + plotW, gy)
                            ctx.stroke()

                            ctx.fillStyle = Theme.rgba(Theme.secondaryColor, 0.85)
                            ctx.fillText(lv + "%", leftPad - 6, gy)
                        }

                        var buckets = root.hourlyBuckets || []
                        var n = buckets.length > 0 ? buckets.length : 24
                        var slotW = plotW / n
                        var barW = Math.max(2, slotW * 0.62)

                        // Draw hourly bars
                        var pts = []
                        for (var i = 0; i < n; i++) {
                            var b = i < buckets.length ? buckets[i] : null
                            var cx = leftPad + (i + 0.5) * slotW
                            var bx = cx - barW / 2
                            var isSel = (i === root.selectedHourIndex)

                            if (b && b.hasData && b.endLevel >= 0) {
                                var pct = Math.max(0, Math.min(100, b.endLevel))
                                var bh = Math.max(2, (pct / 100.0) * plotH)
                                var by = topPad + plotH - bh

                                var barColor
                                if (b.charging) {
                                    barColor = isSel ? "rgba(85, 224, 136, 0.90)"
                                                     : (b.interpolated ? "rgba(85, 224, 136, 0.32)" : "rgba(85, 224, 136, 0.55)")
                                } else {
                                    barColor = isSel ? Theme.rgba(Theme.highlightColor, 0.92)
                                                     : (b.interpolated ? Theme.rgba(Theme.highlightColor, 0.26) : Theme.rgba(Theme.highlightColor, 0.50))
                                }
                                ctx.fillStyle = barColor
                                ctx.fillRect(bx, by, barW, bh)

                                if (isSel) {
                                    ctx.strokeStyle = Theme.primaryColor
                                    ctx.lineWidth = 1.5
                                    ctx.strokeRect(bx, by, barW, bh)
                                }

                                pts.push({ x: cx, y: by, charging: !!b.charging, interp: !!b.interpolated, sel: isSel })
                            } else {
                                // Empty placeholder bar for hours before history started
                                ctx.fillStyle = isSel ? Theme.rgba(Theme.primaryColor, 0.22) : Theme.rgba(Theme.primaryColor, 0.06)
                                ctx.fillRect(bx, topPad + plotH - 4, barW, 4)
                            }
                        }

                        // Overlay smooth battery level line across recorded hours
                        if (pts.length >= 2) {
                            ctx.beginPath()
                            ctx.moveTo(pts[0].x, pts[0].y)
                            for (var k = 1; k < pts.length; k++) {
                                ctx.lineTo(pts[k].x, pts[k].y)
                            }
                            ctx.strokeStyle = Theme.highlightColor
                            ctx.lineWidth = 2.5
                            ctx.stroke()
                        }

                        // Draw data nodes
                        for (var m = 0; m < pts.length; m++) {
                            var pt = pts[m]
                            if (pt.interp && !pt.sel) continue
                            ctx.beginPath()
                            ctx.arc(pt.x, pt.y, pt.sel ? 4.5 : 2.8, 0, Math.PI * 2)
                            ctx.fillStyle = pt.charging ? "#55e088" : Theme.primaryColor
                            ctx.fill()
                        }

                        // X-axis hour labels every 4 hours (+ last hour)
                        ctx.textAlign = "center"
                        ctx.textBaseline = "top"
                        ctx.fillStyle = Theme.rgba(Theme.secondaryColor, 0.85)
                        for (var t = 0; t < n; t++) {
                            if (t % 4 === 0 || t === n - 1) {
                                var lbl = (t < buckets.length && buckets[t]) ? buckets[t].shortLabel : ""
                                if (lbl.length > 0) {
                                    var tx = leftPad + (t + 0.5) * slotW
                                    ctx.fillText(lbl + "h", tx, topPad + plotH + 6)
                                }
                            }
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    function selectAt(mx) {
                        var buckets = root.hourlyBuckets || []
                        if (buckets.length === 0) return
                        var leftPad = Math.round(Theme.fontSizeExtraSmall * 3.1) + Theme.paddingSmall
                        var rightPad = Theme.paddingMedium + Theme.paddingSmall
                        var plotW = Math.max(10, width - leftPad - rightPad)
                        var rel = (mx - leftPad) / plotW
                        var idx = Math.floor(rel * buckets.length)
                        if (idx < 0) idx = 0
                        if (idx >= buckets.length) idx = buckets.length - 1
                        if (idx !== root.selectedHourIndex) {
                            root.selectedHourIndex = idx
                            hourlyChart.requestPaint()
                        }
                    }
                    onClicked: selectAt(mouse.x)
                    onPositionChanged: if (pressed) selectAt(mouse.x)
                }
            }

            // Selected hour readout & legend
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - Theme.horizontalPageMargin * 2
                topPadding: Theme.paddingSmall
                bottomPadding: Theme.paddingSmall
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.highlightColor
                text: root.selectedHourSummary()
            }

            // --- Top 5 Processes Impacting Battery ---
            SectionHeader {
                text: root.isPl
                      ? "Największy wpływ na baterię (Top 5)"
                      : "Top 5 battery-impacting processes"
            }

            Label {
                visible: topProcessesModel.count === 0
                x: Theme.horizontalPageMargin
                width: parent.width - Theme.horizontalPageMargin * 2
                bottomPadding: Theme.paddingMedium
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: root.statsLoading
                      ? (root.isPl ? "Analizowanie procesów..." : "Analyzing processes...")
                      : (root.isPl ? "Brak danych o procesach." : "No process data available.")
            }

            Repeater {
                model: topProcessesModel
                delegate: Item {
                    width: content.width
                    height: procCol.height + Theme.paddingMedium

                    Column {
                        id: procCol
                        x: Theme.horizontalPageMargin
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - Theme.horizontalPageMargin * 2
                        spacing: Theme.paddingSmall / 2

                        Item {
                            width: parent.width
                            height: Math.max(nameLbl.height, pctLbl.height)

                            Label {
                                id: nameLbl
                                anchors.left: parent.left
                                anchors.right: pctLbl.left
                                anchors.rightMargin: Theme.paddingSmall
                                text: model.rank + ". " + model.name
                                font.pixelSize: Theme.fontSizeSmall
                                color: Theme.primaryColor
                                truncationMode: TruncationMode.Fade
                            }

                            Label {
                                id: pctLbl
                                anchors.right: parent.right
                                text: model.sharePct.toFixed(1) + "%"
                                font.pixelSize: Theme.fontSizeSmall
                                color: Theme.highlightColor
                            }
                        }

                        // Proportional impact bar
                        Rectangle {
                            width: parent.width
                            height: Math.max(4, Math.round(Theme.paddingSmall / 2))
                            radius: height / 2
                            color: Theme.rgba(Theme.primaryColor, 0.14)

                            Rectangle {
                                width: Math.max(height, Math.min(parent.width, parent.width * (model.sharePct / 100.0)))
                                height: parent.height
                                radius: height / 2
                                color: model.platform === "Android"
                                       ? Theme.secondaryHighlightColor
                                       : Theme.highlightColor
                            }
                        }

                        Label {
                            width: parent.width
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: Theme.secondaryColor
                            truncationMode: TruncationMode.Fade
                            text: model.platform
                                  + " • " + model.subtitle
                                  + " • CPU: " + model.cpuTimeText
                                  + (model.liveCpuPct >= 0.2 ? (" (" + (root.isPl ? "teraz " : "now ") + model.liveCpuPct.toFixed(1) + "%)") : "")
                        }
                    }
                }
            }

            // --- Stock Sailfish OS Battery Settings (unchanged) ---
            SectionHeader {
                //% "Battery saving mode"
                text: qsTrId("settings_battery-la-battery_saving_mode")
            }

            ComboBox {
                id: thresholdComboBox

                value: thresholdText(effectivePowerSaveModeThreshold)
                //% "Activation threshold"
                label: qsTrId("settings_battery-la-battery_saving_threshold")
                //% "Battery saving mode will adjust the device behaviour to help improve battery life. "
                //% "It may disable email and calendar sync, lower display brightness etc."
                description: qsTrId("settings_battery-la-battery_saving_threshold_description")

                Binding {
                    target: thresholdComboBox
                    property: "currentIndex"
                    value: root.thresholdOptions.indexOf(effectivePowerSaveModeThreshold)
                }

                menu: ContextMenu {
                    Repeater {
                        model: root.thresholdOptions
                        MenuItem {
                            text: thresholdText(modelData)
                            onClicked: setThreshold(modelData)
                        }
                    }
                }
            }

            IconTextSwitch {
                icon.source: "image://theme/icon-m-battery-saver"
                automaticCheck: false
                checked: displaySettings.powerSaveModeForced
                //% "Enable battery saving mode until charger is connected the next time"
                text: qsTrId("settings_battery-la-battery-saving-mode-forced")
                //% "Temporarily enable battery saving mode regardless of the activation threshold"
                description: qsTrId("settings_battery-la-battery-saving-mode-forced_description")
                onClicked: displaySettings.powerSaveModeForced = !displaySettings.powerSaveModeForced
            }

            SectionHeader {
                visible: chargingThresholdsSupported
                //% "Battery ageing protection"
                text: qsTrId("settings_battery-la-battery_ageing_protection")
            }

            ComboBox {
                id: chargingModeComboBox

                visible: chargingThresholdsSupported
                //% "Charging mode"
                label: qsTrId("settings_battery-la-charging_mode")
                value: chargingModeText(batteryStatus.chargingMode)
                description: chargingModeDescription(batteryStatus.chargingMode)
                Binding {
                    target: chargingModeComboBox
                    property: "currentIndex"
                    value: root.chargingModeOptions.indexOf(batteryStatus.chargingMode)
                }
                menu: ContextMenu {
                    Repeater {
                        model: root.chargingModeOptions
                        MenuItem {
                            text: chargingModeText(modelData)
                            onClicked: batteryStatus.chargingMode = modelData
                        }
                    }
                }
            }

            ComboBox {
                id: chargingThresholdsComboBox

                value: {
                    if (chargingThresholdsAreSimple) {
                        return "%1%".arg(batteryStatus.chargeDisableLimit)
                    }
                    return "%1% - %2%".arg(batteryStatus.chargeEnableLimit).arg(batteryStatus.chargeDisableLimit)
                }
                label: {
                    if (chargingThresholdsAreSimple) {
                        //% "Stop charging at"
                        return qsTrId("settings_battery-la-charging_disable_limit")
                    }
                    //% "Keep in range"
                    return qsTrId("settings_battery-la-charging_keep_in_range")
                }
                visible: chargingThresholdsSupported && chargingThresholdsAreRelevant
                valueColor: chargingThresholdsAreValid ? Theme.highlightColor : "red"
                Binding {
                    target: chargingThresholdsComboBox
                    property: "currentIndex"
                    value: root.chargingThresholdOptions.indexOf(batteryStatus.chargeDisableLimit)
                }
                menu: ContextMenu {
                    Repeater {
                        model: root.chargingThresholdOptions
                        MenuItem {
                            text: "%1%".arg(modelData)
                            onClicked: {
                                batteryStatus.chargeDisableLimit = modelData
                                batteryStatus.chargeEnableLimit = modelData - chargingThresholdDelta
                            }
                        }
                    }
                }
            }

            IconTextSwitch {
                icon.source: "image://theme/icon-m-battery"
                automaticCheck: false
                visible: chargingThresholdsSupported && forcedChargingIsRelevant
                checked: forcedChargingIsActive
                //% "Fully charge this time"
                text: qsTrId("settings_battery-la-apply-charging-thresholds-after-full")
                //% "Temporarily suppress battery ageing protection to fully charge the battery once"
                description: qsTrId("settings_battery-la-apply-charging-thresholds-after-full_description")
                onClicked: forcedChargingIsActive = !forcedChargingIsActive
            }
        }
    }

    DisplaySettings {
        id: displaySettings
    }

    BatteryStatus {
        id: batteryStatus
    }
}
