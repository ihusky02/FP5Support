package com.fp5.appsupport.bridge;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;

/**
 * Notifies Sailfish OS fp5-appsupport-notifd immediately whenever an Android app
 * is installed, updated, or removed so native launcher icons sync on demand.
 */
public class PackageChangeReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null) return;
        Uri data = intent.getData();
        String pkg = data != null ? data.getSchemeSpecificPart() : "";
        FP5NotificationListener.sendEventAsync("pkg_changed", pkg);
    }
}
