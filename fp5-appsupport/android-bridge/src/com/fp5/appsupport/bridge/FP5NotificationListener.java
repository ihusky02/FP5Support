package com.fp5.appsupport.bridge;

import android.app.Notification;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;
import android.util.Log;

import org.json.JSONObject;

import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Event-driven NotificationListenerService that pushes Android notifications
 * directly to Sailfish OS host daemon fp5-appsupport-notifd (TCP 29472),
 * eliminating periodic waydroid-shell polling (0% idle CPU).
 */
public class FP5NotificationListener extends NotificationListenerService {
    private static final String TAG = "FP5NotifListener";
    static final int NOTIF_PORT = 29472;
    private static final String[] HOST_CANDIDATES = new String[] {
            "192.168.240.1",
            "192.168.250.1",
            "127.0.0.1"
    };
    private static final Set<String> IGNORE_PKGS = new HashSet<>(Arrays.asList(
            "android",
            "com.android.systemui",
            "com.fp5.appsupport.bridge",
            "com.android.providers.downloads",
            "com.android.vending"
    ));

    private static final ExecutorService EXEC = Executors.newSingleThreadExecutor();

    @Override
    public void onListenerConnected() {
        super.onListenerConnected();
        Log.i(TAG, "Connected to Android NotificationManager; notifying Sailfish host.");
        sendEventAsync("hello", null);
    }

    @Override
    public void onNotificationPosted(StatusBarNotification sbn) {
        if (sbn == null) return;
        String pkg = sbn.getPackageName();
        if (pkg == null || IGNORE_PKGS.contains(pkg)) return;
        if (sbn.isOngoing()) return;

        Notification n = sbn.getNotification();
        if (n == null) return;
        if ((n.flags & Notification.FLAG_ONGOING_EVENT) != 0) return;
        if ((n.flags & Notification.FLAG_FOREGROUND_SERVICE) != 0) return;
        if ((n.flags & Notification.FLAG_NO_CLEAR) != 0) return;
        if ((n.flags & Notification.FLAG_GROUP_SUMMARY) != 0) return;
        if (Notification.CATEGORY_TRANSPORT.equals(n.category)
                || Notification.CATEGORY_SERVICE.equals(n.category)
                || Notification.CATEGORY_PROGRESS.equals(n.category)) {
            return;
        }

        Bundle extras = n.extras;
        if (extras == null) return;
        if (extras.containsKey(Notification.EXTRA_MEDIA_SESSION)) return;
        String tmpl = extras.getString(Notification.EXTRA_TEMPLATE);
        if (tmpl != null && tmpl.contains("MediaStyle")) return;
        CharSequence titleCs = extras.getCharSequence(Notification.EXTRA_TITLE);
        CharSequence textCs = extras.getCharSequence(Notification.EXTRA_TEXT);
        if (textCs == null) {
            textCs = extras.getCharSequence(Notification.EXTRA_BIG_TEXT);
        }
        String title = titleCs != null ? titleCs.toString().trim() : "";
        String text = textCs != null ? textCs.toString().trim() : "";
        if (title.isEmpty() && text.isEmpty()) return;

        String appLabel = resolveAppLabel(pkg);
        try {
            JSONObject obj = new JSONObject();
            obj.put("type", "notif");
            obj.put("pkg", pkg);
            obj.put("app", appLabel);
            obj.put("title", title);
            obj.put("text", text);
            obj.put("key", sbn.getKey() != null ? sbn.getKey() : "");
            obj.put("postTime", sbn.getPostTime());
            sendJsonAsync(obj);
        } catch (Exception e) {
            Log.w(TAG, "Failed encoding notification JSON: " + e.getMessage());
        }
    }

    private String resolveAppLabel(String pkg) {
        try {
            PackageManager pm = getPackageManager();
            ApplicationInfo ai = pm.getApplicationInfo(pkg, 0);
            CharSequence label = pm.getApplicationLabel(ai);
            if (label != null && label.length() > 0) {
                return label.toString();
            }
        } catch (Exception ignored) {
        }
        int idx = pkg.lastIndexOf('.');
        String tail = idx >= 0 ? pkg.substring(idx + 1) : pkg;
        return tail.isEmpty() ? pkg : Character.toUpperCase(tail.charAt(0)) + tail.substring(1);
    }

    static void sendEventAsync(String type, String pkg) {
        try {
            JSONObject obj = new JSONObject();
            obj.put("type", type);
            if (pkg != null) obj.put("pkg", pkg);
            sendJsonAsync(obj);
        } catch (Exception ignored) {
        }
    }

    static void sendJsonAsync(JSONObject obj) {
        final String payload = obj.toString() + "\n";
        EXEC.execute(() -> {
            for (String host : HOST_CANDIDATES) {
                try (Socket s = new Socket()) {
                    s.connect(new InetSocketAddress(host, NOTIF_PORT), 1500);
                    s.setSoTimeout(2000);
                    BufferedWriter bw = new BufferedWriter(
                            new OutputStreamWriter(s.getOutputStream(), StandardCharsets.UTF_8));
                    bw.write(payload);
                    bw.flush();
                    return;
                } catch (Exception ignored) {
                }
            }
        });
    }
}
