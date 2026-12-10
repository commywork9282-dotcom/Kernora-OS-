// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

package org.kernora.android.notify;

import android.app.Notification;
import android.content.Context;
import android.graphics.Bitmap;
import android.media.MediaMetadata;
import android.media.session.MediaController;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Bundle;
import android.os.Handler;
import android.service.notification.StatusBarNotification;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.Map;

final class Media {
    private static final int ART = 512;

    private final Context context;
    private final HostLink link;
    private final Handler worker;
    private final Map<String, Session> sessions = new HashMap<>();

    Media(Context context, HostLink link, Handler worker) {
        this.context = context;
        this.link = link;
        this.worker = worker;
    }

    void track(StatusBarNotification sbn) {
        Bundle e = sbn.getNotification().extras;
        MediaSession.Token token = e != null ? e.getParcelable(Notification.EXTRA_MEDIA_SESSION) : null;
        Session session = sessions.get(sbn.getKey());
        if (token == null) {
            if (session != null) {
                forget(sbn.getKey());
            }
            return;
        }
        if (session != null && session.token.equals(token)) {
            session.notification = sbn;
            session.send();
            return;
        }
        if (session != null) {
            forget(sbn.getKey());
        }
        try {
            Session fresh = new Session(sbn, token);
            sessions.put(sbn.getKey(), fresh);
            fresh.send();
        } catch (RuntimeException ex) {
            Log.w(Listener.TAG, "media " + sbn.getKey(), ex);
        }
    }

    void forget(String key) {
        Session session = sessions.remove(key);
        if (session != null) {
            session.controller.unregisterCallback(session);
            link.mediaGone(key);
        }
    }

    void stop() {
        worker.post(() -> {
            for (Session session : sessions.values()) {
                session.controller.unregisterCallback(session);
            }
            sessions.clear();
        });
    }

    void control(String key, String verb, long value) {
        Session session = sessions.get(key);
        if (session == null) {
            return;
        }
        MediaController.TransportControls controls = session.controller.getTransportControls();
        switch (verb == null ? "" : verb) {
            case "play":
                controls.play();
                break;
            case "pause":
                controls.pause();
                break;
            case "toggle":
                PlaybackState state = session.controller.getPlaybackState();
                if (state != null && state.getState() == PlaybackState.STATE_PLAYING) {
                    controls.pause();
                } else {
                    controls.play();
                }
                break;
            case "next":
                controls.skipToNext();
                break;
            case "previous":
                controls.skipToPrevious();
                break;
            case "stop":
                controls.stop();
                break;
            case "seek":
                controls.seekTo(Math.max(0, value));
                break;
            default:
                if (verb != null && verb.startsWith("custom:")) {
                    controls.sendCustomAction(verb.substring(7), null);
                }
                break;
        }
    }

    private final class Session extends MediaController.Callback {
        final MediaSession.Token token;
        final MediaController controller;
        StatusBarNotification notification;

        Session(StatusBarNotification sbn, MediaSession.Token token) {
            this.token = token;
            this.notification = sbn;
            this.controller = new MediaController(context, token);
            controller.registerCallback(this, worker);
        }

        @Override
        public void onPlaybackStateChanged(PlaybackState state) {
            send();
        }

        @Override
        public void onMetadataChanged(MediaMetadata metadata) {
            send();
        }

        @Override
        public void onSessionDestroyed() {
            forget(notification.getKey());
        }

        void send() {
            try {
                Images.Batch images = link.images().batch();
                JSONObject json = encode(images);
                link.media(notification.getKey(), json, images.fresh());
            } catch (JSONException | RuntimeException ex) {
                Log.w(Listener.TAG, "media send", ex);
            }
        }

        private JSONObject encode(Images.Batch images) throws JSONException {
            JSONObject o = new JSONObject();
            o.put("pkg", controller.getPackageName());
            MediaMetadata metadata = controller.getMetadata();
            if (metadata != null) {
                o.put("title", Codec.text(metadata.getText(MediaMetadata.METADATA_KEY_TITLE)));
                o.put("artist", Codec.text(metadata.getText(MediaMetadata.METADATA_KEY_ARTIST)));
                o.put("album", Codec.text(metadata.getText(MediaMetadata.METADATA_KEY_ALBUM)));
                o.put("displayTitle", Codec.text(metadata.getText(MediaMetadata.METADATA_KEY_DISPLAY_TITLE)));
                o.put("displaySubtitle", Codec.text(metadata.getText(MediaMetadata.METADATA_KEY_DISPLAY_SUBTITLE)));
                o.put("duration", metadata.getLong(MediaMetadata.METADATA_KEY_DURATION));
                Bitmap art = metadata.getBitmap(MediaMetadata.METADATA_KEY_ART);
                if (art == null) {
                    art = metadata.getBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART);
                }
                if (art == null) {
                    art = metadata.getBitmap(MediaMetadata.METADATA_KEY_DISPLAY_ICON);
                }
                o.put("art", art == null ? "" : images.bitmap(Images.fit(art, ART), true));
            }
            PlaybackState state = controller.getPlaybackState();
            if (state != null) {
                o.put("state", state.getState());
                o.put("position", state.getPosition());
                o.put("speed", state.getPlaybackSpeed());
                o.put("updated", state.getLastPositionUpdateTime());
                o.put("actions", state.getActions());
                JSONArray custom = new JSONArray();
                for (PlaybackState.CustomAction action : state.getCustomActions()) {
                    JSONObject c = new JSONObject();
                    c.put("action", action.getAction());
                    c.put("name", Codec.text(action.getName()));
                    custom.put(c);
                }
                o.put("custom", custom);
            }
            o.put("now", android.os.SystemClock.elapsedRealtime());
            return o;
        }
    }
}
