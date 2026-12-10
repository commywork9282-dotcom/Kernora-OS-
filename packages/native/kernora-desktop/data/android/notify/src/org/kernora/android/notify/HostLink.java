// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

package org.kernora.android.notify;

import android.os.Binder;
import android.os.Handler;
import android.os.IBinder;
import android.os.Parcel;
import android.os.RemoteException;
import android.service.notification.NotificationListenerService.Ranking;
import android.service.notification.StatusBarNotification;
import android.util.Log;

import org.json.JSONObject;

import java.util.Map;

final class HostLink {
    static final String SERVICE = "kernoranotify";
    static final String HOST = "org.kernora.android.INotifyHost";
    static final String CLIENT = "org.kernora.android.INotifyClient";

    static final int HELLO = 1;
    static final int POST = 2;
    static final int REMOVE = 3;
    static final int MEDIA = 4;
    static final int MEDIA_GONE = 5;

    static final int CLICK = 1;
    static final int ACTION = 2;
    static final int REPLY = 3;
    static final int DISMISS = 4;
    static final int SNOOZE = 5;
    static final int RESYNC = 6;
    static final int MEDIA_CONTROL = 7;
    static final int CONTROL = 8;

    private final Listener listener;
    private final Handler worker;
    private final Images images = new Images();
    private final Client client = new Client();
    private IBinder host;
    private boolean running;

    private final IBinder.DeathRecipient death = new IBinder.DeathRecipient() {
        @Override
        public void binderDied() {
            worker.post(() -> {
                host = null;
                if (running) {
                    worker.postDelayed(HostLink.this::connect, 1000);
                }
            });
        }
    };

    HostLink(Listener listener, Handler worker) {
        this.listener = listener;
        this.worker = worker;
    }

    void start() {
        worker.post(() -> {
            running = true;
            connect();
        });
    }

    void stop() {
        worker.post(() -> {
            running = false;
            worker.removeCallbacksAndMessages(null);
            if (host != null) {
                try {
                    host.unlinkToDeath(death, 0);
                } catch (RuntimeException e) {
                    Log.w(Listener.TAG, "unlink", e);
                }
            }
            host = null;
        });
    }

    boolean ready() {
        return host != null;
    }

    private void connect() {
        if (!running || host != null) {
            return;
        }
        IBinder found = lookup();
        if (found == null) {
            worker.postDelayed(this::connect, 3000);
            return;
        }
        Parcel data = Parcel.obtain();
        Parcel reply = Parcel.obtain();
        try {
            found.linkToDeath(death, 0);
            data.writeInterfaceToken(HOST);
            data.writeStrongBinder(client);
            found.transact(HELLO, data, reply, 0);
            reply.readException();
            host = found;
            images.clear();
            Log.i(Listener.TAG, "connected to host");
            listener.resync();
        } catch (RemoteException | RuntimeException e) {
            Log.w(Listener.TAG, "hello", e);
            worker.postDelayed(this::connect, 3000);
        } finally {
            data.recycle();
            reply.recycle();
        }
    }

    private static IBinder lookup() {
        try {
            Class<?> manager = Class.forName("android.os.ServiceManager");
            return (IBinder) manager.getMethod("checkService", String.class).invoke(null, SERVICE);
        } catch (ReflectiveOperationException | RuntimeException e) {
            Log.w(Listener.TAG, "lookup", e);
            return null;
        }
    }

    void post(StatusBarNotification sbn, Ranking ranking, boolean resync) {
        if (host == null) {
            return;
        }
        JSONObject json;
        Map<String, byte[]> fresh;
        try {
            Images.Batch batch = images.batch();
            json = Codec.encode(listener, sbn, ranking, batch);
            if (resync) {
                json.put("resync", true);
            }
            fresh = batch.fresh();
        } catch (Exception e) {
            Log.w(Listener.TAG, "encode " + sbn.getKey(), e);
            return;
        }
        Parcel data = Parcel.obtain();
        try {
            data.writeInterfaceToken(HOST);
            data.writeString(sbn.getKey());
            data.writeString(json.toString());
            writeImages(data, fresh);
            if (call(POST, data)) {
                images.commit(fresh.keySet());
            }
        } finally {
            data.recycle();
        }
    }

    void remove(String key, int reason) {
        if (host == null) {
            return;
        }
        Parcel data = Parcel.obtain();
        try {
            data.writeInterfaceToken(HOST);
            data.writeString(key);
            data.writeInt(reason);
            call(REMOVE, data);
        } finally {
            data.recycle();
        }
    }

    void media(String key, JSONObject json, Map<String, byte[]> fresh) {
        if (host == null) {
            return;
        }
        Parcel data = Parcel.obtain();
        try {
            data.writeInterfaceToken(HOST);
            data.writeString(key);
            data.writeString(json.toString());
            writeImages(data, fresh);
            if (call(MEDIA, data)) {
                images.commit(fresh.keySet());
            }
        } finally {
            data.recycle();
        }
    }

    void mediaGone(String key) {
        if (host == null) {
            return;
        }
        Parcel data = Parcel.obtain();
        try {
            data.writeInterfaceToken(HOST);
            data.writeString(key);
            call(MEDIA_GONE, data);
        } finally {
            data.recycle();
        }
    }

    Images images() {
        return images;
    }

    private static void writeImages(Parcel data, Map<String, byte[]> fresh) {
        data.writeInt(fresh.size());
        for (Map.Entry<String, byte[]> entry : fresh.entrySet()) {
            data.writeString(entry.getKey());
            data.writeByteArray(entry.getValue());
        }
    }

    private boolean call(int code, Parcel data) {
        IBinder target = host;
        if (target == null) {
            return false;
        }
        Parcel reply = Parcel.obtain();
        try {
            target.transact(code, data, reply, 0);
            reply.readException();
            return true;
        } catch (RemoteException | RuntimeException e) {
            Log.w(Listener.TAG, "transact " + code, e);
            return false;
        } finally {
            reply.recycle();
        }
    }

    private final class Client extends Binder {
        @Override
        protected boolean onTransact(int code, Parcel data, Parcel reply, int flags) throws RemoteException {
            if (code < CLICK || code > CONTROL) {
                return super.onTransact(code, data, reply, flags);
            }
            data.enforceInterface(CLIENT);
            String key = code == RESYNC ? "" : data.readString();
            switch (code) {
                case CLICK:
                    listener.command("click", key, -1, null, 0);
                    break;
                case ACTION:
                    listener.command("action", key, data.readInt(), null, 0);
                    break;
                case REPLY:
                    int index = data.readInt();
                    String text = data.readString();
                    listener.command("reply", key, index, text, data.readInt());
                    break;
                case DISMISS:
                    listener.command("dismiss", key, -1, null, 0);
                    break;
                case SNOOZE:
                    listener.command("snooze", key, -1, null, data.readLong());
                    break;
                case RESYNC:
                    worker.post(images::clear);
                    listener.resync();
                    break;
                case MEDIA_CONTROL:
                    String verb = data.readString();
                    listener.command("media", key, -1, verb, data.readLong());
                    break;
                case CONTROL:
                    String control = data.readString();
                    listener.command(control, key, -1, null, data.readLong());
                    break;
                default:
                    break;
            }
            if (reply != null) {
                reply.writeNoException();
            }
            return true;
        }
    }
}
