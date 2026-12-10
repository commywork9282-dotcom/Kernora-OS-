// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

package org.kernora.android.notify;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.RemoteInput;
import android.content.ComponentName;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.Looper;
import android.provider.Settings;
import android.text.TextUtils;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;
import android.util.Log;

import java.lang.reflect.Method;
import java.util.HashMap;
import java.util.Map;

public class Listener extends NotificationListenerService {
    static final String TAG = "KernoraNotify";

    private final Handler main = new Handler(Looper.getMainLooper());
    private HandlerThread thread;
    private Handler worker;
    private HostLink link;
    private Media media;
    private volatile boolean connected;
    private final Map<String, Integer> importance = new HashMap<>();

    private static int state(Ranking ranking) {
        NotificationChannel channel = ranking.getChannel();
        return ranking.getImportance() * 2 + (channel != null && channel.isImportantConversation() ? 1 : 0);
    }

    @Override
    public void onCreate() {
        super.onCreate();
        thread = new HandlerThread("kernora-notify");
        thread.start();
        worker = new Handler(thread.getLooper());
        link = new HostLink(this, worker);
        media = new Media(this, link, worker);
    }

    @Override
    public void onDestroy() {
        connected = false;
        link.stop();
        media.stop();
        thread.quitSafely();
        super.onDestroy();
    }

    @Override
    public void onListenerConnected() {
        connected = true;
        link.start();
    }

    @Override
    public void onListenerDisconnected() {
        connected = false;
        link.stop();
        media.stop();
        requestRebind(new ComponentName(this, Listener.class));
    }

    @Override
    public void onNotificationPosted(StatusBarNotification sbn, RankingMap rankingMap) {
        posted(sbn, rankingMap, false);
    }

    private void posted(StatusBarNotification sbn, RankingMap rankingMap, boolean resync) {
        if (sbn == null || getPackageName().equals(sbn.getPackageName())) {
            return;
        }
        Ranking ranking = new Ranking();
        if (rankingMap == null || !rankingMap.getRanking(sbn.getKey(), ranking)) {
            ranking = null;
        }
        final Ranking current = ranking;
        if (current != null) {
            importance.put(sbn.getKey(), state(current));
        }
        worker.post(() -> {
            link.post(sbn, current, resync);
            media.track(sbn);
        });
    }

    @Override
    public void onNotificationRemoved(StatusBarNotification sbn, RankingMap rankingMap, int reason) {
        if (sbn == null || getPackageName().equals(sbn.getPackageName())) {
            return;
        }
        importance.remove(sbn.getKey());
        worker.post(() -> {
            link.remove(sbn.getKey(), reason);
            media.forget(sbn.getKey());
        });
    }

    @Override
    public void onNotificationRankingUpdate(RankingMap rankingMap) {
        if (rankingMap == null || !connected) {
            return;
        }
        Ranking ranking = new Ranking();
        for (String key : rankingMap.getOrderedKeys()) {
            Integer known = importance.get(key);
            if (known == null || !rankingMap.getRanking(key, ranking) || state(ranking) == known) {
                continue;
            }
            StatusBarNotification sbn = find(key);
            if (sbn != null) {
                posted(sbn, rankingMap, true);
            }
        }
    }

    void resync() {
        main.post(() -> {
            if (!connected) {
                return;
            }
            StatusBarNotification[] active;
            RankingMap rankings;
            try {
                active = getActiveNotifications();
                rankings = getCurrentRanking();
            } catch (RuntimeException e) {
                Log.w(TAG, "resync", e);
                return;
            }
            if (active == null) {
                return;
            }
            for (StatusBarNotification sbn : active) {
                posted(sbn, rankings, true);
            }
        });
    }

    void command(String verb, String key, int index, String text, long value) {
        main.post(() -> run(verb, key, index, text, value));
    }

    private StatusBarNotification find(String key) {
        try {
            StatusBarNotification[] found = getActiveNotifications(new String[] {key});
            return found != null && found.length > 0 ? found[0] : null;
        } catch (RuntimeException e) {
            Log.w(TAG, "find " + key, e);
            return null;
        }
    }

    private void run(String verb, String key, int index, String text, long value) {
        if (!connected) {
            return;
        }
        if ("media".equals(verb)) {
            worker.post(() -> media.control(key, text, value));
            return;
        }
        StatusBarNotification sbn = find(key);
        if (sbn == null) {
            return;
        }
        Notification n = sbn.getNotification();
        try {
            switch (verb) {
                case "click":
                    if (n.contentIntent != null) {
                        send(n.contentIntent, null);
                    }
                    if ((n.flags & Notification.FLAG_AUTO_CANCEL) != 0) {
                        cancelNotification(key);
                    }
                    break;
                case "action":
                    PendingIntent special = Codec.specialIntent(n, index);
                    if (special != null) {
                        send(special, null);
                    } else if (n.actions != null && index >= 0 && index < n.actions.length) {
                        send(n.actions[index].actionIntent, null);
                    }
                    break;
                case "reply":
                    reply(n, index, text, value != 0);
                    break;
                case "dismiss":
                    cancelNotification(key);
                    break;
                case "snooze":
                    snoozeNotification(key, value);
                    break;
                case "importance":
                    setImportance(sbn, (int) value);
                    break;
                case "conversation":
                    setConversation(sbn, (int) value);
                    break;
                case "app":
                    manager("setNotificationsEnabledForPackage", String.class, int.class, boolean.class)
                            .invoke(notificationManager(), sbn.getPackageName(), sbn.getUid(), value != 0);
                    break;
                case "settings":
                    openSettings(sbn);
                    break;
                default:
                    break;
            }
        } catch (ReflectiveOperationException | RuntimeException e) {
            Log.w(TAG, verb + " " + key, e);
        }
    }

    private static Object notificationManager() throws ReflectiveOperationException {
        IBinder binder = (IBinder) Class.forName("android.os.ServiceManager").getMethod("getService", String.class).invoke(null, "notification");
        return Class.forName("android.app.INotificationManager$Stub").getMethod("asInterface", IBinder.class).invoke(null, binder);
    }

    private static Method manager(String name, Class<?>... types) throws ReflectiveOperationException {
        return Class.forName("android.app.INotificationManager").getMethod(name, types);
    }

    private void setImportance(StatusBarNotification sbn, int value) throws ReflectiveOperationException {
        Ranking ranking = new Ranking();
        RankingMap map = getCurrentRanking();
        if (map == null || !map.getRanking(sbn.getKey(), ranking) || ranking.getChannel() == null) {
            return;
        }
        NotificationChannel channel = ranking.getChannel();
        channel.setImportance(value);
        NotificationChannel.class.getMethod("lockFields", int.class).invoke(channel, 4);
        manager("updateNotificationChannelForPackage", String.class, int.class, NotificationChannel.class)
                .invoke(notificationManager(), sbn.getPackageName(), sbn.getUid(), channel);
    }

    private static void important(NotificationChannel channel, boolean value) throws ReflectiveOperationException {
        NotificationChannel.class.getMethod("setImportantConversation", boolean.class).invoke(channel, value);
    }

    private void setConversation(StatusBarNotification sbn, int action) throws ReflectiveOperationException {
        Ranking ranking = new Ranking();
        RankingMap map = getCurrentRanking();
        if (map == null || !map.getRanking(sbn.getKey(), ranking) || ranking.getChannel() == null) {
            return;
        }
        Object service = notificationManager();
        NotificationChannel channel = ranking.getChannel();
        String conversation = sbn.getNotification().getShortcutId();
        if (TextUtils.isEmpty(channel.getConversationId()) && !TextUtils.isEmpty(conversation)
                && ranking.getConversationShortcutInfo() != null) {
            CharSequence name = Codec.conversationName(ranking.getConversationShortcutInfo(), sbn.getNotification().extras);
            channel.setName(TextUtils.isEmpty(name) ? "fallback" : name);
            manager("createConversationNotificationChannelForPackage", String.class, int.class, NotificationChannel.class, String.class)
                    .invoke(service, sbn.getPackageName(), sbn.getUid(), channel, conversation);
            Object created = manager("getConversationNotificationChannel", String.class, int.class, String.class, String.class, boolean.class, String.class)
                    .invoke(service, getPackageName(), sbn.getUserId(), sbn.getPackageName(), channel.getId(), false, conversation);
            if (created instanceof NotificationChannel) {
                channel = (NotificationChannel) created;
            }
        }
        int original = channel.getImportance();
        try {
            original = (int) NotificationChannel.class.getMethod("getOriginalImportance").invoke(channel);
        } catch (ReflectiveOperationException e) {
            Log.w(TAG, "original importance", e);
        }
        if (action == 2) {
            important(channel, true);
            channel.setAllowBubbles(true);
            channel.setImportance(Math.max(original, NotificationManager.IMPORTANCE_DEFAULT));
        } else if (action == 4) {
            if (channel.getImportance() == NotificationManager.IMPORTANCE_UNSPECIFIED
                    || channel.getImportance() >= NotificationManager.IMPORTANCE_DEFAULT) {
                channel.setImportance(NotificationManager.IMPORTANCE_LOW);
            }
            if (channel.isImportantConversation()) {
                important(channel, false);
                channel.setAllowBubbles(false);
            }
        } else {
            channel.setImportance(Math.max(original, NotificationManager.IMPORTANCE_DEFAULT));
            if (channel.isImportantConversation()) {
                important(channel, false);
                channel.setAllowBubbles(false);
            }
        }
        manager("updateNotificationChannelForPackage", String.class, int.class, NotificationChannel.class)
                .invoke(service, sbn.getPackageName(), sbn.getUid(), channel);
    }

    private void openSettings(StatusBarNotification sbn) {
        Intent intent = new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS);
        intent.putExtra(Settings.EXTRA_APP_PACKAGE, sbn.getPackageName());
        intent.putExtra("app_uid", sbn.getUid());
        Ranking ranking = new Ranking();
        RankingMap map = getCurrentRanking();
        if (map != null && map.getRanking(sbn.getKey(), ranking) && ranking.getChannel() != null) {
            String channel = ranking.getChannel().getId();
            Bundle args = new Bundle();
            args.putString(":settings:fragment_args_key", channel);
            intent.putExtra(":settings:fragment_args_key", channel);
            intent.putExtra(":settings:show_fragment_args", args);
        }
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(intent);
    }

    private void reply(Notification n, int index, String text, boolean choice) {
        if (n.actions == null) {
            return;
        }
        Notification.Action action = null;
        if (index >= 0 && index < n.actions.length && n.actions[index].getRemoteInputs() != null) {
            action = n.actions[index];
        } else {
            for (Notification.Action candidate : n.actions) {
                RemoteInput[] inputs = candidate.getRemoteInputs();
                if (inputs != null && inputs.length > 0) {
                    action = candidate;
                    break;
                }
            }
        }
        if (action == null || action.actionIntent == null) {
            return;
        }
        RemoteInput[] inputs = action.getRemoteInputs();
        Bundle results = new Bundle();
        for (RemoteInput input : inputs) {
            if (input.getAllowFreeFormInput() || choice) {
                results.putCharSequence(input.getResultKey(), text);
                break;
            }
        }
        Intent fill = new Intent();
        RemoteInput.addResultsToIntent(inputs, fill, results);
        RemoteInput.setResultsSource(fill, choice ? RemoteInput.SOURCE_CHOICE : RemoteInput.SOURCE_FREE_FORM_INPUT);
        send(action.actionIntent, fill);
    }

    private void send(PendingIntent intent, Intent fill) {
        if (intent == null) {
            return;
        }
        Bundle options = null;
        try {
            android.app.ActivityOptions activity = android.app.ActivityOptions.makeBasic();
            Method allow = android.app.ActivityOptions.class.getMethod("setPendingIntentBackgroundActivityLaunchAllowed", boolean.class);
            allow.invoke(activity, true);
            options = activity.toBundle();
        } catch (ReflectiveOperationException | RuntimeException e) {
            options = null;
        }
        try {
            intent.send(this, 0, fill, null, null, null, options);
        } catch (PendingIntent.CanceledException e) {
            Log.w(TAG, "canceled intent", e);
        }
    }
}
