package com.fp5.appsupport.bridge;

import android.app.Notification;
import android.app.PendingIntent;
import android.app.Person;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Parcelable;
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
import java.util.Iterator;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Event-driven NotificationListenerService that pushes Android notifications
 * and incoming/active VoIP call events (WhatsApp, Telegram, Signal, etc.)
 * directly to Sailfish OS host daemon fp5-appsupport-notifd (TCP 29472).
 *
 * Also handles local CALL_ACTION broadcasts from the Sailfish host to invoke
 * Android CallStyle / Notification.Action PendingIntents (Answer / Decline / Hangup)
 * with zero memory leaks (bounded map, strict lifecycle cleanup).
 */
public class FP5NotificationListener extends NotificationListenerService {
    private static final String TAG = "FP5NotifListener";
    static final int NOTIF_PORT = 29472;
    public static final String ACTION_CALL_CMD = "com.fp5.appsupport.bridge.CALL_ACTION";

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

    private static final int MAX_ACTIVE_CALLS = 8;
    private static final int MAX_TRACKED_NOTIFS = 120;
    private static final long MAX_CALL_TTL_MS = 2L * 60L * 60L * 1000L; // 2 hours

    private static final ExecutorService EXEC = Executors.newSingleThreadExecutor();
    private final ConcurrentHashMap<String, ActiveCall> activeCalls = new ConcurrentHashMap<>();
    private final Set<String> forwardedNotifKeys = ConcurrentHashMap.newKeySet();
    private boolean receiverRegistered = false;

    private static final class ActiveCall {
        final String key;
        final String pkg;
        final String app;
        String state; // "ringing" | "active"
        String caller;
        String subtitle;
        boolean isVideo;
        PendingIntent answerIntent;
        PendingIntent declineIntent;
        PendingIntent hangUpIntent;
        PendingIntent contentIntent;
        long updatedAtMs;

        ActiveCall(String key, String pkg, String app) {
            this.key = key;
            this.pkg = pkg;
            this.app = app;
            this.updatedAtMs = System.currentTimeMillis();
        }
    }

    private final BroadcastReceiver callActionReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null || !ACTION_CALL_CMD.equals(intent.getAction())) {
                return;
            }
            String key = intent.getStringExtra("key");
            String action = intent.getStringExtra("action");
            if (action == null) {
                return;
            }
            handleCallAction(key, action.toLowerCase(Locale.ROOT).trim());
        }
    };

    @Override
    public void onCreate() {
        super.onCreate();
        registerCallReceiver();
    }

    @Override
    public void onDestroy() {
        unregisterCallReceiver();
        activeCalls.clear();
        forwardedNotifKeys.clear();
        super.onDestroy();
    }

    private void registerCallReceiver() {
        if (receiverRegistered) return;
        try {
            IntentFilter filter = new IntentFilter(ACTION_CALL_CMD);
            if (Build.VERSION.SDK_INT >= 33) {
                registerReceiver(callActionReceiver, filter, Context.RECEIVER_EXPORTED);
            } else {
                registerReceiver(callActionReceiver, filter);
            }
            receiverRegistered = true;
        } catch (Exception e) {
            Log.w(TAG, "Failed registering callActionReceiver: " + e.getMessage());
        }
    }

    private void unregisterCallReceiver() {
        if (!receiverRegistered) return;
        try {
            unregisterReceiver(callActionReceiver);
        } catch (Exception ignored) {
        }
        receiverRegistered = false;
    }

    @Override
    public void onListenerConnected() {
        super.onListenerConnected();
        registerCallReceiver();
        Log.i(TAG, "Connected to Android NotificationManager; notifying Sailfish host.");
        sendEventAsync("hello", null);
        // Sync any currently active call notification in case listener restarted mid-ring
        try {
            StatusBarNotification[] current = getActiveNotifications();
            if (current != null) {
                for (StatusBarNotification sbn : current) {
                    if (sbn != null && isCallNotification(sbn)) {
                        handleCallNotification(sbn);
                    }
                }
            }
        } catch (Exception ignored) {
        }
    }

    @Override
    public void onListenerDisconnected() {
        activeCalls.clear();
        forwardedNotifKeys.clear();
        super.onListenerDisconnected();
    }

    @Override
    public void onNotificationRemoved(StatusBarNotification sbn) {
        if (sbn == null) return;
        String key = sbn.getKey();
        if (key == null) return;
        ActiveCall removed = activeCalls.remove(key);
        if (removed != null) {
            Log.i(TAG, "Call notification removed: pkg=" + removed.pkg + " key=" + key);
            sendCallStateAsync("ended", removed);
            return;
        }
        if (forwardedNotifKeys.remove(key)) {
            try {
                JSONObject obj = new JSONObject();
                obj.put("type", "notif_removed");
                obj.put("key", key);
                obj.put("pkg", sbn.getPackageName() != null ? sbn.getPackageName() : "");
                sendJsonAsync(obj);
            } catch (Exception ignored) {
            }
        }
    }

    @Override
    public void onNotificationPosted(StatusBarNotification sbn) {
        if (sbn == null) return;
        String pkg = sbn.getPackageName();
        if (pkg == null || IGNORE_PKGS.contains(pkg)) return;

        // 1. Intercept incoming / active VoIP call notifications BEFORE ongoing filters!
        if (isCallNotification(sbn)) {
            handleCallNotification(sbn);
            return;
        }

        // 2. Standard non-call notification path (unchanged filtering to avoid spam)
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
        CharSequence convTitleCs = extras.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE);
        CharSequence titleCs = extras.getCharSequence(Notification.EXTRA_TITLE);
        String title = (convTitleCs != null && convTitleCs.length() > 0)
                ? convTitleCs.toString().trim()
                : (titleCs != null ? titleCs.toString().trim() : "");

        String text = "";
        long msgTime = sbn.getPostTime();

        // 1. Prefer Android MessagingStyle EXTRA_MESSAGES (WhatsApp/Telegram/Signal reactions & latest chat message!)
        try {
            Parcelable[] msgs = extras.getParcelableArray(Notification.EXTRA_MESSAGES);
            if (msgs != null && msgs.length > 0) {
                for (int i = msgs.length - 1; i >= 0; i--) {
                    if (!(msgs[i] instanceof Bundle)) continue;
                    Bundle mb = (Bundle) msgs[i];
                    CharSequence mt = mb.getCharSequence("text");
                    String mtStr = mt != null ? mt.toString().trim() : "";
                    if (mtStr.isEmpty()) continue;

                    String senderName = "";
                    try {
                        Object sp = mb.get("sender_person");
                        if (sp instanceof Person) {
                            CharSequence pn = ((Person) sp).getName();
                            if (pn != null) senderName = pn.toString().trim();
                        }
                    } catch (Exception ignored) {
                    }
                    if (senderName.isEmpty()) {
                        CharSequence sc = mb.getCharSequence("sender");
                        if (sc != null) senderName = sc.toString().trim();
                    }

                    long tVal = mb.getLong("time", 0L);
                    if (tVal > 0L) msgTime = tVal;

                    if (title.isEmpty() && !senderName.isEmpty()) {
                        title = senderName;
                        text = mtStr;
                    } else if (!senderName.isEmpty()
                            && !senderName.equalsIgnoreCase(title)
                            && !mtStr.startsWith(senderName + ":")) {
                        text = senderName + ": " + mtStr;
                    } else {
                        text = mtStr;
                    }
                    break;
                }
            }
        } catch (Exception ignored) {
        }

        // 2. Fallback: InboxStyle EXTRA_TEXT_LINES (latest line)
        if (text.isEmpty()) {
            try {
                CharSequence[] lines = extras.getCharSequenceArray(Notification.EXTRA_TEXT_LINES);
                if (lines != null && lines.length > 0) {
                    for (int i = lines.length - 1; i >= 0; i--) {
                        if (lines[i] != null && lines[i].toString().trim().length() > 0) {
                            text = lines[i].toString().trim();
                            break;
                        }
                    }
                }
            } catch (Exception ignored) {
            }
        }

        // 3. Fallback: EXTRA_BIG_TEXT -> EXTRA_TEXT
        if (text.isEmpty()) {
            CharSequence bigCs = extras.getCharSequence(Notification.EXTRA_BIG_TEXT);
            if (bigCs != null && bigCs.toString().trim().length() > 0) {
                text = bigCs.toString().trim();
            } else {
                CharSequence textCs = extras.getCharSequence(Notification.EXTRA_TEXT);
                if (textCs != null) text = textCs.toString().trim();
            }
        }

        if (title.isEmpty() && text.isEmpty()) return;

        String notifKey = sbn.getKey() != null ? sbn.getKey() : "";
        if (!notifKey.isEmpty()) {
            if (forwardedNotifKeys.size() > MAX_TRACKED_NOTIFS) {
                forwardedNotifKeys.clear();
            }
            forwardedNotifKeys.add(notifKey);
        }

        String appLabel = resolveAppLabel(pkg);
        try {
            JSONObject obj = new JSONObject();
            obj.put("type", "notif");
            obj.put("pkg", pkg);
            obj.put("app", appLabel);
            obj.put("title", title);
            obj.put("text", text);
            obj.put("category", n.category != null ? n.category : "");
            obj.put("key", notifKey);
            obj.put("postTime", sbn.getPostTime());
            obj.put("msgTime", msgTime);
            sendJsonAsync(obj);
        } catch (Exception e) {
            Log.w(TAG, "Failed encoding notification JSON: " + e.getMessage());
        }
    }

    private boolean isCallNotification(StatusBarNotification sbn) {
        Notification n = sbn.getNotification();
        if (n == null) return false;
        if ((n.flags & Notification.FLAG_GROUP_SUMMARY) != 0) return false;
        if (Notification.CATEGORY_CALL.equals(n.category)) {
            return true;
        }
        Bundle extras = n.extras;
        if (extras != null) {
            String tmpl = extras.getString(Notification.EXTRA_TEMPLATE);
            if (tmpl != null && tmpl.contains("CallStyle")) {
                return true;
            }
            if (extras.containsKey("android.answerIntent")
                    || extras.containsKey("android.declineIntent")
                    || extras.containsKey("android.hangUpIntent")) {
                return true;
            }
        }
        // Fallback: fullScreenIntent + at least 2 action buttons (classic incoming VoIP call)
        if (n.fullScreenIntent != null && n.actions != null && n.actions.length >= 2) {
            return true;
        }
        // Already tracked call key being updated
        String key = sbn.getKey();
        return key != null && activeCalls.containsKey(key);
    }

    private static PendingIntent getParcelablePendingIntent(Bundle extras, String key) {
        if (extras == null) return null;
        try {
            Object v = extras.get(key);
            if (v instanceof PendingIntent) {
                return (PendingIntent) v;
            }
        } catch (Exception ignored) {
        }
        return null;
    }

    private static boolean matchesAny(String text, String... keywords) {
        for (String kw : keywords) {
            if (text.contains(kw)) return true;
        }
        return false;
    }

    private void pruneStaleCalls() {
        long now = System.currentTimeMillis();
        Iterator<Map.Entry<String, ActiveCall>> it = activeCalls.entrySet().iterator();
        while (it.hasNext()) {
            Map.Entry<String, ActiveCall> e = it.next();
            if (now - e.getValue().updatedAtMs > MAX_CALL_TTL_MS) {
                it.remove();
            }
        }
        while (activeCalls.size() > MAX_ACTIVE_CALLS) {
            String oldestKey = null;
            long oldestTs = Long.MAX_VALUE;
            for (Map.Entry<String, ActiveCall> e : activeCalls.entrySet()) {
                if (e.getValue().updatedAtMs < oldestTs) {
                    oldestTs = e.getValue().updatedAtMs;
                    oldestKey = e.getKey();
                }
            }
            if (oldestKey != null) {
                activeCalls.remove(oldestKey);
            } else {
                break;
            }
        }
    }

    private boolean hasCallForPkg(String pkg) {
        for (ActiveCall c : activeCalls.values()) {
            if (pkg.equals(c.pkg)) return true;
        }
        return false;
    }

    private void handleCallNotification(StatusBarNotification sbn) {
        Notification n = sbn.getNotification();
        if (n == null) return;
        String key = sbn.getKey();
        String pkg = sbn.getPackageName();
        if (key == null || pkg == null) return;

        Bundle extras = n.extras != null ? n.extras : Bundle.EMPTY;

        // Resolve caller name & subtitle
        String caller = "";
        CharSequence titleCs = extras.getCharSequence(Notification.EXTRA_TITLE);
        if (titleCs != null) caller = titleCs.toString().trim();
        if (caller.isEmpty()) {
            try {
                Object pObj = extras.get("android.callPerson");
                if (pObj instanceof Person) {
                    CharSequence pn = ((Person) pObj).getName();
                    if (pn != null) caller = pn.toString().trim();
                }
            } catch (Exception ignored) {
            }
        }
        String subtitle = "";
        CharSequence textCs = extras.getCharSequence(Notification.EXTRA_TEXT);
        if (textCs != null) subtitle = textCs.toString().trim();
        String appLabel = resolveAppLabel(pkg);
        if (caller.isEmpty()) caller = appLabel;

        boolean isVideo = false;
        try {
            isVideo = extras.getBoolean("android.callIsVideo", false);
        } catch (Exception ignored) {
        }
        String subLower = subtitle.toLowerCase(Locale.ROOT);
        if (!isVideo && (subLower.contains("video") || subLower.contains("wideo"))) {
            isVideo = true;
        }

        // Extract PendingIntents from Android 12+ CallStyle extras first
        PendingIntent answerPi = getParcelablePendingIntent(extras, "android.answerIntent");
        PendingIntent declinePi = getParcelablePendingIntent(extras, "android.declineIntent");
        PendingIntent hangUpPi = getParcelablePendingIntent(extras, "android.hangUpIntent");

        // Fallback: inspect Notification.Action[] buttons
        if (n.actions != null && n.actions.length > 0) {
            for (Notification.Action act : n.actions) {
                if (act == null || act.actionIntent == null) continue;
                String actTitle = act.title != null
                        ? act.title.toString().toLowerCase(Locale.ROOT).trim()
                        : "";
                if (answerPi == null && matchesAny(actTitle,
                        "answer", "accept", "odbierz", "odeb", "pick up", "join")) {
                    answerPi = act.actionIntent;
                } else if (declinePi == null && matchesAny(actTitle,
                        "decline", "reject", "odrzu", "dismiss", "ignore", "deny")) {
                    declinePi = act.actionIntent;
                } else if (hangUpPi == null && matchesAny(actTitle,
                        "hang up", "hangup", "end call", "rozłącz", "rozlacz",
                        "zakończ", "zakoncz", "end", "leave")) {
                    hangUpPi = act.actionIntent;
                }
            }
            // Positional fallback for 2-action incoming call notifications in unknown locales
            if (answerPi == null && declinePi == null && hangUpPi == null
                    && n.actions.length == 2
                    && (n.fullScreenIntent != null || Notification.CATEGORY_CALL.equals(n.category))) {
                if (n.actions[0] != null && n.actions[0].actionIntent != null) {
                    declinePi = n.actions[0].actionIntent;
                }
                if (n.actions[1] != null && n.actions[1].actionIntent != null) {
                    answerPi = n.actions[1].actionIntent;
                }
            }
        }

        // Determine call state ("ringing" vs "active")
        String newState;
        if (answerPi != null) {
            newState = "ringing";
        } else if (hangUpPi != null) {
            newState = "active";
        } else if (declinePi != null && !hasCallForPkg(pkg) && n.fullScreenIntent != null) {
            newState = "ringing";
        } else if (activeCalls.containsKey(key) || hasCallForPkg(pkg)) {
            newState = "active";
        } else if (n.fullScreenIntent != null && Notification.CATEGORY_CALL.equals(n.category)) {
            newState = "ringing";
        } else {
            // E.g. missed call notification — let standard notification flow handle it
            return;
        }

        pruneStaleCalls();

        ActiveCall prev = activeCalls.get(key);
        boolean changed = (prev == null)
                || !newState.equals(prev.state)
                || !caller.equals(prev.caller)
                || (isVideo != prev.isVideo)
                || ((answerPi != null) != (prev.answerIntent != null))
                || ((declinePi != null) != (prev.declineIntent != null))
                || ((hangUpPi != null) != (prev.hangUpIntent != null));

        ActiveCall call = (prev != null) ? prev : new ActiveCall(key, pkg, appLabel);
        call.state = newState;
        call.caller = caller;
        call.subtitle = subtitle;
        call.isVideo = isVideo;
        call.answerIntent = answerPi;
        call.declineIntent = declinePi;
        call.hangUpIntent = hangUpPi;
        call.contentIntent = n.contentIntent != null ? n.contentIntent : n.fullScreenIntent;
        call.updatedAtMs = System.currentTimeMillis();
        activeCalls.put(key, call);

        if (changed) {
            Log.i(TAG, "Call state=" + newState + " pkg=" + pkg + " caller=" + caller
                    + " answer=" + (answerPi != null) + " decline=" + (declinePi != null)
                    + " hangup=" + (hangUpPi != null));
            sendCallStateAsync(newState, call);
        }
    }

    private ActiveCall resolveCallByKey(String key) {
        if (key != null && !key.isEmpty()) {
            ActiveCall c = activeCalls.get(key);
            if (c != null) return c;
        }
        // Fallback: pick most recently updated ringing/active call
        ActiveCall best = null;
        for (ActiveCall c : activeCalls.values()) {
            if (best == null || c.updatedAtMs > best.updatedAtMs) {
                best = c;
            }
        }
        return best;
    }

    private void handleCallAction(String key, String action) {
        ActiveCall call = resolveCallByKey(key);
        if (call == null) {
            Log.w(TAG, "CALL_ACTION '" + action + "' ignored: no active call for key=" + key);
            return;
        }
        PendingIntent target = null;
        if ("answer".equals(action)) {
            target = call.answerIntent != null ? call.answerIntent : call.contentIntent;
        } else if ("decline".equals(action)) {
            target = call.declineIntent != null ? call.declineIntent : call.hangUpIntent;
        } else if ("hangup".equals(action)) {
            target = call.hangUpIntent != null ? call.hangUpIntent : call.declineIntent;
        }
        if (target == null) {
            Log.w(TAG, "CALL_ACTION '" + action + "' has no PendingIntent for pkg=" + call.pkg);
            return;
        }
        try {
            target.send();
            Log.i(TAG, "Dispatched CALL_ACTION '" + action + "' for pkg=" + call.pkg);
        } catch (PendingIntent.CanceledException ce) {
            Log.w(TAG, "PendingIntent canceled for '" + action + "': " + ce.getMessage());
            activeCalls.remove(call.key);
            sendCallStateAsync("ended", call);
        } catch (Exception e) {
            Log.w(TAG, "Failed invoking PendingIntent for '" + action + "': " + e.getMessage());
        }
    }

    private void sendCallStateAsync(String state, ActiveCall call) {
        try {
            JSONObject obj = new JSONObject();
            obj.put("type", "call_state");
            obj.put("state", state);
            obj.put("key", call.key);
            obj.put("pkg", call.pkg);
            obj.put("app", call.app);
            obj.put("caller", call.caller != null ? call.caller : call.app);
            obj.put("subtitle", call.subtitle != null ? call.subtitle : "");
            obj.put("isVideo", call.isVideo);
            obj.put("canAnswer", call.answerIntent != null || call.contentIntent != null);
            obj.put("canDecline", call.declineIntent != null);
            obj.put("canHangup", call.hangUpIntent != null || call.declineIntent != null);
            obj.put("ts", System.currentTimeMillis());
            sendJsonAsync(obj);
        } catch (Exception e) {
            Log.w(TAG, "Failed encoding call_state JSON: " + e.getMessage());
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
