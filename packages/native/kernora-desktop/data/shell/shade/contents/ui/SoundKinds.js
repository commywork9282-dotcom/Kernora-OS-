/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

.pragma library

function port(device) {
    const ports = device?.ports;
    const chosen = ports ? ports[device.activePortIndex] : undefined;
    return chosen ? String(chosen.name || "") : "";
}

function builtIn(device) {
    return /^alsa_(output|input)\.(pci|platform)/.test(String(device?.name || ""));
}

function kind(device) {
    const name = String(device?.name || "");
    const hints = String(device?.formFactor || "") + " " + String(device?.iconName || "");
    if (/hdmi|displayport/i.test(port(device) + " " + name)) {
        return "display";
    }
    if (builtIn(device)) {
        return /headphone|headset/i.test(port(device)) ? "wired" : "computer";
    }
    if (/headphone|headset|hands-free/i.test(hints) || (name.startsWith("bluez") && !/speaker/i.test(hints))) {
        return "headphones";
    }
    return "speaker";
}

const icons = {
    display: "kernora-platform-display",
    wired: "kernora-platform-wired",
    headphones: "kernora-platform-wired",
    computer: "kernora-platform-computer",
    speaker: "kernora-platform-speaker"
};
