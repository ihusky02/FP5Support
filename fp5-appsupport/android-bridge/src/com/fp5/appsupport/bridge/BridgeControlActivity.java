package com.fp5.appsupport.bridge;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Color;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

public class BridgeControlActivity extends Activity {
    private TextView tvGps;
    private TextView tvBt;
    private TextView tvDevices;

    private final BroadcastReceiver receiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            refreshUi();
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        Intent svc = new Intent(this, HardwareBridgeService.class);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(svc);
        } else {
            startService(svc);
        }

        ScrollView scroll = new ScrollView(this);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(36, 48, 36, 48);

        TextView title = new TextView(this);
        title.setText("FP5 AppSupport — Mostek GPS i Bluetooth");
        title.setTextSize(20f);
        title.setTextColor(Color.WHITE);
        root.addView(title);

        tvGps = new TextView(this);
        tvGps.setPadding(0, 24, 0, 12);
        tvGps.setTextSize(15f);
        root.addView(tvGps);

        tvBt = new TextView(this);
        tvBt.setPadding(0, 12, 0, 16);
        tvBt.setTextSize(15f);
        root.addView(tvBt);

        Button btnScan = new Button(this);
        btnScan.setText("Skanuj urzadzenia Bluetooth (BlueZ 5)");
        btnScan.setOnClickListener(v -> sendBtCmd("{\"cmd\":\"scan\",\"seconds\":8}"));
        root.addView(btnScan);

        Button btnHandoffAndroid = new Button(this);
        btnHandoffAndroid.setText("Przelacz radio BT -> pelny tryb Android (HCI)");
        btnHandoffAndroid.setOnClickListener(v -> sendBtCmd("{\"cmd\":\"handoff\",\"target\":\"android\"}"));
        root.addView(btnHandoffAndroid);

        Button btnHandoffSailfish = new Button(this);
        btnHandoffSailfish.setText("Przywroc radio BT -> tryb wspoldzielony Sailfish");
        btnHandoffSailfish.setOnClickListener(v -> sendBtCmd("{\"cmd\":\"handoff\",\"target\":\"sailfish\"}"));
        root.addView(btnHandoffSailfish);

        TextView lblDevs = new TextView(this);
        lblDevs.setText("\nUrzadzenia Bluetooth wykryte przez Sailfish OS:");
        lblDevs.setTextSize(15f);
        root.addView(lblDevs);

        tvDevices = new TextView(this);
        tvDevices.setPadding(0, 8, 0, 24);
        tvDevices.setTextSize(13f);
        tvDevices.setGravity(Gravity.START);
        root.addView(tvDevices);

        scroll.addView(root);
        setContentView(scroll);
        refreshUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        IntentFilter f = new IntentFilter(HardwareBridgeService.ACTION_STATE_UPDATE);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            registerReceiver(receiver, f, Context.RECEIVER_NOT_EXPORTED);
        } else {
            registerReceiver(receiver, f);
        }
        refreshUi();
    }

    @Override
    protected void onPause() {
        try {
            unregisterReceiver(receiver);
        } catch (Exception ignored) {
        }
        super.onPause();
    }

    private void sendBtCmd(String json) {
        Intent i = new Intent(this, HardwareBridgeService.class);
        i.setAction(HardwareBridgeService.ACTION_BT_CMD);
        i.putExtra(HardwareBridgeService.EXTRA_CMD, json);
        startService(i);
    }

    private void refreshUi() {
        tvGps.setText("GPS: " + HardwareBridgeService.lastGpsSummary);
        tvBt.setText("BT:  " + HardwareBridgeService.lastBtSummary);
        StringBuilder sb = new StringBuilder();
        try {
            JSONArray arr = new JSONArray(HardwareBridgeService.lastBtDevicesJson);
            if (arr.length() == 0) {
                sb.append("(brak urzadzen — kliknij Skanuj lub sparuj w Ustawieniach Sailfish OS)");
            } else {
                for (int i = 0; i < arr.length(); i++) {
                    JSONObject d = arr.getJSONObject(i);
                    sb.append("• ")
                      .append(d.optString("name", "Nieznane"))
                      .append(" [").append(d.optString("addr", "")).append("]")
                      .append(d.optBoolean("connected", false) ? " (POLACZONE)" : "")
                      .append(d.optBoolean("paired", false) ? " (SPAROWANE)" : "")
                      .append("\n");
                }
            }
        } catch (Exception e) {
            sb.append(HardwareBridgeService.lastBtDevicesJson);
        }
        tvDevices.setText(sb.toString());
    }
}
