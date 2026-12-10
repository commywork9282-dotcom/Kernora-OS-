// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

package org.kernora.android.notify;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.PendingIntent;
import android.app.Person;
import android.app.RemoteInput;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.LauncherApps;
import android.content.pm.PackageManager;
import android.content.pm.ShortcutInfo;
import android.graphics.Bitmap;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.Icon;
import android.os.Bundle;
import android.os.Parcelable;
import android.service.notification.NotificationListenerService.Ranking;
import android.service.notification.StatusBarNotification;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.List;

final class Codec {
    static final int ANSWER = -10;
    static final int DECLINE = -11;
    static final int HANG_UP = -12;

    private static final int ICON = 192;
    private static final int SMALL = 96;
    private static final int AVATAR = 160;
    private static final int PICTURE = 1080;

    private Codec() {
    }

    static JSONObject encode(Context context, StatusBarNotification sbn, Ranking ranking, Images.Batch images) throws JSONException {
        Notification n = sbn.getNotification();
        Bundle e = n.extras != null ? n.extras : new Bundle();
        JSONObject o = new JSONObject();
        String pkg = sbn.getPackageName();
        o.put("key", sbn.getKey());
        o.put("pkg", pkg);
        o.put("id", sbn.getId());
        o.put("tag", text(sbn.getTag()));
        o.put("app", appName(context, pkg, e));
        o.put("postTime", sbn.getPostTime());
        o.put("when", n.when);
        o.put("showWhen", e.getBoolean(Notification.EXTRA_SHOW_WHEN, n.when != 0));
        o.put("chronometer", e.getBoolean(Notification.EXTRA_SHOW_CHRONOMETER));
        o.put("countDown", e.getBoolean(Notification.EXTRA_CHRONOMETER_COUNT_DOWN));
        o.put("ongoing", (n.flags & Notification.FLAG_ONGOING_EVENT) != 0);
        o.put("clearable", sbn.isClearable());
        o.put("foreground", (n.flags & Notification.FLAG_FOREGROUND_SERVICE) != 0);
        o.put("onlyAlertOnce", (n.flags & Notification.FLAG_ONLY_ALERT_ONCE) != 0);
        o.put("autoCancel", (n.flags & Notification.FLAG_AUTO_CANCEL) != 0);
        o.put("insistent", (n.flags & Notification.FLAG_INSISTENT) != 0);
        o.put("summary", (n.flags & Notification.FLAG_GROUP_SUMMARY) != 0);
        o.put("groupKey", text(sbn.getGroupKey()));
        o.put("group", text(n.getGroup()));
        o.put("sortKey", text(n.getSortKey()));
        o.put("category", text(n.category));
        o.put("color", n.color);
        o.put("colorized", e.getBoolean(Notification.EXTRA_COLORIZED));
        o.put("visibility", n.visibility);
        o.put("number", n.number);
        o.put("timeoutAfter", n.getTimeoutAfter());
        o.put("hasContent", n.contentIntent != null);
        o.put("fullScreen", n.fullScreenIntent != null);
        o.put("template", text(e.getString(Notification.EXTRA_TEMPLATE)));
        o.put("title", text(e.getCharSequence(Notification.EXTRA_TITLE)));
        o.put("titleBig", text(e.getCharSequence(Notification.EXTRA_TITLE_BIG)));
        o.put("text", text(e.getCharSequence(Notification.EXTRA_TEXT)));
        o.put("subText", text(e.getCharSequence(Notification.EXTRA_SUB_TEXT)));
        o.put("summaryText", text(e.getCharSequence(Notification.EXTRA_SUMMARY_TEXT)));
        o.put("infoText", text(e.getCharSequence(Notification.EXTRA_INFO_TEXT)));
        o.put("bigText", text(e.getCharSequence(Notification.EXTRA_BIG_TEXT)));
        o.put("verification", text(e.getCharSequence("android.verificationText")));
        CharSequence[] lines = e.getCharSequenceArray(Notification.EXTRA_TEXT_LINES);
        JSONArray lineArray = new JSONArray();
        if (lines != null) {
            for (CharSequence line : lines) {
                lineArray.put(text(line));
            }
        }
        o.put("lines", lineArray);
        o.put("progress", e.getInt(Notification.EXTRA_PROGRESS));
        o.put("progressMax", e.getInt(Notification.EXTRA_PROGRESS_MAX));
        o.put("progressIndeterminate", e.getBoolean(Notification.EXTRA_PROGRESS_INDETERMINATE));

        o.put("smallIcon", images.icon(context, n.getSmallIcon(), SMALL));
        o.put("appIcon", appIcon(context, pkg, images));
        o.put("largeIcon", images.icon(context, n.getLargeIcon(), ICON));
        Icon bigLarge = e.getParcelable(Notification.EXTRA_LARGE_ICON_BIG);
        o.put("largeIconBig", images.icon(context, bigLarge, ICON));
        o.put("picture", picture(context, e, images));
        o.put("pictureCollapsed", e.getBoolean("android.showBigPictureWhenCollapsed"));
        o.put("largeIconBigSet", e.containsKey(Notification.EXTRA_LARGE_ICON_BIG));

        o.put("conversationTitle", text(e.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE)));
        o.put("groupConversation", e.getBoolean(Notification.EXTRA_IS_GROUP_CONVERSATION));
        Icon conversationIcon = e.getParcelable("android.conversationIcon");
        String conversationImage = images.icon(context, conversationIcon, AVATAR);
        if (conversationImage.isEmpty() && ranking != null) {
            conversationImage = shortcutIcon(context, ranking.getConversationShortcutInfo(), images);
        }
        o.put("conversationIcon", conversationImage);
        Person self = e.getParcelable(Notification.EXTRA_MESSAGING_PERSON);
        o.put("self", person(context, self, images));
        o.put("messages", messages(context, e.getParcelableArray(Notification.EXTRA_MESSAGES), images));
        o.put("history", messages(context, e.getParcelableArray(Notification.EXTRA_HISTORIC_MESSAGES), images));
        CharSequence[] remoteHistory = e.getCharSequenceArray(Notification.EXTRA_REMOTE_INPUT_HISTORY);
        JSONArray remoteArray = new JSONArray();
        if (remoteHistory != null) {
            for (CharSequence item : remoteHistory) {
                remoteArray.put(text(item));
            }
        }
        o.put("remoteHistory", remoteArray);

        o.put("callType", e.getInt("android.callType", 0));
        Person caller = e.getParcelable("android.callPerson");
        o.put("caller", person(context, caller, images));
        o.put("canAnswer", e.getParcelable("android.answerIntent") != null);
        o.put("canDecline", e.getParcelable("android.declineIntent") != null);
        o.put("canHangUp", e.getParcelable("android.hangUpIntent") != null);
        o.put("video", e.getBoolean("android.callIsVideo"));

        o.put("media", e.getParcelable(Notification.EXTRA_MEDIA_SESSION) != null);
        int[] compact = e.getIntArray(Notification.EXTRA_COMPACT_ACTIONS);
        JSONArray compactArray = new JSONArray();
        if (compact != null) {
            for (int index : compact) {
                compactArray.put(index);
            }
        }
        o.put("compactActions", compactArray);

        o.put("actions", actions(context, n, images));
        if (ranking != null) {
            o.put("importance", ranking.getImportance());
            o.put("rank", ranking.getRank());
            o.put("ambient", ranking.isAmbient());
            o.put("conversation", ranking.isConversation());
            o.put("badge", ranking.canShowBadge());
            o.put("suspended", ranking.isSuspended());
            o.put("lastAlerted", ranking.getLastAudiblyAlertedMillis());
            Boolean interruptive = flag(ranking, "isInterruptive");
            if (interruptive == null) {
                interruptive = flag(ranking, "visuallyInterruptive");
            }
            if (interruptive != null) {
                o.put("interruptive", interruptive.booleanValue());
            }
            NotificationChannel channel = ranking.getChannel();
            if (channel != null) {
                o.put("channel", channel.getId());
                o.put("channelName", text(channel.getName()));
                o.put("channelImportance", channel.getImportance());
                o.put("blockable", blockable(channel));
                o.put("importantConversation", channel.isImportantConversation());
            }
            ShortcutInfo shortcut = ranking.getConversationShortcutInfo();
            o.put("conversationGuts", ranking.isConversation() && shortcut != null);
            o.put("conversationName", text(conversationName(shortcut, e)));
            JSONArray replies = new JSONArray();
            List<CharSequence> smart = ranking.getSmartReplies();
            if (smart != null) {
                for (CharSequence item : smart) {
                    replies.put(text(item));
                }
            }
            o.put("smartReplies", replies);
        }
        return o;
    }

    static CharSequence conversationName(ShortcutInfo shortcut, Bundle e) {
        if (shortcut != null) {
            CharSequence label = shortcut.getLongLabel();
            if (label == null || label.length() == 0) {
                label = shortcut.getShortLabel();
            }
            if (label != null) {
                return label;
            }
        }
        CharSequence name = e.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE);
        if (name == null || name.length() == 0) {
            name = e.getCharSequence(Notification.EXTRA_TITLE);
        }
        return name;
    }

    private static String shortcutIcon(Context context, ShortcutInfo info, Images.Batch images) {
        if (info == null) {
            return "";
        }
        try {
            LauncherApps launcher = context.getSystemService(LauncherApps.class);
            Drawable drawable = launcher != null ? launcher.getShortcutIconDrawable(info, 0) : null;
            return drawable != null ? images.drawable(drawable, AVATAR) : "";
        } catch (RuntimeException e) {
            return "";
        }
    }

    private static Boolean flag(Ranking ranking, String name) {
        try {
            Object value = Ranking.class.getMethod(name).invoke(ranking);
            return value instanceof Boolean ? (Boolean) value : null;
        } catch (ReflectiveOperationException | RuntimeException e) {
            return null;
        }
    }

    static PendingIntent specialIntent(Notification n, int index) {
        Bundle e = n.extras;
        if (e == null) {
            return null;
        }
        switch (index) {
            case ANSWER:
                return e.getParcelable("android.answerIntent");
            case DECLINE:
                return e.getParcelable("android.declineIntent");
            case HANG_UP:
                return e.getParcelable("android.hangUpIntent");
            default:
                return null;
        }
    }

    private static String picture(Context context, Bundle e, Images.Batch images) {
        Object picture = e.get(Notification.EXTRA_PICTURE);
        if (picture instanceof Bitmap) {
            return images.bitmap(Images.fit((Bitmap) picture, PICTURE), true);
        }
        Object icon = e.get("android.pictureIcon");
        if (icon instanceof Icon) {
            Bitmap bitmap = Images.render(context, (Icon) icon, PICTURE);
            return bitmap == null ? "" : images.bitmap(bitmap, true);
        }
        return "";
    }

    private static JSONArray actions(Context context, Notification n, Images.Batch images) throws JSONException {
        JSONArray out = new JSONArray();
        if (n.actions == null) {
            return out;
        }
        for (int i = 0; i < n.actions.length; i++) {
            Notification.Action action = n.actions[i];
            JSONObject a = new JSONObject();
            a.put("index", i);
            a.put("title", text(action.title));
            a.put("icon", images.icon(context, action.getIcon(), SMALL));
            a.put("semantic", action.getSemanticAction());
            a.put("contextual", action.isContextual());
            a.put("auth", action.isAuthenticationRequired());
            Bundle extras = action.getExtras();
            a.put("priority", extras != null && extras.getBoolean("key_action_priority"));
            RemoteInput[] inputs = action.getRemoteInputs();
            if (inputs != null && inputs.length > 0) {
                RemoteInput input = inputs[0];
                a.put("reply", true);
                a.put("replyLabel", text(input.getLabel()));
                a.put("freeForm", input.getAllowFreeFormInput());
                JSONArray choices = new JSONArray();
                CharSequence[] list = input.getChoices();
                if (list != null) {
                    for (CharSequence choice : list) {
                        choices.put(text(choice));
                    }
                }
                a.put("choices", choices);
            }
            out.put(a);
        }
        return out;
    }

    private static JSONArray messages(Context context, Parcelable[] bundles, Images.Batch images) throws JSONException {
        JSONArray out = new JSONArray();
        if (bundles == null) {
            return out;
        }
        List<Notification.MessagingStyle.Message> list = Notification.MessagingStyle.Message.getMessagesFromBundleArray(bundles);
        for (Notification.MessagingStyle.Message message : list) {
            JSONObject m = new JSONObject();
            m.put("text", text(message.getText()));
            m.put("time", message.getTimestamp());
            m.put("sender", person(context, message.getSenderPerson(), images));
            m.put("mime", text(message.getDataMimeType()));
            m.put("data", message.getDataUri() != null);
            out.put(m);
        }
        return out;
    }

    private static JSONObject person(Context context, Person person, Images.Batch images) throws JSONException {
        JSONObject p = new JSONObject();
        if (person == null) {
            return p;
        }
        p.put("name", text(person.getName()));
        p.put("key", text(person.getKey()));
        p.put("important", person.isImportant());
        p.put("icon", images.icon(context, person.getIcon(), AVATAR));
        return p;
    }

    private static boolean blockable(NotificationChannel channel) {
        try {
            boolean locked = (boolean) NotificationChannel.class.getMethod("isImportanceLockedByCriticalDeviceFunction").invoke(channel);
            boolean allowed = (boolean) NotificationChannel.class.getMethod("isBlockable").invoke(channel);
            return !locked || allowed;
        } catch (ReflectiveOperationException | RuntimeException e) {
            return true;
        }
    }

    private static String appIcon(Context context, String pkg, Images.Batch images) {
        try {
            return images.drawable(context.getPackageManager().getApplicationIcon(pkg), ICON);
        } catch (PackageManager.NameNotFoundException | RuntimeException ex) {
            return "";
        }
    }

    private static String appName(Context context, String pkg, Bundle e) {
        CharSequence substitute = e.getCharSequence("android.substName");
        if (substitute != null && substitute.length() > 0) {
            return substitute.toString();
        }
        try {
            PackageManager manager = context.getPackageManager();
            ApplicationInfo info = manager.getApplicationInfo(pkg, 0);
            return text(manager.getApplicationLabel(info));
        } catch (PackageManager.NameNotFoundException | RuntimeException ex) {
            return pkg;
        }
    }

    static String text(Object value) {
        return value == null ? "" : value.toString();
    }
}
