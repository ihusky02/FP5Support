package com.fp5.appsupport.bridge;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.location.Criteria;
import android.location.Location;
import android.location.LocationManager;
import android.location.provider.ProviderProperties;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.SystemClock;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Persistent foreground bridge connecting Sailfish OS Fairphone 5 host daemons
 * (fp5-appsupport-gpsd on TCP 29470 and fp5-appsupport-btd on TCP 29471)
 * into Android's LocationManager and Bluetooth RPC layer.
 */
public class HardwareBridgeService extends Service {
    private static final String TAG = "FP5HardwareBridge";
    private static final String CHANNEL_ID = "fp5_hardware_bridge";
    public static final String ACTION_STATE_UPDATE = "com.fp5.appsupport.bridge.STATE_UPDATE";
    public static final String ACTION_BT_CMD = "com.fp5.appsupport.bridge.BT_CMD";
    public static final String EXTRA_CMD = "cmd";

    private static final String[] HOST_CANDIDATES = new String[] {
            "192.168.240.1",
            "192.168.250.1",
            "127.0.0.1",
            "10.0.2.2"
    };
    private static final int GPS_PORT = 29470;
    private static final int BT_PORT = 29471;

    private final AtomicBoolean running = new AtomicBoolean(false);
    private Thread gpsThread;
    private Thread btThread;
    private LocationManager locationManager;
    private volatile boolean providersReady = false;

    public static volatile String lastGpsSummary = "Oczekiwanie na sygnal GPS z Sailfish OS...";
    public static volatile String lastBtSummary = "Laczenie z mostkiem BlueZ 5...";
    public static volatile String lastBtDevicesJson = "[]";
    public static volatile String lastBtMode = "shared";
    public static volatile long gpsFixCount = 0;

    @Override
    public void onCreate() {
        super.onCreate();
        locationManager = (LocationManager) getSystemService(Context.LOCATION_SERVICE);
        createNotificationChannel();
        startForeground(1001, buildNotification("GPS + Bluetooth Bridge aktywny"));
        setupLocationProviders();
        running.set(true);

        gpsThread = new Thread(this::gpsLoop, "FP5-GPS-Bridge");
        gpsThread.start();

        btThread = new Thread(this::btLoop, "FP5-BT-Bridge");
        btThread.start();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && ACTION_BT_CMD.equals(intent.getAction())) {
            String cmd = intent.getStringExtra(EXTRA_CMD);
            if (cmd != null && !cmd.isEmpty()) {
                new Thread(() -> sendBtCommand(cmd), "FP5-BT-Cmd").start();
            }
        }
        return START_STICKY;
    }

    @Override
    public void onDestroy() {
        running.set(false);
        if (gpsThread != null) gpsThread.interrupt();
        if (btThread != null) btThread.interrupt();
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    private void createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationChannel ch = new NotificationChannel(
                    CHANNEL_ID,
                    "FP5 AppSupport Hardware Bridge",
                    NotificationManager.IMPORTANCE_LOW
            );
            ch.setDescription("Mostek GPS (QTI GNSS) i Bluetooth (BlueZ/HCI) z Sailfish OS");
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null) nm.createNotificationChannel(ch);
        }
    }

    private Notification buildNotification(String text) {
        Notification.Builder b = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? new Notification.Builder(this, CHANNEL_ID)
                : new Notification.Builder(this);
        return b.setContentTitle("FP5 AppSupport Bridge")
                .setContentText(text)
                .setSmallIcon(R.drawable.ic_bridge)
                .setOngoing(true)
                .build();
    }

    private void updateNotification(String text) {
        NotificationManager nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        if (nm != null) {
            nm.notify(1001, buildNotification(text));
        }
    }

    private void setupLocationProviders() {
        if (locationManager == null) return;
        String[] providers = new String[] {
                LocationManager.GPS_PROVIDER,
                LocationManager.NETWORK_PROVIDER
        };
        for (String provider : providers) {
            try {
                try {
                    locationManager.removeTestProvider(provider);
                } catch (Exception ignored) {
                }
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                    ProviderProperties props = new ProviderProperties.Builder()
                            .setHasAltitudeSupport(true)
                            .setHasSpeedSupport(true)
                            .setHasBearingSupport(true)
                            .setHasSatelliteRequirement(LocationManager.GPS_PROVIDER.equals(provider))
                            .setPowerUsage(ProviderProperties.POWER_USAGE_LOW)
                            .setAccuracy(ProviderProperties.ACCURACY_FINE)
                            .build();
                    locationManager.addTestProvider(provider, props);
                } else {
                    locationManager.addTestProvider(
                            provider,
                            false,
                            LocationManager.GPS_PROVIDER.equals(provider),
                            false,
                            false,
                            true,
                            true,
                            true,
                            Criteria.POWER_LOW,
                            Criteria.ACCURACY_FINE
                    );
                }
                locationManager.setTestProviderEnabled(provider, true);
                providersReady = true;
                Log.i(TAG, "Registered test location provider: " + provider);
            } catch (SecurityException se) {
                lastGpsSummary = "Brak uprawnien mock_location (uruchom: fp5-appsupport grant-bridge)";
                Log.w(TAG, "Missing mock_location permission for " + provider + ": " + se.getMessage());
            } catch (Exception e) {
                Log.w(TAG, "Failed adding provider " + provider + ": " + e.getMessage());
            }
        }
    }

    private void injectLocation(JSONObject obj) {
        if (!providersReady) {
            setupLocationProviders();
            if (!providersReady) return;
        }
        try {
            if (!obj.optBoolean("valid", false)) {
                int sats = obj.optInt("satellites", 0);
                lastGpsSummary = "Polaczono z Sailfish GNSS — szukam fiksa (satelity: " + sats + ")";
                broadcastState();
                return;
            }
            double lat = obj.getDouble("lat");
            double lon = obj.getDouble("lon");
            double alt = obj.optDouble("alt", 0.0);
            float acc = (float) Math.max(1.0, obj.optDouble("accuracy", 5.0));
            float speed = (float) Math.max(0.0, obj.optDouble("speed", 0.0));
            float bearing = (float) obj.optDouble("bearing", 0.0);
            int sats = obj.optInt("satellites", 8);
            long nowMs = System.currentTimeMillis();
            long elapsedNs = SystemClock.elapsedRealtimeNanos();

            String[] providers = new String[] {
                    LocationManager.GPS_PROVIDER,
                    LocationManager.NETWORK_PROVIDER
            };
            for (String p : providers) {
                Location loc = new Location(p);
                loc.setLatitude(lat);
                loc.setLongitude(lon);
                loc.setAltitude(alt);
                loc.setAccuracy(acc);
                loc.setSpeed(speed);
                if (bearing >= 0.0f && bearing <= 360.0f) {
                    loc.setBearing(bearing);
                }
                loc.setTime(nowMs);
                loc.setElapsedRealtimeNanos(elapsedNs);
                Bundle extras = new Bundle();
                extras.putInt("satellites", sats);
                loc.setExtras(extras);
                locationManager.setTestProviderLocation(p, loc);
            }

            gpsFixCount++;
            lastGpsSummary = String.format(
                    "GPS AKTYWNY: %.5f, %.5f (±%.1fm, wys %.0fm, sat %d, fix #%d)",
                    lat, lon, acc, alt, sats, gpsFixCount
            );
            if (gpsFixCount == 1 || gpsFixCount % 10 == 0) {
                updateNotification("GPS OK (" + String.format("%.4f, %.4f", lat, lon) + ") | BT: " + lastBtMode);
            }
            broadcastState();
        } catch (Exception e) {
            Log.w(TAG, "injectLocation error: " + e.getMessage());
        }
    }

    private Socket connectHost(int port) {
        for (String host : HOST_CANDIDATES) {
            try {
                Socket s = new Socket();
                s.connect(new InetSocketAddress(host, port), 2500);
                s.setSoTimeout(45000);
                return s;
            } catch (Exception ignored) {
            }
        }
        return null;
    }

    private void gpsLoop() {
        while (running.get()) {
            Socket sock = connectHost(GPS_PORT);
            if (sock == null) {
                lastGpsSummary = "Oczekiwanie na hosta fp5-appsupport-gpsd (port " + GPS_PORT + ")...";
                broadcastState();
                sleepQuietly(3000);
                continue;
            }
            try (Socket s = sock;
                 BufferedReader br = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8))) {
                Log.i(TAG, "Connected to Sailfish GPS bridge on " + s.getRemoteSocketAddress());
                String line;
                while (running.get() && (line = br.readLine()) != null) {
                    line = line.trim();
                    if (line.startsWith("{")) {
                        injectLocation(new JSONObject(line));
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "GPS bridge disconnected: " + e.getMessage());
            }
            sleepQuietly(2000);
        }
    }

    private void btLoop() {
        while (running.get()) {
            Socket sock = connectHost(BT_PORT);
            if (sock == null) {
                lastBtSummary = "Oczekiwanie na hosta fp5-appsupport-btd (port " + BT_PORT + ")...";
                broadcastState();
                sleepQuietly(4000);
                continue;
            }
            try (Socket s = sock;
                 BufferedWriter bw = new BufferedWriter(new OutputStreamWriter(s.getOutputStream(), StandardCharsets.UTF_8));
                 BufferedReader br = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8))) {
                bw.write("{\"cmd\":\"subscribe\"}\n");
                bw.flush();
                String line;
                while (running.get() && (line = br.readLine()) != null) {
                    line = line.trim();
                    if (line.startsWith("{")) {
                        handleBtEvent(new JSONObject(line));
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "BT bridge disconnected: " + e.getMessage());
            }
            sleepQuietly(3000);
        }
    }

    private void handleBtEvent(JSONObject obj) {
        lastBtMode = obj.optString("mode", "shared");
        boolean powered = obj.optBoolean("powered", false);
        JSONArray devs = obj.optJSONArray("devices");
        int count = devs != null ? devs.length() : 0;
        lastBtDevicesJson = devs != null ? devs.toString() : "[]";
        lastBtSummary = "Bluetooth [" + lastBtMode + "] | Zasilanie: " + (powered ? "WL" : "WYL") + " | Urzadzenia: " + count;
        broadcastState();
    }

    private void sendBtCommand(String cmdJson) {
        Socket sock = connectHost(BT_PORT);
        if (sock == null) return;
        try (Socket s = sock;
             BufferedWriter bw = new BufferedWriter(new OutputStreamWriter(s.getOutputStream(), StandardCharsets.UTF_8));
             BufferedReader br = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8))) {
            bw.write(cmdJson.trim() + "\n");
            bw.flush();
            String resp = br.readLine();
            if (resp != null && resp.startsWith("{")) {
                handleBtEvent(new JSONObject(resp));
            }
        } catch (Exception e) {
            Log.w(TAG, "BT command failed: " + e.getMessage());
        }
    }

    private void broadcastState() {
        Intent i = new Intent(ACTION_STATE_UPDATE);
        i.setPackage(getPackageName());
        sendBroadcast(i);
    }

    private void sleepQuietly(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException ignored) {
        }
    }
}
