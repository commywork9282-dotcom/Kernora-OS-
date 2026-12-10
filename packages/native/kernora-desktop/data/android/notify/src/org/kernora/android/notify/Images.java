// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

package org.kernora.android.notify;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.Icon;

import java.io.ByteArrayOutputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Collection;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Set;

final class Images {
    private final Set<String> sent = new HashSet<>();

    synchronized void clear() {
        sent.clear();
    }

    synchronized void commit(Collection<String> names) {
        if (sent.size() > 1024) {
            sent.clear();
        }
        sent.addAll(names);
    }

    synchronized boolean known(String name) {
        return sent.contains(name);
    }

    Batch batch() {
        return new Batch();
    }

    final class Batch {
        private final Map<String, byte[]> fresh = new LinkedHashMap<>();

        Map<String, byte[]> fresh() {
            return fresh;
        }

        String icon(Context context, Icon icon, int size) {
            return bitmap(render(context, icon, size), false);
        }

        String drawable(Drawable drawable, int size) {
            return bitmap(render(drawable, size), false);
        }

        String bitmap(Bitmap bitmap, boolean photo) {
            if (bitmap == null || bitmap.getWidth() <= 0 || bitmap.getHeight() <= 0) {
                return "";
            }
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            boolean jpeg = photo && !bitmap.hasAlpha();
            bitmap.compress(jpeg ? Bitmap.CompressFormat.JPEG : Bitmap.CompressFormat.PNG, jpeg ? 88 : 100, out);
            byte[] bytes = out.toByteArray();
            String name = hash(bytes) + (jpeg ? ".jpg" : ".png");
            if (!known(name)) {
                fresh.put(name, bytes);
            }
            return name;
        }
    }

    static Bitmap render(Context context, Icon icon, int size) {
        if (icon == null) {
            return null;
        }
        try {
            return render(icon.loadDrawable(context), size);
        } catch (RuntimeException e) {
            return null;
        }
    }

    static Bitmap render(Drawable drawable, int size) {
        if (drawable == null) {
            return null;
        }
        if (drawable instanceof BitmapDrawable) {
            Bitmap bitmap = ((BitmapDrawable) drawable).getBitmap();
            if (bitmap != null) {
                return fit(bitmap, size);
            }
        }
        int width = drawable.getIntrinsicWidth();
        int height = drawable.getIntrinsicHeight();
        if (width <= 0 || height <= 0) {
            width = size;
            height = size;
        }
        float scale = (float) size / Math.max(width, height);
        int w = Math.max(1, Math.round(width * scale));
        int h = Math.max(1, Math.round(height * scale));
        Bitmap bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bitmap);
        drawable.setBounds(0, 0, w, h);
        drawable.draw(canvas);
        return bitmap;
    }

    static Bitmap fit(Bitmap bitmap, int size) {
        if (bitmap.getConfig() == Bitmap.Config.HARDWARE) {
            bitmap = bitmap.copy(Bitmap.Config.ARGB_8888, false);
        }
        int longest = Math.max(bitmap.getWidth(), bitmap.getHeight());
        if (longest <= size) {
            return bitmap;
        }
        float scale = (float) size / longest;
        return Bitmap.createScaledBitmap(bitmap, Math.max(1, Math.round(bitmap.getWidth() * scale)),
                Math.max(1, Math.round(bitmap.getHeight() * scale)), true);
    }

    private static String hash(byte[] bytes) {
        try {
            byte[] digest = MessageDigest.getInstance("SHA-1").digest(bytes);
            StringBuilder out = new StringBuilder();
            for (int i = 0; i < 12; i++) {
                out.append(String.format("%02x", digest[i] & 0xff));
            }
            return out.toString();
        } catch (NoSuchAlgorithmException e) {
            return Integer.toHexString(java.util.Arrays.hashCode(bytes));
        }
    }
}
