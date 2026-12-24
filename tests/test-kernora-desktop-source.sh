#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kernora-desktop"

fail() {
  printf 'kernora-desktop source test: %s\n' "$*" >&2
  exit 1
}

for dependency in dpkg-parsechangelog grep python3; do
  command -v "$dependency" >/dev/null 2>&1 \
    || fail "required command not found: $dependency"
done

version=$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)
distribution=$(dpkg-parsechangelog \
  -l"$package_root/debian/changelog" -S Distribution)
[[ "$version" == "1.4.97" ]] || fail "unexpected source version"
[[ "$distribution" == "UNRELEASED" ]] \
  || fail "development package must remain UNRELEASED"
[[ "$(<"$package_root/debian/source/format")" == "3.0 (native)" ]] \
  || fail "wrong source format"
[[ -x "$package_root/debian/rules" ]] || fail "debian/rules is not executable"

control="$package_root/debian/control"
grep -Fxq 'Package: kernora-desktop' "$control" \
  || fail "desktop binary stanza is missing"
grep -Fxq 'Package: kernora-calamares' "$control" \
  || fail "installer binary stanza is missing"
grep -Fxq 'Standards-Version: 4.7.4' "$control" \
  || fail "wrong Standards-Version"
grep -Eq '^ calamares \(>= [^)]*kernora[0-9]+\),$' "$control" \
  || fail "installer configuration does not depend on the Kernora calamares"

data_root="$package_root/data"
for wallpaper in shapes rhythm starfall pastel ribbon; do
  for file in metadata.json contents/ui/main.qml contents/ui/Scene.qml contents/ui/config.qml contents/config/main.xml; do
    [[ -s "$data_root/wallpaper/org.kernora.$wallpaper/$file" ]] \
      || fail "the $wallpaper wallpaper lacks $file"
  done
  [[ -s "$package_root/data/shell/po/plasma_wallpaper_org.kernora.$wallpaper.ru.po" ]] \
    || fail "the $wallpaper wallpaper has no Russian translation"
done
grep -Fq 'import "morphs.js" as Morphs' "$data_root/wallpaper/org.kernora.ribbon/contents/ui/Scene.qml" \
  && grep -Fq 'readonly property int to: (5 * slot + 1) % scene.kinds' "$data_root/wallpaper/org.kernora.ribbon/contents/ui/Scene.qml" \
  && grep -Fq '"ribbon": {' "$package_root/tools/gen-wallpaper-assets" \
  || fail "Ribbon's shapes do not change into one another"
ribbon_assets=$(mktemp -d)
python3 "$package_root/tools/gen-wallpaper-assets" "$ribbon_assets" ribbon >/dev/null \
  && python3 - "$ribbon_assets/morphs.js" <<'PY' || fail "gen-wallpaper-assets does not write Ribbon's morphs"
import json, re, sys
text = open(sys.argv[1]).read()
samples = int(re.search(r"var samples = (\d+);", text).group(1))
names = json.loads(re.search(r"var names = (\[.*?\]);", text).group(1))
shapes = json.loads(re.search(r"var shapes = (\[.*\]);", text, re.S).group(1))
assert len(names) == len(shapes) == 16 and "puffy" not in names
assert all(len(radii) == samples and 0.2 < min(radii) and max(radii) < 0.75 for radii in shapes)
PY
rm -rf "$ribbon_assets"
[[ ! -e "$data_root/wallpaper/org.kernora.tower" ]] || fail "Tower is back"
[[ ! -e "$package_root/data/shell/po/plasma_wallpaper_org.kernora.tower.ru.po" ]] || fail "Tower still has a translation"
grep -q '"tower"' "$package_root/tools/gen-wallpaper-assets" && fail "gen-wallpaper-assets still has a Tower palette"
[[ ! -e "$data_root/wallpaper/org.kernora.marbles" ]] || fail "Marble Run is back"
sh -n "$package_root/data/kconf_update/kernora-marbles-to-pastel.sh" || fail "the Marble Run migration does not parse"
marbles_home=$(mktemp -d)
printf '[Greeter]\nWallpaperPlugin=org.kernora.marbles\n' > "$marbles_home/kscreenlockerrc"
XDG_CONFIG_HOME="$marbles_home" sh "$package_root/data/kconf_update/kernora-marbles-to-pastel.sh"
grep -Fxq 'WallpaperPlugin=org.kernora.pastel' "$marbles_home/kscreenlockerrc" \
  || fail "a lock screen with Marble Run does not move to Pastel"
grep -Fq '"org.kernora.pastel"' "$package_root/data/shell-updates/kernora_marbles_to_pastel.js" \
  || fail "desktops with Marble Run do not move to Pastel"
rm -rf "$marbles_home"
sh -n "$package_root/data/kconf_update/kernora-tower-to-shapes.sh" || fail "the Tower migration does not parse"
tower_home=$(mktemp -d)
printf '[Greeter]\nWallpaperPlugin=org.kernora.tower\n' > "$tower_home/kscreenlockerrc"
XDG_CONFIG_HOME="$tower_home" sh "$package_root/data/kconf_update/kernora-tower-to-shapes.sh"
grep -Fxq 'WallpaperPlugin=org.kernora.shapes' "$tower_home/kscreenlockerrc" \
  || fail "a lock screen with Tower does not move to Shapes"
grep -Fq '"org.kernora.shapes"' "$package_root/data/shell-updates/kernora_tower_to_shapes.js" \
  || fail "desktops with Tower do not move to Shapes"
grep -Fq 'wallpaper=org.kernora.shapes' "$package_root/debian/kernora-desktop.postinst" \
  || fail "a login screen with Tower does not move to Shapes"
rm -rf "$tower_home"
sh -n "$package_root/data/kconf_update/kernora-pixel-blur.sh" || fail "the blur migration does not parse"
grep -Fq -- '--key kernorablurEnabled false' "$package_root/data/kconf_update/kernora-pixel-blur.sh" \
  && grep -Fq -- '--key blurEnabled --delete' "$package_root/data/kconf_update/kernora-pixel-blur.sh" \
  || fail "a switched off blur comes back after the update"
sh -n "$package_root/data/plasma-env/kernora-video-decoding.sh" || fail "the VLC decoding script does not parse"
video_home=$(mktemp -d)
mkdir -p "$video_home/sys/module/nvidia" "$video_home/.var/app/org.videolan.VLC/config/vlc"
printf '[avcodec]\navcodec-hw=vaapi_drm\n' > "$video_home/.var/app/org.videolan.VLC/config/vlc/vlcrc"
for run in 1 2; do
  HOME="$video_home" XDG_CONFIG_HOME="$video_home/.config" XDG_STATE_HOME="$video_home/.local/state" KERNORA_SYSFS="$video_home/sys" \
    sh -c ". '$package_root/data/plasma-env/kernora-video-decoding.sh'"
done
[[ "$(grep -c '^avcodec-hw=none$' "$video_home/.config/vlc/vlcrc")" == 1 ]] || fail "VLC keeps hardware decoding on NVIDIA"
grep -Fxq 'avcodec-hw=vaapi_drm' "$video_home/.var/app/org.videolan.VLC/config/vlc/vlcrc" \
  && ! grep -q 'avcodec-hw=none' "$video_home/.var/app/org.videolan.VLC/config/vlc/vlcrc" \
  || fail "a VLC decoder chosen by the user is overridden"
rm -rf "$video_home/.config" "$video_home/.local"
rm -rf "$video_home/sys/module/nvidia"
HOME="$video_home" XDG_CONFIG_HOME="$video_home/.config" XDG_STATE_HOME="$video_home/.local/state" KERNORA_SYSFS="$video_home/sys" \
  sh -c ". '$package_root/data/plasma-env/kernora-video-decoding.sh'"
[[ ! -e "$video_home/.config/vlc/vlcrc" ]] || fail "VLC decoding changes without an NVIDIA driver"
rm -rf "$video_home"
assets=$(mktemp -d)
python3 "$package_root/tools/gen-wallpaper-assets" "$assets" pastel >/dev/null \
  || fail "gen-wallpaper-assets cannot write Pastel's assets"
grep -q '"hull":\[\[' "$assets/materialshapes.js" || fail "the shapes have no hulls"
grep -q '"base"' "$assets/palettes/kernora.qml" || fail "Pastel's palette has no base"
KERNORA_COLOUR=blue python3 "$package_root/tools/gen-wallpaper-assets" "$assets" pastel >/dev/null \
  || fail "gen-wallpaper-assets cannot write Pastel's blue palette"
cmp -s "$assets/palettes/kernora.qml" "$assets/palettes/blue.qml" && fail "the wallpaper does not change with the colour"
rm -rf "$assets"
palettes=$(mktemp -d)
for colour in kernora blue grey; do
  KERNORA_COLOUR=$colour python3 "$package_root/tools/gen-qml-tokens" --palette "$palettes/$colour.conf" >/dev/null \
    || fail "no $colour palette"
done
grep -Fxq 'id=blue' "$palettes/blue.conf" || fail "the blue palette does not name itself"
grep -Fxq '[md1-light]' "$palettes/blue.conf" || fail "the blue palette lacks Material Design 1"
python3 - "$palettes/grey.conf" <<'PYTHON_TEST' || fail "the grey theme is not grey"
import configparser, sys
c = configparser.ConfigParser(interpolation=None)
c.optionxform = str
c.read(sys.argv[1])
rgb = bytes.fromhex(c["md3-dark"]["primary"])
assert max(rgb) - min(rgb) <= 6, rgb.hex()
PYTHON_TEST
KERNORA_COLOUR=violet python3 "$package_root/tools/gen-qml-tokens" --palette "$palettes/x.conf" >/dev/null 2>&1 \
  && fail "an unknown colour was accepted"
rm -rf "$palettes"
[[ ! -e "$data_root/wallpapers" ]] || fail "picture wallpapers are back in the package"
grep -Fxq 'path-exclude=/usr/share/wallpapers/Next/*' "$data_root/dpkg/kernora-wallpapers" \
  || fail "Breeze's picture wallpaper is not kept out"

defaults="$data_root/look-and-feel/org.kernora.desktop/contents/defaults"
[[ -s "$defaults" ]] || fail "look-and-feel defaults are missing"
grep -Fq ': "org.kernora.shapes";' "$data_root/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  || fail "the default layout does not use Kernora Shapes"
grep -Fxq 'cursorTheme=kernora_cursors' "$defaults" \
  || fail "look-and-feel does not select the Kernora cursors"
[[ -x "$package_root/tools/gen-cursor-theme" ]] || fail "the cursor theme generator is missing"
grep -Fxq 'Theme=Kernora' "$defaults" \
  || fail "look-and-feel does not select the Kernora icon theme"
grep -Fxq 'Theme=org.kernora.desktop' "$defaults" \
  || fail "look-and-feel does not select the Kernora session splash"
grep -Fq 'loglevel=3' "$package_root/data/grub/kernora.cfg" \
  && grep -Fq 'update-grub' "$package_root/debian/kernora-desktop.postinst" \
  || fail "installed systems print kernel errors over the boot splash"
grep -Fq 'GRUB_CMDLINE_LINUX_DEFAULT="$GRUB_CMDLINE_LINUX_DEFAULT preempt=full"' "$package_root/data/grub/kernora.cfg" \
  && grep -Fq '*" preempt="*) ;;' "$package_root/data/grub/kernora.cfg" \
  || fail "the kernel does not use full preemption for a responsive desktop"
grep -Fq 'setcap cap_sys_nice=ep /usr/bin/kwin_wayland || true' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fxq 'interest-noawait /usr/bin/kwin_wayland' "$package_root/debian/kernora-desktop.triggers" \
  && grep -Fxq ' libcap2-bin,' "$package_root/debian/control" \
  || fail "KWin cannot use realtime scheduling, or loses it when kwin updates"
cfg_test=$(GRUB_CMDLINE_LINUX_DEFAULT="quiet preempt=voluntary" bash -c '. "$1" >/dev/null 2>&1; printf %s "$GRUB_CMDLINE_LINUX_DEFAULT"' _ "$package_root/data/grub/kernora.cfg")
[[ "$cfg_test" != *"preempt=full"* ]] || fail "a preempt= chosen by the user is overridden"
grep -Fq 'dpkg-trigger --no-await update-initramfs' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fq '/var/lib/kernora/plymouth-theme' "$package_root/debian/kernora-desktop.postrm" \
  || fail "a changed boot splash does not reach the initramfs on upgrade"
grep -Fq 'Keys.onReturnPressed: event => event.accepted = true' "$package_root/data/widgets/common/CityPicker.qml" \
  || fail "Enter in the city search closes the widget settings"
grep -Fq 'property Timer watch' "$package_root/data/widgets/common/WeatherModel.qml" \
  && grep -Fq 'city: weather.city' "$package_root/data/widgets/weather/contents/ui/main.qml" \
  && grep -Fq 'text: face.city' "$package_root/data/widgets/common/WeatherFace.qml" \
  || fail "the weather widget does not show the chosen city"
grep -Fq 'function commit()' "$package_root/data/widgets/common/CityPicker.qml" \
  && grep -Fq 'picker.commit()' "$package_root/data/widgets/weather/contents/ui/ConfigLocation.qml" \
  && grep -Fq 'picker.commit()' "$package_root/data/widgets/glance/contents/ui/ConfigWeather.qml" \
  && grep -Fq 'onTextChanged: typing.restart()' "$package_root/data/widgets/common/CityPicker.qml" \
  || fail "the weather city does not follow Apply or does not search while typing"
grep -Fq 'readonly property bool shown: Plasmoid.configuration.interactiveMute' "$package_root/data/taskmanager/AudioStream.qml" \
  && grep -Fq '"$tasks/AudioStream.qml"' "$package_root/debian/kernora-desktop.preinst" \
  && grep -Fq '"$tasks/AudioStream.qml"' "$package_root/debian/kernora-desktop.postrm" \
  || fail "the task audio indicator ignores its setting"
grep -Fq 'RightButton;NoModifier=org.kde.contextmenu' "$package_root/data/kconf_update/kernora-add-widgets-menu.sh" \
  || fail "a new user's desktop can lose its right-click menu"
drivers="$package_root/data/drivers"
bash -n "$drivers/kernora-drivers" || fail "kernora-drivers is not valid bash"
[[ -x "$drivers/kernora-drivers" ]] || fail "kernora-drivers is not executable"
[[ "$(gpg --show-keys --with-colons "$drivers/nvidia-archive-keyring.gpg" 2>/dev/null | awk -F: '$1 == "fpr" {print $10; exit}')" == 02182E60104FCDC26EAE1B8597A5D4CB8793F200 ]] \
  || fail "the NVIDIA archive key is not NVIDIA's Debian 13 key"
grep -Fq 'OnActiveSec=90s' "$drivers/kernora-drivers.timer" \
  && grep -Fq 'ExecStart=/usr/libexec/kernora-drivers auto' "$drivers/kernora-drivers.service" \
  && grep -Fq 'ExecStart=/usr/libexec/kernora-drivers %i' "$drivers/kernora-drivers@.service" \
  || fail "the driver check is not scheduled"
grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-drivers</annotate>' "$drivers/org.kernora.drivers.policy" \
  || fail "Settings cannot run kernora-drivers"
grep -Fxq 'SUBSYSTEM=="i2c-dev", KERNEL=="i2c-[0-9]*", ATTRS{class}=="0x03*", TAG+="uaccess"' "$drivers/60-kernora-ddc.rules" \
  && grep -Fxq 'i2c-dev' "$drivers/kernora-ddc.conf" \
  && grep -Fxq 'data/drivers/60-kernora-ddc.rules usr/lib/udev/rules.d' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/drivers/kernora-ddc.conf usr/lib/modules-load.d' "$package_root/debian/kernora-desktop.install" \
  || fail "external monitor brightness over DDC/CI has no access to the I2C buses"

jobroot="$package_root/data/notifications"
grep -Fq 'showJobs: notificationSettings.jobsInNotifications && Plasmoid.location === PlasmaCore.Types.TopEdge' "$jobroot/main.qml" \
  && grep -Fq 'showJobs: notificationSettings.jobsInNotifications && Plasmoid.location !== PlasmaCore.Types.TopEdge' "$jobroot/main.qml" \
  && grep -Fq 'showJobs: notificationSettings.jobsInNotifications && !(plasmoid && plasmoid.location === PlasmaCore.Types.TopEdge)' "$jobroot/kernora/global/Globals.qml" \
  && grep -Fq 'showJobs: settings.jobsInNotifications && root.mode === "all"' "$package_root/data/shell/datetime/contents/ui/NotificationIcons.qml" \
  && grep -Fq 'onKillJobClicked: silentModel.killJob(silentModel.index(silentCard.index, 0))' "$jobroot/kernora/FullRepresentation.qml" \
  && grep -Fq 'silentDelegate.modelInterface.openUrl(silentDelegate.modelInterface.jobOpenUrl);' "$jobroot/kernora/FullRepresentation.qml" \
  && grep -Fq 'Components.ProgressLine {' "$jobroot/kernora/delegates/DelegateCard.qml" \
  && grep -Fq 'jobButtons: card.jobButtons' "$jobroot/kernora/delegates/DelegateCard.qml" \
  && grep -Fq 'modelInterface.suspendJobClicked();' "$jobroot/kernora/components/ActionContainer.qml" \
  && grep -Fq 'duration: 2000' "$jobroot/kernora/components/ProgressLine.qml" \
  && grep -Fq 'return i18ndp("kernora-notifications", "%1 min left", "%1 mins left", Math.round(eta / 60));' "$jobroot/kernora/components/TopLine.qml" \
  && [ ! -e "$jobroot/kernora/components/JobItem.qml" ] \
  && grep -Fq 'Files: data/notifications/kernora/components/ProgressLine.qml' "$package_root/debian/copyright" \
  || fail "file transfers are not silent Pixel progress notifications"
[[ -x "$drivers/kernora-hardware" && -x "$drivers/kernora-driver-job" ]] \
  || fail "the hardware scanner or driver job is not executable"
grep -Fq 'ExecStart=/usr/libexec/kernora-driver-job run' "$drivers/kernora-driver-job.service" \
  && grep -Fq 'data/drivers/kernora-driver-job.service' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'data/drivers/catalog.json usr/share/kernora/hardware' "$package_root/debian/kernora-desktop.install" \
  || fail "the driver job is not installed"
grep -Fq '"$job_tool" needs-non-free || rm -f "$debian_sources"' "$drivers/kernora-drivers" \
  && grep -Fq 'add | drop | flash) exec "$job_tool" request' "$drivers/kernora-drivers" \
  || fail "kernora-drivers does not hand jobs over"
leftovers=$(printf '%s\n' 'ii nvidia-settings' 'ii libnvidia-glcore:amd64' 'ii libnvidia-glcore:i386' 'ii libglx-nvidia0:amd64' \
    'ii libcuda1:amd64' 'ii xserver-xorg-video-nvidia' 'ii firmware-nvidia-graphics' 'ii mesa-vulkan-drivers:amd64' \
    'rc nvidia-driver' 'iF nvidia-kernel-dkms' \
  | awk -v names="$(sed -n "s/^leftover_names='\(.*\)'$/\1/p" "$drivers/kernora-drivers")" '$1 ~ /^i/ && $2 ~ names { print $2 }' | wc -l)
[[ "$leftovers" == 7 ]] || fail "removing the NVIDIA driver leaves the wrong packages: $leftovers"
python3 - "$drivers" <<'PY' || fail "the hardware scanner or driver job is wrong"
import importlib.machinery
import importlib.util
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

drivers = Path(sys.argv[1])
catalog = json.loads((drivers / "catalog.json").read_text())

ids = [item["id"] for item in catalog["items"]]
assert len(ids) == len(set(ids)), "duplicate catalog id"
for item in catalog["items"]:
    assert item["marker"] in item["packages"], item["id"]
    for text in (item["name"], item["text"]):
        assert text["en"] and text["ru"], item["id"]
    assert not {"source", "module"} & item.keys() or item.get("source") or item["module"]
for prefix, package in catalog["firmware"]:
    assert package.startswith("firmware-"), prefix
for group in catalog["updates"]:
    re.compile(group["pattern"])
    assert group["name"]["en"] and group["name"]["ru"], group["id"]
wl = next(item for item in catalog["items"] if item["id"] == "broadcom-wl")
assert "14e4:43b1" in wl["match"]["pci"] and wl["module"] == "wl" and wl["source"] == "non-free"


def load(name):
    loader = importlib.machinery.SourceFileLoader(name.replace("-", "_"), str(drivers / name))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


def write(path, text=""):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def executable(path, text):
    write(path, text)
    path.chmod(path.stat().st_mode | stat.S_IEXEC)


def pci(root, address, vendor, device, code, driver="", module=""):
    path = root / "sys/bus/pci/devices" / address
    write(path / "vendor", f"0x{vendor}\n")
    write(path / "device", f"0x{device}\n")
    write(path / "class", f"0x{code}\n")
    if driver:
        target = root / "sys/bus/pci/drivers" / driver
        target.mkdir(parents=True, exist_ok=True)
        (path / "driver").symlink_to(target)
        if module:
            modules = root / "sys/module" / module
            modules.mkdir(parents=True, exist_ok=True)
            (target / "module").symlink_to(modules)
    return path


def usb(root, name, vendor, product, interface_class, device_class="00", driver=""):
    path = root / "sys/bus/usb/devices" / name
    write(path / "idVendor", f"{vendor}\n")
    write(path / "idProduct", f"{product}\n")
    write(path / "bDeviceClass", f"{device_class}\n")
    interface = path / f"{name}:1.0"
    write(interface / "bInterfaceClass", f"{interface_class}\n")
    write(interface / "bInterfaceSubClass", "00\n")
    write(interface / "bInterfaceProtocol", "00\n")
    if driver:
        target = root / "sys/bus/usb/drivers" / driver
        target.mkdir(parents=True, exist_ok=True)
        (interface / "driver").symlink_to(target)


work = Path(tempfile.mkdtemp())
try:
    root = work / "root"
    bin_dir = work / "bin"
    executable(bin_dir / "systemd-detect-virt", "#!/bin/sh\ncat \"$VIRT\"\n")
    executable(bin_dir / "dpkg-query", "#!/bin/sh\ncat \"$PACKAGES\"\n")
    write(work / "virt", "kvm\n")
    write(work / "packages", "")
    environment = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", VIRT=str(work / "virt"),
                       PACKAGES=str(work / "packages"))
    shutil.copy(drivers / "catalog.json", work / "catalog.json")
    write(root / "usr/share/kernora/hardware/catalog.json", (drivers / "catalog.json").read_text())
    write(root / "proc/sys/kernel/osrelease", "6.12.0-test\n")
    write(root / "proc/cpuinfo", "model name : Intel(R) Core(TM) i5-1 CPU @ 2.90GHz\n")
    write(root / "etc/os-release", 'PRETTY_NAME="Kernora test"\n')
    write(root / "usr/share/misc/pci.ids",
          "8086  Intel Corporation\n\t46a6  Alder Lake-P GT2 [Iris Xe Graphics]\n"
          "\t51f0  Alder Lake-P PCH CNVi WiFi\n"
          "14e4  Broadcom Inc. and subsidiaries\n\t43b1  BCM4352 802.11ac Wireless\n"
          "C 00  Unclassified device\n\t00  Non-VGA\n")
    write(root / "usr/share/misc/usb.ids",
          "03f0  HP, Inc\n\t0c17  LaserJet 1010\n1d6b  Linux Foundation\n\t0002  2.0 root hub\n")
    pci(root, "0000:00:02.0", "8086", "46a6", "030000", "i915", "i915")
    pci(root, "0000:00:14.3", "8086", "51f0", "028000", "iwlwifi", "iwlwifi")
    write(root / "sys/bus/pci/devices/0000:00:14.3/net/wlan0/phy80211/name", "phy0\n")
    broadcom = pci(root, "0000:03:00.0", "14e4", "43b1", "028000")
    pci(root, "0000:00:1f.3", "8086", "51c8", "040300")
    pci(root, "0000:00:00.0", "8086", "4601", "060000")
    usb(root, "1-1", "03f0", "0c17", "07", driver="usblp")
    usb(root, "1-2", "05e3", "0608", "09", device_class="09")
    usb(root, "usb1", "1d6b", "0002", "09", device_class="09")

    def scan():
        done = subprocess.run([str(drivers / "kernora-hardware"), "--root", str(root), "scan"],
                              capture_output=True, text=True, env=environment, check=True)
        return json.loads(done.stdout)

    def items(data):
        return {item["id"]: item for item in data["items"]}

    data = scan()
    found = {device["id"]: device for device in data["devices"]}
    assert found["pci:0000:00:02.0"]["name"] == "Intel Iris Xe Graphics", found["pci:0000:00:02.0"]
    assert found["pci:0000:00:02.0"]["category"] == "graphics"
    assert found["pci:0000:00:02.0"]["version"] == "6.12.0-test"
    assert found["pci:0000:00:14.3"]["wifi"] and found["pci:0000:00:14.3"]["status"] == "ok"
    assert found["pci:0000:03:00.0"]["status"] == "none"
    assert found["pci:0000:00:1f.3"]["status"] == "none" and found["pci:0000:00:1f.3"]["category"] == "audio"
    assert found["pci:0000:00:00.0"]["status"] == "idle" and found["pci:0000:00:00.0"]["category"] == "system"
    assert found["usb:1-1"]["category"] == "printer" and found["usb:1-1"]["driver"] == "usblp"
    assert found["usb:1-1"]["name"] == "HP LaserJet 1010", found["usb:1-1"]
    assert "usb:1-2" not in found and "usb:usb1" not in found, "hubs are not devices"
    assert found["cpu:0"]["name"] == "Intel Core i5-1", found["cpu:0"]

    offered = items(data)
    assert found["pci:0000:03:00.0"]["offer"] == "broadcom-wl", "the card has a driver on offer"
    assert found["pci:0000:00:1f.3"]["offer"] == "", "this one really has nothing"
    assert offered["broadcom-wl"]["recommended"] and offered["broadcom-wl"]["nonFree"]
    assert offered["broadcom-wl"]["restart"] and not offered["broadcom-wl"]["blocked"]
    assert offered["printing"]["recommended"], "a USB printer recommends printing"
    assert offered["vm-qemu"]["recommended"] and "vm-vmware" not in offered
    assert "firmware-updates" not in offered, "virtual machines have no firmware to update"
    assert not offered["intel-video"]["recommended"] and not offered["opencl"]["recommended"]

    write(work / "virt", "none\n")
    offered = items(scan())
    assert "firmware-updates" in offered and "vm-qemu" not in offered

    shutil.rmtree(root / "sys/bus/usb/devices/1-1")
    assert not items(scan())["printing"]["recommended"]

    secure = root / "sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"
    secure.parent.mkdir(parents=True)
    secure.write_bytes(b"\x06\x00\x00\x00\x01")
    offered = items(scan())
    assert offered["broadcom-wl"]["blocked"] == "secureboot" and not offered["printing"]["blocked"]
    secure.write_bytes(b"\x06\x00\x00\x00\x00")
    assert not items(scan())["broadcom-wl"]["blocked"]

    write(broadcom / "bcma0:1/net/wlan1/phy80211/name", "phy1\n")
    assert "broadcom-wl" not in items(scan()), "a working card needs nothing"
    shutil.rmtree(broadcom / "bcma0:1")

    write(work / "packages", "broadcom-sta-dkms ii \n")
    offered = items(scan())
    assert offered["broadcom-wl"]["state"] == "installed" and not offered["broadcom-wl"]["removable"]
    write(root / "var/lib/kernora/drivers/items/broadcom-wl.json", "{}")
    assert items(scan())["broadcom-wl"]["removable"]
    write(work / "packages", "broadcom-sta-dkms rc \n")
    assert items(scan())["broadcom-wl"]["state"] == "available", "removed packages are not installed"

    write(root / "var/lib/kernora/drivers/firmware-missing.json", json.dumps([
        {"driver": "iwlwifi", "device": "0000:00:14.3", "file": "iwlwifi-so-a0-gf-a0-89.ucode"},
        {"driver": "bluetooth", "device": "hci0", "file": "unknown/none.bin"}]))
    data = scan()
    offered = items(data)
    assert "firmware:firmware-iwlwifi" in offered and offered["firmware:firmware-iwlwifi"]["recommended"]
    assert "Intel" in offered["firmware:firmware-iwlwifi"]["text"]["en"]
    assert next(d for d in data["devices"] if d["id"] == "pci:0000:00:14.3")["status"] == "firmware"
    assert len([key for key in offered if key.startswith("firmware:")]) == 1
    write(work / "packages", "firmware-iwlwifi ii \n")
    data = scan()
    assert "firmware:firmware-iwlwifi" not in items(data), "the package is already installed"
    assert next(d for d in data["devices"] if d["id"] == "pci:0000:00:14.3")["status"] == "ok"

    done = subprocess.run([str(drivers / "kernora-hardware"), "--root", str(root), "report"],
                          capture_output=True, text=True, env=environment, check=True)
    assert "Intel Iris Xe Graphics [8086:46a6]: i915" in done.stdout and "no driver" in done.stdout

    hardware = load("kernora-hardware")
    assert hardware.short_vendor("Advanced Micro Devices, Inc. [AMD/ATI]") == "AMD"
    assert hardware.short_vendor("Realtek Semiconductor Co., Ltd.") == "Realtek"
    assert hardware.short_vendor("Samsung Electronics Co Ltd") == "Samsung"
    assert hardware.device_label("input", "Razer USA", "Razer DeathAdder") == "Razer DeathAdder"
    assert hardware.device_label("graphics", "AMD", "Navi 31 [Radeon RX 7900 XT]") == "AMD Radeon RX 7900 XT"
    assert hardware.firmware_package(catalog, "intel/ibt-0040-0041.sfi") == "firmware-iwlwifi"
    assert hardware.firmware_package(catalog, "intel/sof-ipc4/x.ri") == "firmware-sof-signed"
    assert hardware.firmware_package(catalog, "regulatory.db") == ""

    job = load("kernora-driver-job")
    job.CATALOG = drivers / "catalog.json"
    assert job.resolve("add", "printing")["marker"] == "cups"
    assert job.resolve("add", "firmware:firmware-realtek")["packages"] == ["firmware-realtek"]
    assert job.resolve("add", "firmware:evil-package") is None
    assert job.resolve("add", "cups") is None
    assert job.resolve("add", "../../etc/passwd") is None
    assert job.resolve("drop", "firmware:firmware-realtek") is None
    assert job.resolve("purge", "printing") is None
    assert job.resolve("flash", "a" * 40) and job.resolve("flash", "a" * 39) is None
    assert job.resolve("flash", "-" + "a" * 39) is None

    plan = job.parse_plan("Inst cups (2.4)\nRemv intel-media [1]\nPurg hplip [2]\nConf cups (2.4)\n")
    assert plan == {"install": {"cups"}, "remove": {"intel-media", "hplip"}}

    job.JOB = work / "run/job.json"
    state = job.Job("add", "printing")
    job.read_status("dlstatus:1:12.5:Retrieving\n", state)
    assert state.values["step"] == "download" and state.values["percent"] == 12
    job.read_status("pmstatus:cups:50.0:Installing: cups\n", state)
    assert state.values["step"] == "install" and state.values["percent"] == 50
    assert json.loads(job.JOB.read_text())["percent"] == 50
    assert job.JOB.stat().st_mode & 0o777 == 0o644, "the app has to read the job"
    job.read_status("garbage\n", state)
    assert state.values["percent"] == 50
    state.finish(True)
    following = job.Job("add", "opencl")
    assert following.values["restart"], "the next job must not forget a pending restart"
    following.finish(False)
    assert json.loads(job.JOB.read_text())["restart"]

    job.FIRMWARE = work / "firmware"
    write(job.FIRMWARE / "iwlwifi-so-a0-gf-a0-83.ucode.xz")
    write(job.FIRMWARE / "rtl_nic/rtl8125a-3.fw")
    log = "\n".join([
        "iwlwifi 0000:00:14.3: Direct firmware load for iwlwifi-so-a0-gf-a0-89.ucode failed with error -2",
        "r8169 0000:03:00.0: Direct firmware load for rtl_nic/rtl8168h-2.fw failed with error -2",
        "r8169 0000:03:00.0: Direct firmware load for rtl_nic/rtl8125a-3.fw failed with error -2",
        "bluetooth hci0: Direct firmware load for rtl_bt/rtl8761bu_fw.bin failed with error -2",
        "bluetooth hci0: Direct firmware load for rtl_bt/rtl8761bu_fw.bin failed with error -2",
        "ath10k_pci 0000:02:00.0: Direct firmware load for ath10k/x/board.bin failed with error -13",
        "usb 1-1: new high-speed USB device"])
    assert [entry["file"] for entry in job.parse_missing(log)] == [
        "rtl_bt/rtl8761bu_fw.bin", "rtl_nic/rtl8168h-2.fw"], job.parse_missing(log)
    assert job.parse_missing(log)[0]["device"] == "hci0"

    answer = "broadcom-sta-dkms iF \nlinux-headers-amd64 ic \ndkms ii \nnever-here un \ngone pn \n"
    job.subprocess = type("Query", (), {"run": staticmethod(
        lambda command, **options: type("Done", (), {"stdout": answer})())})
    assert job.on_disk(["broadcom-sta-dkms", "linux-headers-amd64", "dkms", "never-here", "gone"]) == {
        "broadcom-sta-dkms", "linux-headers-amd64", "dkms"}, "a failed package has to be undone too"
    assert job.installed(["broadcom-sta-dkms", "dkms"]) == {"dkms"}
    job.subprocess = subprocess

    calls = []
    job.subprocess = type("Calls", (), {"run": staticmethod(lambda command, **options: calls.append(command))})
    job.administrators = lambda: ["ann", "bob"]
    printing = job.resolve("add", "printing")
    assert printing["groups"] == ["lpadmin"], "without lpadmin nobody can add a printer"
    job.group_members = lambda group: ["ann"]
    job.join_groups(printing)
    assert calls == [["usermod", "-aG", "lpadmin", "bob"]], calls
    calls.clear()
    job.leave_groups(printing)
    assert calls == [["gpasswd", "-d", "ann", "lpadmin"], ["gpasswd", "-d", "bob", "lpadmin"]], calls
    calls.clear()
    job.join_groups(job.resolve("add", "vm-qemu"))
    assert not calls
    job.subprocess = subprocess

    job.ITEMS = work / "items"
    write(job.ITEMS / "printing.json", json.dumps({"packages": ["cups"], "source": ""}))
    write(job.ITEMS / "broadcom-wl.json", json.dumps({"packages": ["linux-headers-amd64"], "source": "non-free"}))
    job.installed = lambda names: set()
    assert job.shared_packages("printing") == {"linux-headers-amd64"}
    assert job.source_needed()
    (job.ITEMS / "broadcom-wl.json").unlink()
    assert not job.source_needed()
    job.installed = lambda names: set(names) if "nvidia-driver" in names else set()
    assert job.source_needed(), "the legacy NVIDIA driver still needs non-free"
    job.installed = lambda names: {"nvidia-open"} & set(names)
    assert job.shared_packages("broadcom-wl") == {"linux-headers-amd64", "cups"}
finally:
    shutil.rmtree(work)
PY
android="$package_root/data/android"
bash -n "$android/kernora-android" && bash -n "$android/waydroid" \
  && python3 -c 'import ast, sys; ast.parse(open(sys.argv[1]).read())' "$android/kernora-android-session" \
  || fail "the Android tools are not valid"
[[ -x "$android/kernora-android" && -x "$android/kernora-android-session" && -x "$android/waydroid" ]] \
  || fail "the Android tools are not executable"
grep -Fq 'Suites: trixie-backports' "$android/kernora-android.sources" \
  && grep -Fq 'install --no-install-recommends waydroid' "$android/kernora-android" \
  && grep -Fq 'persist.waydroid.multi_windows' "$android/kernora-android-device" \
  || fail "kernora-android does not set Waydroid up from backports with separate windows"
grep -Fq 'ExecStart=/usr/libexec/kernora-android %i' "$android/kernora-android@.service" \
  && grep -Fq 'BusName=id.waydro.Session' "$android/kernora-android.service" \
  && grep -Fq 'ExecStart=/usr/bin/env KERNORA_HOST_WAYLAND_DISPLAY=${WAYLAND_DISPLAY} WAYLAND_DISPLAY=kernora-android-0 PYTHONPATH=/usr/share/kernora/android/python /usr/bin/waydroid.waydroid session start' "$android/kernora-android.service" \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-android</annotate>' "$android/org.kernora.android.policy" \
  || fail "Settings cannot run kernora-android"
grep -Fq 'real=/usr/bin/waydroid.waydroid' "$android/waydroid" \
  && grep -Fq '/usr/libexec/kernora-android-session' "$android/waydroid" \
  && grep -Fq "stdbuf -oL tr" "$android/kernora-android" \
  || fail "Android apps do not wait for Android to boot"
bash -n "$android/kernora-android-sync" && [[ -x "$android/kernora-android-sync" ]] \
  && grep -Fq 'settings put secure theme_customization_overlay_packages' "$android/kernora-android-sync" \
  && grep -Fq 'cmd uimode night' "$android/kernora-android-sync" \
  && grep -Fq 'pm list packages -s' "$android/kernora-android-sync" \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-android-sync</annotate>' "$android/org.kernora.android.policy" \
  && grep -Fq 'PathChanged=%h/.config/kdeglobals' "$android/kernora-android-sync.path" \
  && grep -Fq 'PathChanged=%h/.config/kdedefaults/kdeglobals' "$android/kernora-android-sync.path" \
  && grep -Fq '"kdedefaults"' "$android/kernora-android-session" \
  && grep -Fq -- '--sync-after-boot' "$android/kernora-android.service" \
  || fail "Android apps do not follow the Kernora colour and theme"
grep -Fq 'ExecStart=/usr/libexec/kernora-android update' "$android/kernora-android-update.service" \
  && grep -Fq 'OnUnitActiveSec=1d' "$android/kernora-android-update.timer" \
  && grep -Fq 'kernora-android-update.timer' "$package_root/debian/rules" \
  || fail "the image behind Android apps does not update itself"
[[ -x "$android/kernora-android-fetch" ]] \
  && grep -Fq '"$fetch" setup' "$android/kernora-android" \
  && grep -Fq '"$fetch" install && "$real" upgrade -o' "$android/kernora-android" \
  && grep -Fq 'remaining=%s' "$android/kernora-android" \
  && grep -Fxq 'data/android/kernora-android-fetch usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && timeout 120 python3 -I - "$android/kernora-android-fetch" <<'EOF' \
  || fail "Android apps do not download their image from several mirrors at once"
import hashlib
import http.server
import importlib.machinery
import importlib.util
import os
import re
import socketserver
import sys
import tempfile
import threading
import time

loader = importlib.machinery.SourceFileLoader("fetch", sys.argv[1])
fetch = importlib.util.module_from_spec(importlib.util.spec_from_loader("fetch", loader))
loader.exec_module(fetch)
fetch.TIMEOUT = 3
size = 9 * 1024 * 1024 + 4321
data = os.urandom(size)


def mirror(mode):
    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):
            pass

        def do_GET(self):
            first, last = map(int, re.match(r"bytes=(\d+)-(\d+)", self.headers["Range"]).groups())
            last = min(last, size - 1)
            self.send_response(206)
            self.send_header("Content-Length", str(last - first + 1))
            self.send_header("Content-Range", f"bytes {first}-{last}/{size}")
            self.end_headers()
            try:
                for start in range(first, last + 1, 65536):
                    self.wfile.write(data[start:min(start + 65536, last + 1)])
                    if mode == "slow":
                        time.sleep(0.5)
                    elif mode == "stuck":
                        time.sleep(60)
                    elif mode == "flaky" and start - first >= 524288:
                        self.connection.shutdown(2)
                        return
            except OSError:
                pass

    class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = True

    server = Server(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return f"http://127.0.0.1:{server.server_address[1]}/image.zip"


fetch.mirrors = lambda url, total: [mirror(mode) for mode in ("slow", "stuck", "flaky", "fast")]
fetch.say = lambda message: None
sys.stdout = open(os.devnull, "w")
with tempfile.TemporaryDirectory() as folder:
    path = os.path.join(folder, "image.zip")
    progress = fetch.Progress(size)
    started = time.monotonic()
    fetch.download("http://unused/image.zip", path, size, progress)
    progress.stopped.set()
    took = time.monotonic() - started
    with open(path, "rb") as handle:
        same = hashlib.sha256(handle.read()).digest() == hashlib.sha256(data).digest()
sys.exit(0 if same and took < 10 else 1)
EOF
grep -Fq 'setting global force_resizable_activities 1' "$android/kernora-android-sync" \
  && grep -Fq 'windows-reset-2' "$android/kernora-android" \
  && grep -Fq "section 'App exits'" "$android/kernora-android" \
  && grep -Fq "section 'Android restarts'" "$android/kernora-android" \
  && timeout 60 python3 -I - "$android/kernora-android-display" "$android/wayland-protocols.json" <<'EOF' \
  || fail "Android can freeze on a new window, windows can reach the panel before their entry, or lose their state when an app restarts"
import importlib.machinery
import importlib.util
import json
import os
import pathlib
import socket
import struct
import sys
import tempfile
import time

loader = importlib.machinery.SourceFileLoader("display", sys.argv[1])
display = importlib.util.module_from_spec(importlib.util.spec_from_loader("display", loader))
loader.exec_module(display)
ok = display.PULSE <= 1 and display.PULSE_SERIAL > 0xE0000000
with tempfile.TemporaryDirectory() as folder:
    root = pathlib.Path(folder)
    (root / "data/applications").mkdir(parents=True)
    (root / "cache").mkdir()
    (root / "config").mkdir()
    os.environ.update(XDG_DATA_HOME=str(root / "data"), XDG_CACHE_HOME=str(root / "cache"), XDG_CONFIG_HOME=str(root / "config"))
    display.SYSTEM_ENTRIES = str(root / "system")
    ok = ok and not display.entry("com.example") and not display.listed("com.example")
    item = root / "data/applications/waydroid.com.example.desktop"
    item.write_text("[Desktop Entry]\n", encoding="utf-8")
    now = time.time()
    database = root / "cache/ksycoca6_en_x"
    database.write_text("x", encoding="utf-8")
    os.utime(item, (now - 60, now - 60))
    os.utime(database, (now - 1, now - 1))
    ok = ok and display.entry("com.example") == str(item) and not display.listed("com.example")
    os.utime(database, (now - 30, now - 30))
    ok = ok and display.listed("com.example")
    os.utime(item, (now - 10, now - 10))
    ok = ok and not display.listed("com.example")
    display.refresh_panel()
    ok = ok and (root / "config/taskmanagerrulesrc").exists()
    table = {"xdg_wm_base": {"requests": [{"name": "destroy", "args": []}, {"name": "create_positioner", "args": [["new_id", "xdg_positioner"]]},
                                          {"name": "get_xdg_surface", "args": [["new_id", "xdg_surface"], ["object", "wl_surface"]]},
                                          {"name": "pong", "args": [["uint", ""]]}], "events": []}}
    first, second = socket.socketpair()
    third, fourth = socket.socketpair()
    session = display.Session(table, folder, {}, set(), first, third)
    session.to_server[5] = 9
    session.to_client[9] = 5
    session.interfaces[9] = "xdg_wm_base"
    session.wm_base = 5
    session.pulse()
    ok = ok and bytes(session.client_out) == struct.pack("<III", 5, 12 << 16, display.PULSE_SERIAL)
    session.request(5, 3, struct.pack("<I", display.PULSE_SERIAL))
    ok = ok and not session.server_out
    session.request(5, 3, struct.pack("<I", 77))
    ok = ok and bytes(session.server_out) == struct.pack("<III", 9, (12 << 16) | 3, 77)
    surface = display.Surface()
    surface.backing, surface.backing_sub, surface.backing_view = 40, 41, 42
    session.server_out.clear()
    session.drop_backing(surface)
    ok = ok and bytes(session.server_out) == struct.pack("<II", 42, 8 << 16) + struct.pack("<II", 41, 8 << 16) + struct.pack("<II", 40, 8 << 16)
    ok = ok and surface.backing is None
    for item in (first, second, third, fourth):
        item.close()
    with open(sys.argv[2], encoding="utf-8") as handle:
        protocols = json.load(handle)
    first, second = socket.socketpair()
    third, fourth = socket.socketpair()
    session = display.Session(protocols, folder, {}, set(), first, third)
    session.tell_helper = lambda line: None
    for client, interface in ((2, "wl_compositor"), (3, "wp_viewporter"), (4, "xdg_wm_base"), (5, "wl_subcompositor")):
        session.client_object(client, interface)

    def number(*values: int) -> bytes:
        return struct.pack(f"<{len(values)}I", *values)

    def name(text: str) -> bytes:
        return display.wayland_string(text)

    def window(base: int) -> None:
        session.request(2, 0, number(base))
        session.request(3, 1, number(base + 1, base))
        session.request(4, 2, number(base + 2, base))
        session.request(base + 2, 1, number(base + 3))
        session.request(base + 3, 3, name("waydroid.com.example"))

    window(10)
    root = session.surfaces[10]
    root.mapped = True
    root.geometry = (0, 0, 100, 100)
    root.want = (200, 200)
    root.layout = {2}
    servers = root.server_id, root.xdg_server, root.toplevel, root.viewport
    session.request(2, 0, number(30))
    session.request(3, 1, number(31, 30))
    session.request(5, 1, number(32, 30, 10))
    child = session.surfaces[30]
    child.has_buffer = True
    child.size = (100, 100)
    session.client_out.clear()
    session.server_out.clear()
    session.request(13, 0, b"")
    session.request(12, 0, b"")
    session.request(32, 0, b"")
    session.request(31, 0, b"")
    session.request(30, 0, b"")
    session.request(11, 0, b"")
    session.request(10, 0, b"")
    ok = ok and session.kept.get("com.example") is root and len(root.frozen) == 3 and not session.server_out
    ok = ok and all(client not in session.to_server for client in (10, 11, 12, 13, 30, 31, 32))
    ok = ok and len(session.client_out) == 7 * 12
    window(20)
    ok = ok and not session.kept and session.surfaces[20] is root and session.toplevels[23] is root
    ok = ok and (session.to_server[20], session.to_server[22], session.to_server[23], session.to_server[21]) == servers
    ok = ok and struct.pack("<III", 22, 12 << 16, display.FAKE_SERIAL) in bytes(session.client_out)
    session.server_out.clear()
    session.request(22, 4, number(display.FAKE_SERIAL))
    ok = ok and not session.server_out
    session.request(22, 4, number(77))
    ok = ok and bytes(session.server_out).startswith(struct.pack("<III", servers[1], (12 << 16) | 4, 77))
    ok = ok and root.want == (200, 200) and root.layout == {2}
    session.toplevels[23].closing = False
    session.request(23, 0, b"")
    session.request(22, 0, b"")
    session.request(21, 0, b"")
    session.request(20, 0, b"")
    ok = ok and "com.example" in session.kept
    session.task_gone("com.example")
    ok = ok and not session.kept and all(server in session.injected for server in servers)
    window(40)
    fresh = session.surfaces[40]
    fresh.mapped = True
    session.task_gone("com.example")
    session.request(43, 0, b"")
    ok = ok and not session.kept
    fresh.closing = True
    session.gone.clear()
    ok = ok and not session.may_keep(fresh)
    parent = display.Surface()
    fitted = display.Surface()
    fitted.viewport, fitted.subsurface, fitted.server_id, fitted.has_buffer = 50, 51, 52, True
    fitted.size, fitted.position = (100, 50), (10, 10)
    parent.children.add(fitted)
    parent.want = (200, 100)
    parent.resizing = True
    session.server_out.clear()
    session.fit(parent, (10, 10, 100, 50))
    ok = ok and fitted.fitted == ((200, 100), (10, 10)) and struct.pack("<IIii", 50, (16 << 16) | 2, 200, 100) in bytes(session.server_out)
    parent.resizing = False
    parent.fit_until = 0
    session.server_out.clear()
    session.fit(parent, (10, 10, 100, 50))
    ok = ok and fitted.fitted is None and struct.pack("<IIii", 50, (16 << 16) | 2, 100, 50) in bytes(session.server_out)
    for item in (first, second, third, fourth):
        item.close()
sys.exit(0 if ok else 1)
EOF
[[ -x "$android/kernora-android-windows" ]] \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-android-windows</annotate>' "$android/org.kernora.android.policy" \
  && grep -Fq 'WINDOWS = "/usr/libexec/kernora-android-windows"' "$android/kernora-android-session" \
  && ! grep -Fq 'def widen' "$android/kernora-android-windows" \
  && grep -Fq 'for task_id in running:' "$android/kernora-android-windows" \
  && grep -Fxq 'data/android/kernora-android-windows usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && timeout 60 python3 -I - "$android/kernora-android-windows" <<'EOF' \
  || fail "Android windows don't follow the desktop, or cover each other inside Android"
import importlib.machinery
import importlib.util
import sys

loader = importlib.machinery.SourceFileLoader("windows", sys.argv[1])
windows = importlib.util.module_from_spec(importlib.util.spec_from_loader("windows", loader))
loader.exec_module(windows)
dump = """  * Task{8589fef #230 type=standard A=10127:org.fossify.math U=0 visible=true visibleRequested=true mode=freeform translucent=false sz=1}
    mBounds=Rect(495, 32 - 944, 809)
    * Hist  #0: ActivityRecord{873deea u0 org.fossify.math/.activities.MainActivity} t230}
      requestedOrientation=SCREEN_ORIENTATION_UNSPECIFIED
  * Task{8175f4 #1 type=home U=0 visible=true visibleRequested=true mode=fullscreen translucent=false sz=1}
  * Task{aa11 #231 type=standard A=10130:com.example.game U=0 visible=true visibleRequested=true mode=freeform translucent=false sz=1}
    mBounds=Rect(500, 40 - 940, 800)
      requestedOrientation=SCREEN_ORIENTATION_SENSOR_PORTRAIT
      * Task{8589fef #230 type=standard A=10127:org.fossify.math U=0 visible=true visibleRequested=true mode=freeform translucent=false sz=1}
        bounds=[200,90][1240,750]
"""
windows.android = lambda *args, **kwargs: dump
found = windows.tasks()
ok = sorted(found) == [230, 231] and found[230]["bounds"] == (495, 32, 944, 809) and found[230]["freeform"]
windows.android = lambda *args, **kwargs: """  * Task{1 #40 type=standard A=1000:com.android.settings.root U=0 visible=true mode=freeform translucent=false sz=1}
    mBounds=Rect(1, 1 - 900, 700)
    * Hist  #0: ActivityRecord{2 u0 com.android.settings/.Settings} t40}
"""
ok = ok and windows.tasks()[40]["package"] == "com.android.settings" and "com.android.settings" in windows.tasks()[40]["packages"]
windows.android = lambda *args, **kwargs: dump
sent = []


def fake(*args, **kwargs):
    if args[:2] == ("dumpsys", "activity"):
        return dump
    if args[:2] == ("wm", "size"):
        return "Physical size: 1984x1144\n"
    if args[:2] == ("wm", "density"):
        return "Physical density: 160\n"
    sent.append(args)
    return ""


windows.android = fake
windows.arrange()
ok = ok and ("am", "task", "resize", "231", "1", "1", "441", "761") in sent
ok = ok and ("am", "task", "resize", "230", "3", "3", "452", "780") in sent
sent.clear()
windows.resize("org.fossify.math", 449, 800, 600)
ok = ok and sent[0] == ("am", "task", "resize", "230", "495", "32", "1295", "632")
sent.clear()
known = set()
told = []
windows.tell_display = lambda pipe, package: told.append(package)
windows.open_large(231, known, "pipe")
ok = ok and not sent and known == {"com.example.game"} and told == ["com.example.game"]
windows.open_large(230, known, "pipe")
ok = ok and not sent
known.clear()
dump = dump.replace("requestedOrientation=SCREEN_ORIENTATION_UNSPECIFIED", "resizeMode=RESIZE_MODE_RESIZEABLE\n      requestedOrientation=SCREEN_ORIENTATION_UNSPECIFIED")
windows.open_large(230, known, "pipe")
ok = ok and sent == [("am", "task", "resize", "230", "495", "32", "1559", "632")]
sent.clear()
windows.open_large(230, known, "pipe")
ok = ok and not sent and told[-1] == "org.fossify.math"
windows.reshape(0, "org.fossify.math/.activities.MainActivity")
ok = ok and sent[0] == ("am", "task", "resize", "230", "495", "32", "1272", "481")
ok = ok and ("am", "task", "resize", "231", "1", "1", "441", "761") in sent
sent.clear()
windows.reshape(1, "org.fossify.math/.activities.MainActivity")
ok = ok and all(item[5:] != ("1272", "481") for item in sent) and ("am", "task", "resize", "230", "3", "3", "452", "780") in sent
ui = """<?xml version='1.0' encoding='UTF-8' standalone='yes' ?><hierarchy rotation="0">
<node text="Allow Maps to use this?" resource-id="com.android.permissioncontroller:id/permission_message" class="android.widget.TextView" enabled="true" bounds="[10,10][90,20]" />
<node text="Allow" resource-id="com.android.permissioncontroller:id/permission_allow_button" class="android.widget.Button" enabled="true" bounds="[10,30][90,50]" />
<node text="Don't allow" resource-id="com.android.permissioncontroller:id/permission_deny_button" class="android.widget.Button" enabled="true" bounds="[10,60][90,80]" />
</hierarchy>"""
windows.android = lambda *args, **kwargs: "UI hierchary dumped\n" + ui
question = windows.read_dialog()
ok = ok and question == {"title": "Allow Maps to use this?", "message": "", "buttons": [("Allow", 50, 40), ("Don't allow", 50, 70)]}
windows.android = lambda *args, **kwargs: "broken"
ok = ok and windows.read_dialog() is None
windows.android = lambda *args, **kwargs: ui.replace("<node ", '<node package="org.schabi.newpipe" ')
ok = ok and windows.read_dialog() is None
windows.android = lambda *args, **kwargs: ui.replace("<node ", '<node package="com.android.permissioncontroller" ')
ok = ok and windows.read_dialog() is not None
told.clear()
taps = []
windows.android = lambda *args, **kwargs: taps.append(args) or ""
windows.time.sleep = lambda seconds: None
asked = windows.Questions("pipe")
asked.package = "com.example.maps"
asked.buttons = question["buttons"]
asked.asking = True
asked.ask("com.example.maps")
ok = ok and not taps and not told
asked.answer("none")
ok = ok and not taps and told == ["release com.example.maps"] and not asked.asking
told.clear()
asked.answer("2")
ok = ok and ("input", "tap", "50", "70") in taps and told == ["release com.example.maps"]
taps.clear()
asked.answer("0")
ok = ok and ("input", "keyevent", "4") in taps
ok = ok and windows.ANSWER.match("answer none") and windows.ANSWER.match("answer 3") and not windows.ANSWER.match("answer x")
windows.android = fake
calls = []
windows.android = lambda *args, **kwargs: calls.append(args) or ""
state = []
windows.keep_awake(True, state)
windows.keep_awake(True, state)
windows.keep_awake(False, state)
ok = ok and calls == [("settings", "put", "system", "screen_off_timeout", "2147483647"),
                      ("settings", "put", "system", "screen_off_timeout", "1800000")]
created = windows.EVENT.match("I/wm_create_task: [0,31]")
removed = windows.EVENT.match("I/wm_task_removed( 280): [27,removeTask]")
moved = windows.EVENT.match("I/wm_task_moved( 280): [27,0,0]")
ok = ok and moved.group(1) == "wm_task_moved" and moved.group(2) == "27" and moved.group(3) == "0"
ok = ok and created.group(1) == "wm_create_task" and created.group(3) == "31"
ok = ok and removed.group(1) == "wm_task_removed" and removed.group(2) == "27"
sys.exit(0 if ok else 1)
EOF
grep -Fq 'android wm density "$density"' "$android/kernora-android-sync" \
  && grep -Fq 'settings put global device_name' "$android/kernora-android-sync" \
  && grep -Fq '"$state_dir/google"' "$android/kernora-android-sync" \
  && grep -Fq 'def kernora_density()' "$android/kernora-android-session" \
  && grep -Fq 'PathChanged=%h/.config/kwinoutputconfig.json' "$android/kernora-android-sync.path" \
  || fail "Android apps do not use Kernora's scale and device name"
grep -Fq 'setting secure show_ime_with_hard_keyboard 0' "$android/kernora-android-sync" \
  && grep -Fq 'android ime list -s -a' "$android/kernora-android-sync" \
  && grep -Fq 'android pm disable-user --user 0 "$package"' "$android/kernora-android-sync" \
  && grep -Fq 'setting global hide_error_dialogs 0' "$android/kernora-android-sync" \
  && grep -Fq '"ro.hw_timeout_multiplier": "3"' "$android/kernora-android-device" \
  && grep -Fq 'setting secure user_setup_complete 1' "$android/kernora-android-sync" \
  && grep -Fq 'com.google.android.setupwizard' "$android/kernora-android-sync" \
  && [[ -s "$android/applications/waydroid.com.android.inputmethod.latin.desktop" ]] \
  || fail "Android still shows its keyboard, error dialogs or setup"
[[ -x "$android/kernora-android-keyboard" ]] \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-android-keyboard</annotate>' "$android/org.kernora.android.policy" \
  && ! grep -Fq -- '--keyboard-prepare' "$android/kernora-android.service" \
  && grep -Fq '"--keyboard-follow"' "$android/kernora-android-session" \
  && grep -Fxq 'data/android/kernora-android-keyboard usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && timeout 60 python3 -I - "$android/kernora-android-session" "$android/kernora-android-keyboard" <<'EOF' \
  || fail "Android apps do not type in Kernora's keyboard layout"
import importlib.machinery
import importlib.util
import sys


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, path)
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


session = load("session", sys.argv[1])
keyboard = load("keyboard", sys.argv[2])
names, positions = session.android_layouts([("us", ""), ("ru", ""), ("us", "dvorak"), ("xx", "")])
ok = names == ["english_us", "russian", "english_us_dvorak"] and positions == [0, 1, 2, 0]
script = keyboard.commands(1, ["english_us", "russian"])
ok = ok and script.startswith('[ "$(getprop ro.build.version.sdk)" = 33 ] || exit 0\n')
ok = ok and "service call input 18 i32 1 s16 vendor:1,product:1 i32 1 i32 1 s16 com.android.inputdevices/com.android.inputdevices.InputDeviceReceiver/keyboard_layout_russian\n" in script
ok = ok and "service call input 21 i32 1 s16 vendor:1,product:1 i32 1 i32 1 s16 com.android.inputdevices/com.android.inputdevices.InputDeviceReceiver/keyboard_layout_english_us\n" in script
ok = ok and "keyboard_layout_russian" not in script.split("service call input 21", 1)[1]
sent = []
keyboard.subprocess.run = lambda command, **kwargs: sent.append(command)
keyboard.apply(0, ["english_us"])
ok = ok and sent and sent[0][:4] == ["/usr/bin/waydroid.waydroid", "shell", "--", "sh"] and "input 21" not in sent[0][-1]
sys.exit(0 if ok else 1)
EOF
[[ -x "$android/kernora-android-device" && -x "$android/kernora-android-refresh" ]] \
  && grep -Fq 'ExecStartPre=-/usr/bin/pkexec /usr/libexec/kernora-android-refresh' "$android/kernora-android.service" \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-android-refresh</annotate>' "$android/org.kernora.android.policy" \
  && grep -Fxq 'exec /usr/libexec/kernora-android refresh' "$android/kernora-android-refresh" \
  && grep -Fxq 'data/android/kernora-android-device usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/android/kernora-android-refresh usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq '  arm_translation' "$android/kernora-android" \
  && grep -Fq 'try_lock refresh_android' "$android/kernora-android" \
  && grep -Fq '"$device" arm-remove' "$android/kernora-android" \
  && grep -Fq "printf 'arm=%s\ndisplay=%s\n'" "$android/kernora-android" \
  && grep -Fq 'use-wayland)' "$android/kernora-android" \
  && grep -Fq 'Session=/usr/share/wayland-sessions/plasma.desktop' "$android/kernora-android" \
  && grep -Fq 'exec /usr/libexec/kernora-android use-wayland' "$android/kernora-android-refresh" \
  && grep -Fq 'def needs_wayland() -> bool:' "$android/kernora-android-session" \
  && grep -Fq 'service call alarm 3 s16' "$android/kernora-android-sync" \
  && grep -Fq "section 'Android service'" "$android/kernora-android" \
  && grep -Fxq 'data/android/kernora-android-display usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/android/kernora-android-display.service usr/lib/systemd/user' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/android/wayland-protocols.json usr/share/kernora/android' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'generated/android/KernoraShell.apk usr/share/kernora/android' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'BindsTo=kernora-android-display.service' "$android/kernora-android.service" \
  && python3 -c 'import json,sys; t=json.load(open(sys.argv[1])); assert t["xdg_toplevel"]["events"][0]["name"] == "configure" and "zxdg_decoration_manager_v1" in t' "$android/wayland-protocols.json" \
  && timeout 60 python3 -I - "$android/kernora-android-device" <<'EOF' \
  || fail "Android apps do not run ARM apps or pick the right graphics"
import hashlib
import importlib.machinery
import importlib.util
import json
import os
import shutil
import sys
import tempfile
import zipfile


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, path)
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as handle:
        handle.write(text)


device = load("device", sys.argv[1])
os.chown = lambda *args: None
ok = True
with tempfile.TemporaryDirectory() as root:
    def graphics(cards):
        for name in ("drm", "devices", "drivers"):
            shutil.rmtree(os.path.join(root, name), ignore_errors=True)
        drm = os.path.join(root, "drm")
        os.makedirs(drm)
        for card, driver, boot, connected, render in cards:
            pci = os.path.join(root, "devices", card)
            os.makedirs(os.path.join(root, "drivers", driver), exist_ok=True)
            os.makedirs(pci)
            os.symlink(os.path.join(root, "drivers", driver), os.path.join(pci, "driver"))
            if boot is not None:
                write(os.path.join(pci, "boot_vga"), boot + "\n")
            os.makedirs(os.path.join(drm, card))
            os.symlink(pci, os.path.join(drm, card, "device"))
            write(os.path.join(drm, card + "-HDMI-A-1", "status"), "connected\n" if connected else "disconnected\n")
            if render:
                os.makedirs(os.path.join(drm, render))
                os.symlink(pci, os.path.join(drm, render, "device"))
        device.DRM = drm
        return device.software_graphics()

    ok = ok and graphics([("card0", "i915", "0", False, "renderD128"), ("card1", "nvidia", "1", True, "renderD129")])
    ok = ok and not graphics([("card0", "i915", "1", True, "renderD128"), ("card1", "nvidia", "0", False, "renderD129")])
    ok = ok and graphics([("card0", "bochs-drm", "1", True, None)])
    ok = ok and not graphics([("card0", "amdgpu", "1", True, "renderD128")])
    ok = ok and graphics([("card0", "simple-framebuffer", None, False, None), ("card1", "nouveau", None, True, "renderD128")])

    cpuinfo = os.path.join(root, "cpuinfo")
    device.CPUINFO = cpuinfo
    device.platform.machine = lambda: "x86_64"
    for vendor, name in (("AuthenticAMD", "ndk"), ("GenuineIntel", "houdini"), ("HygonGenuine", "ndk"), ("CentaurHauls", "")):
        write(cpuinfo, f"processor\t: 0\nvendor_id\t: {vendor}\nflags\t\t: sse4_2\n")
        ok = ok and device.translator() == name

    work = os.path.join(root, "waydroid")
    state = os.path.join(root, "state")
    device.CONFIG = os.path.join(work, "waydroid.cfg")
    device.BASE = os.path.join(work, "waydroid_base.prop")
    device.OVERLAY = os.path.join(work, "overlay", "system")
    device.STATE = state
    device.MANAGED = os.path.join(state, "properties")
    device.CACHE = os.path.join(state, "arm")
    device.INSTALLED = os.path.join(state, "arm-installed")
    write(device.CONFIG, "[waydroid]\nimages_path = /var/lib/waydroid/images\n\n[properties]\nro.custom.user = 1\n")
    write(device.BASE, "ro.hardware.gralloc=gbm\n")

    folder = os.path.join(root, "archive")
    prefix = "vendor_intel_proprietary_houdini-0123/"
    package = os.path.join(root, "houdini.zip")
    with zipfile.ZipFile(package, "w") as handle:
        for name in ("prebuilts/lib64/libhoudini.so", "prebuilts/lib/libhoudini.so", "prebuilts/lib/arm/libc.so",
                     "prebuilts/bin/houdini", "prebuilts/etc/init/houdini.rc", "prebuilts/etc/binfmt_misc/arm_exe",
                     "README.md"):
            handle.writestr(prefix + name, name)
    digest = hashlib.sha256(open(package, "rb").read()).hexdigest()
    device.TRANSLATORS["houdini"].update(url="file://" + package, sha256=digest, size=os.path.getsize(package))
    device.download("houdini")
    ok = ok and os.path.isfile(device.archive("houdini"))
    device.install("houdini")
    overlay = device.OVERLAY
    ok = ok and device.installed() == "houdini" and not os.path.exists(device.archive("houdini"))
    ok = ok and os.path.isfile(os.path.join(overlay, "lib/arm/libc.so"))
    ok = ok and os.stat(os.path.join(overlay, "bin/houdini")).st_mode & 0o777 == 0o755
    ok = ok and not os.path.exists(os.path.join(overlay, "etc/init/houdini.rc"))
    ok = ok and not os.path.exists(os.path.join(overlay, "etc/binfmt_misc"))
    write(cpuinfo, "vendor_id\t: GenuineIntel\n")
    ok = ok and device.arm_status() == "yes"

    device.software_graphics = lambda: True
    ok = ok and device.properties("Kernora PC")
    text = open(device.CONFIG).read()
    ok = ok and "ro.dalvik.vm.native.bridge = libhoudini.so" in text and "ro.hardware.egl = swiftshader" in text
    ok = ok and "ro.product.cpu.abilist64 = x86_64,arm64-v8a" in text and "ro.custom.user = 1" in text
    device.applied()
    write(device.BASE, "".join(f"{key}={value}\n" for key, value in device.wanted("Kernora PC").items()))
    ok = ok and not device.properties("Kernora PC")

    device.software_graphics = lambda: False
    device.remove()
    ok = ok and device.installed() == "" and device.arm_status() == "no"
    ok = ok and not os.path.exists(os.path.join(overlay, "lib/arm")) and os.path.isdir(os.path.join(overlay, "lib"))
    ok = ok and device.properties("Kernora PC")
    text = open(device.CONFIG).read()
    ok = ok and "native.bridge" not in text and "ro.hardware.egl" not in text and "ro.custom.user = 1" in text
    ok = ok and device.properties("Kernora PC")
    device.applied()
    ok = ok and not device.properties("Kernora PC")

    device.TRANSLATORS["houdini"]["sha256"] = "0" * 64
    try:
        device.download("houdini")
        ok = False
    except ValueError:
        ok = ok and not os.path.exists(device.archive("houdini") + ".part")
sys.exit(0 if ok else 1)
EOF
grep -Fq 'setting secure screensaver_enabled 0' "$android/kernora-android-sync" \
  && ! grep -Fq 'screen_off_timeout' "$android/kernora-android-sync" \
  && grep -Fq 'AWAKE = "2147483647"' "$android/kernora-android-windows" \
  && grep -Fq 'setting global private_dns_mode off' "$android/kernora-android-sync" \
  && grep -Fq 'save_report' "$android/kernora-android" \
  && grep -Fq 'runuser -u "$user" -- tee "$target"' "$android/kernora-android" \
  && grep -Fq 'data_app_crash' "$android/kernora-android" \
  && grep -Fq 'copy_screens' "$android/kernora-android" \
  && grep -Fq 'Full UI mode is disabled for system stability.' "$android/waydroid" \
  && grep -Fq '"app list" | "session stop"' "$android/waydroid" \
  && grep -Fq 'com.google.android.googlequicksearchbox com.google.android.apps.messaging' "$android/kernora-android-sync" \
  && grep -Fq '"$device" suspend-action stop' "$android/kernora-android" \
  && grep -Fq 'READY = pathlib.Path.home() / ".cache/kernora/android-ready"' "$android/kernora-android-session" \
  && grep -Fq 'exec /usr/libexec/kernora-android graphics-check' "$android/kernora-android-refresh" \
  && grep -Fq 'graphics_check' "$android/kernora-android" \
  && grep -Fq "pgrep -f '^python3 /usr/bin/waydroid.waydroid session start'" "$android/kernora-android" \
  && grep -Fq 'if not booted() and graphics_check():' "$android/kernora-android-session" \
  && ! grep -Fq 'setprop persist.waydroid' "$android/kernora-android-sync" \
  && [[ "$(grep -n 'ExecStartPre=' "$android/kernora-android.service" | head -n 1)" == *'kernora-android-session --prepare'* ]] \
  && timeout 60 python3 -I - "$android/kernora-android-device" "$android/kernora-android-windows" "$android/kernora-android-session" <<'EOF' \
  || fail "Android apps do not span every screen, report problems or keep downloads going"
import importlib.machinery
import importlib.util
import json
import os
import subprocess
import sys
import tempfile


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, path)
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


device = load("device", sys.argv[1])
windows = load("windows", sys.argv[2])
session = load("session", sys.argv[3])
ok = True
with tempfile.TemporaryDirectory() as root:
    drm = os.path.join(root, "drm")
    os.makedirs(os.path.join(root, "virtio0"))
    os.makedirs(os.path.join(root, "drivers", "virtio_gpu"))
    os.symlink(os.path.join(root, "drivers", "virtio_gpu"), os.path.join(root, "virtio0", "driver"))
    for node in ("card0", "renderD128"):
        os.makedirs(os.path.join(drm, node))
        os.symlink(os.path.join(root, "virtio0"), os.path.join(drm, node, "device"))
    os.makedirs(os.path.join(drm, "card0-Virtual-1"))
    with open(os.path.join(drm, "card0-Virtual-1", "status"), "w") as handle:
        handle.write("connected\n")
    device.DRM = drm
    features = os.path.join(root, "virtio0", "features")
    with open(features, "w") as handle:
        handle.write("0000000000000000000000000000000001\n")
    ok = ok and device.software_graphics()
    with open(features, "w") as handle:
        handle.write("1100000000000000000000000000000001\n")
    ok = ok and not device.software_graphics()

    pci = os.path.join(root, "pci0")
    os.makedirs(os.path.join(pci, "virtio1"))
    os.makedirs(os.path.join(root, "drivers", "virtio-pci"))
    os.symlink(os.path.join(root, "drivers", "virtio-pci"), os.path.join(pci, "driver"))
    for node in ("card0", "renderD128"):
        os.remove(os.path.join(drm, node, "device"))
        os.symlink(pci, os.path.join(drm, node, "device"))
    with open(os.path.join(pci, "virtio1", "features"), "w") as handle:
        handle.write("0100000000000000000000000000110010000000100000000000000000000000\n")
    ok = ok and device.software_graphics()
    with open(os.path.join(pci, "virtio1", "features"), "w") as handle:
        handle.write("1100000000000000000000000000110010000000100000000000000000000000\n")
    ok = ok and not device.software_graphics()
    device.FORCED = os.path.join(root, "graphics-software")
    with open(device.FORCED, "w") as handle:
        handle.write(device.signature() + "\n")
    ok = ok and device.software_graphics() and device.signature() == "card0=virtio-pci renderD128=virtio-pci"
    with open(device.FORCED, "w") as handle:
        handle.write("card0=i915\n")
    ok = ok and not device.software_graphics()

    screens = os.path.join(root, "screens")
    device.SCREENS = screens
    device.software_graphics = lambda: False
    device.installed = lambda: ""
    with open(screens, "w") as handle:
        handle.write("0,0,1280,800\n1280,0,1920,1080\n")
    props = device.wanted("Kernora PC")
    ok = ok and props.get("persist.waydroid.width") == "1984" and props.get("persist.waydroid.height") == "1144"
    ok = ok and props.get("persist.wm.debug.caption_on_shell") == "true"
    os.remove(screens)
    ok = ok and "persist.waydroid.width" not in device.wanted("Kernora PC")

layout = {"outputs": [
    {"enabled": True, "priority": 2, "pos": {"x": 1536, "y": 0}, "scale": 1, "rotation": 1, "currentModeId": "b",
     "modes": [{"id": "a", "size": {"width": 800, "height": 600}}, {"id": "b", "size": {"width": 2560, "height": 1440}}]},
    {"enabled": True, "priority": 1, "pos": {"x": 0, "y": 0}, "scale": 1.25, "rotation": 1, "currentModeId": "1",
     "modes": [{"id": "1", "size": {"width": 1920, "height": 1080}}]},
    {"enabled": False, "priority": 3, "pos": {"x": 0, "y": 0}, "scale": 1, "currentModeId": "1",
     "modes": [{"id": "1", "size": {"width": 1024, "height": 768}}]},
]}
session.quiet = lambda *args, **kwargs: subprocess.CompletedProcess(args, 0, json.dumps(layout), "")
ok = ok and session.kernora_screens() == [(0, 0, 1536, 864), (1536, 0, 2560, 1440)]
sys.exit(0 if ok else 1)
EOF
grep -Fxq 'data/android/zz-kernora-composer.rc usr/share/kernora/android' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'generated/android/libkernora-android-layers.so usr/share/kernora/android' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'kernora-android-layers.c' "$package_root/debian/rules" \
  && grep -Eq '^Build-Depends:.* gcc,' "$package_root/debian/control" \
  && grep -Fq 'composer_target=$work/overlay/system/etc/init' "$android/kernora-android" \
  && grep -Fq 'layers_target=$work/overlay/vendor/lib64' "$android/kernora-android" \
  && grep -Fq 'setenv LD_PRELOAD /vendor/lib64/libkernora-android-layers.so' "$android/zz-kernora-composer.rc" \
  && grep -Fxq '    override' "$android/zz-kernora-composer.rc" \
  || fail "the Android layer library is not packaged or installed"
layers_test=$(mktemp -d)
cat > "$layers_test/harness.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernora-android-layers.c"

static char seen[NAME_SIZE + 1];
static const char *gralloc = "minigbm_gbm_mesa";
static unsigned short frame[4] = {0xf800, 0x07e0, 0x001f, 0xffff};
static struct wayland_buffer created;

static void *fake_split(void *result, const void *name)
{
    struct text value = read_string(name);
    memcpy(seen, value.data, value.size);
    seen[value.size] = 0;
    return result;
}

static void *fake_create(void **result, void *display, const struct buffer_metadata *metadata, const void *handle)
{
    (void)display;
    created.handle = handle;
    created.metadata = *metadata;
    *result = &created;
    return result;
}

static int fake_lock(void *mapper, const void *handle, unsigned int usage, const void *bounds, void **address, int *pixel, int *stride)
{
    (void)mapper; (void)handle; (void)usage; (void)bounds; (void)pixel; (void)stride;
    *address = frame;
    return 0;
}

int dladdr(const void *address, struct library_info *info)
{
    (void)address;
    info->file = "hwcomposer";
    return 1;
}

void *dlopen(const char *file, int flags)
{
    (void)file; (void)flags;
    return &created;
}

void *dlsym(void *library, const char *symbol)
{
    (void)library;
    return !strcmp(symbol, SPLIT_SYMBOL) ? (void *)fake_split : !strcmp(symbol, CREATE_SYMBOL) ? (void *)fake_create : (void *)fake_lock;
}

int __system_property_get(const char *name, char *value)
{
    (void)name;
    strcpy(value, gralloc);
    return 0;
}

#define SPLIT _ZN24split_layer_names_helper16split_layer_nameERKNSt3__112basic_stringIcNS0_11char_traitsIcEENS0_9allocatorIcEEEE

static void name(const char *text)
{
    size_t size = strlen(text);
    char result[96];
    if (size <= 22) {
        unsigned char small[24] = {0};
        small[0] = (unsigned char)(size << 1);
        memcpy(small + 1, text, size);
        SPLIT(result, small);
        return;
    }
    struct long_string full = {size + 2, size, text};
    full.capacity |= 1;
    SPLIT(result, &full);
}

int main(void)
{
    name("TID:45#org.example/org.example.Main#185");
    name("org.example/org.example.Main(BLAST)#194");
    if (strcmp(seen, "TID:45#org.example/org.example.Main(BLAST)#194")) return 1;
    name("org.example/org.example.Main$Background#195");
    if (strcmp(seen, "TID:45#org.example/org.example.Main$Background#195")) return 2;
    name("org.example/org.example.Player(BLAST)#196");
    if (strcmp(seen, "TID:45#org.example/org.example.Player(BLAST)#196")) return 3;
    name("InputMethod#9");
    if (strcmp(seen, "InputMethod#9")) return 4;
    name("org.other/org.other.Main(BLAST)#7");
    if (strcmp(seen, "org.other/org.other.Main(BLAST)#7")) return 5;
    name("TID:46#org.example/org.example.Main#300");
    name("org.example/org.example.Main(BLAST)#301");
    if (strcmp(seen, "TID:46#org.example/org.example.Main(BLAST)#301")) return 6;
    name("TID:47#org.example/org.example.Second#302");
    name("org.example/org.example.Main(BLAST)#303");
    if (strcmp(seen, "TID:46#org.example/org.example.Main(BLAST)#303")) return 11;
    void *result = NULL;
    int handle = 0;
    struct buffer_metadata metadata = {2, 2, 2, HAL_RGB_565};
    _Z20create_shm_wl_bufferP7displayRK15buffer_metadataPK13native_handle(&result, NULL, &metadata, &handle);
    if (created.metadata.format != HAL_RGB_565 || video_of(&handle) == NULL) return 7;
    void *address = NULL;
    _ZN7android19GraphicBufferMapper4lockEPK13native_handlejRKNS_4RectEPPvPiS9_(NULL, &handle, 3, NULL, &address, NULL, NULL);
    unsigned int *pixel = address;
    if (pixel[0] != 0xff0000ffu || pixel[1] != 0xff00ff00u || pixel[2] != 0xffff0000u || pixel[3] != 0xffffffffu) return 8;
    int other = 0;
    _ZN7android19GraphicBufferMapper4lockEPK13native_handlejRKNS_4RectEPPvPiS9_(NULL, &other, 3, NULL, &address, NULL, NULL);
    if (address != frame) return 9;
    metadata.format = HAL_RGBX_8888;
    _Z20create_shm_wl_bufferP7displayRK15buffer_metadataPK13native_handle(&result, NULL, &metadata, &handle);
    if (video_of(&handle) != NULL) return 10;
    return 0;
}
EOF
gcc -std=c11 -Wall -Wextra -Wno-unused-function -I"$android" -o "$layers_test/harness" "$layers_test/harness.c" \
  && "$layers_test/harness" \
  && gcc -std=c11 -Wall -Wextra -Werror -O2 -fPIC -shared -nostdlib -ffreestanding -fno-builtin -fno-stack-protector \
       -o "$layers_test/layers.so" "$android/kernora-android-layers.c" \
  && [[ $(nm -D --defined-only "$layers_test/layers.so" | grep -c ' T ') -eq 3 ]] \
  || fail "the Android layer library gives video layers the wrong task"
rm -rf "$layers_test"
timeout 60 python3 -I - "$android/kernora-android-display" "$android/wayland-protocols.json" "$android/kernora-android-windows" <<'EOF' \
  || fail "Android windows do not take clicks in the right order"
import importlib.machinery
import importlib.util
import json
import socket
import struct
import sys
import time


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, path)
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


display = load("display", sys.argv[1])
windows = load("windows", sys.argv[3])
with open(sys.argv[2], encoding="utf-8") as handle:
    protocols = json.load(handle)
first, second = socket.socketpair()
third, fourth = socket.socketpair()
session = display.Session(protocols, "/tmp", {}, set(), first, third)
session.tell_helper = lambda line: None


def opcode(interface, name):
    return [item["name"] for item in protocols[interface]["events"]].index(name)


def window(client):
    server = session.client_object(client, "wl_surface")
    item = display.Surface()
    item.server_id = server
    item.client_surface = client
    session.surfaces[client] = item
    return item, server


def layer(client, parent):
    item, server = window(client)
    item.parent = parent
    return item, server


keyboard = session.client_object(20, "wl_keyboard")
pointer = session.client_object(21, "wl_pointer")
session.keyboard = 20
one, one_server = window(30)
two, two_server = window(31)
one_layer, one_layer_server = layer(32, one)
two_layer, two_layer_server = layer(33, two)


def enter(server):
    session.event(keyboard, opcode("wl_keyboard", "enter"), struct.pack("<III", 7, server, 0))


def hover(server, x=256, y=512):
    session.event(pointer, opcode("wl_pointer", "enter"), struct.pack("<IIII", 8, server, x, y))


def press(state=1):
    session.event(pointer, opcode("wl_pointer", "button"), struct.pack("<IIII", 9, 1, 272, state))


def sent(interface, name, target):
    word = opcode(interface, name)
    data = bytes(session.client_out)
    found = []
    while data:
        client, header = struct.unpack_from("<II", data)
        size = header >> 16
        if client == target and header & 0xFFFF == word:
            found.append(data[8:size])
        data = data[size:]
    return found


enter(one_server)
ok = session.front is one and len(sent("wl_keyboard", "enter", 20)) == 1 and time.monotonic() < session.input_held_until
session.front_settled()
session.client_out.clear()
hover(two_layer_server)
ok = ok and session.pointed is two and session.parked_motion is not None and not sent("wl_pointer", "motion", 21)
session.event(pointer, opcode("wl_pointer", "motion"), struct.pack("<III", 1, 300, 400))
ok = ok and not sent("wl_pointer", "motion", 21)
enter(two_server)
ok = ok and session.front is two and len(sent("wl_keyboard", "enter", 20)) == 1
press()
press(0)
ok = ok and not sent("wl_pointer", "button", 21) and len(session.held_input) == 3
session.front_settled()
ok = ok and len(sent("wl_pointer", "motion", 21)) == 1 and len(sent("wl_pointer", "button", 21)) == 1
ok = ok and session.held_input and time.monotonic() < session.input_held_until
session.input_held_until = 0.0
session.release_input()
ok = ok and len(sent("wl_pointer", "button", 21)) == 2 and not session.held_input
session.client_out.clear()
session.front = one
session.pointed = two
press()
ok = ok and sent("wl_keyboard", "enter", 20)[0][4:8] == struct.pack("<I", 31)
ok = ok and not sent("wl_pointer", "button", 21) and session.front is two
session.front_settled()
session.input_held_until = 0.0
session.client_out.clear()
session.focused = 30
session.front = two
session.event(keyboard, opcode("wl_keyboard", "key"), struct.pack("<IIII", 9, 1, 30, 1))
ok = ok and sent("wl_keyboard", "enter", 20)[0][4:8] == struct.pack("<I", 30) and session.front is one
session.front_settled()
session.input_held_until = 0.0
session.client_out.clear()
hover(two_layer_server)
ok = ok and not sent("wl_pointer", "motion", 21)
session.event(pointer, opcode("wl_pointer", "axis"), struct.pack("<IIi", 1, 0, 2560))
ok = ok and session.front is two and sent("wl_keyboard", "enter", 20)[0][4:8] == struct.pack("<I", 31)
session.input_held_until = time.monotonic() + 1
session.held_input.append((99, b"gone", False))
session.input_held_until = 0.0
session.release_input()
ok = ok and b"gone" not in bytes(session.client_out)
for item in (first, second, third, fourth):
    item.close()

ok = ok and windows.FOCUS.match("I/wm_focused_root_task: [0,0,72,73,setFocusedTask]").group(1) == "72"
ok = ok and windows.FOCUS.match("I/wm_focused_root_task(  254): [0,0,88,87,moveTaskToFront findTaskToMoveToFront]").group(1) == "88"
ok = ok and not windows.EVENT.match("I/wm_focused_root_task: [0,0,72,73,setFocusedTask]")


class Shell:
    def __init__(self, top=5):
        self.commands = []
        self.top = top

    def run(self, command):
        self.commands.append(command)
        if command == "dumpsys input":
            return ("  Windows:\n      0: name='StatusBar', id=1\n"
                    f"      2: name='Embedded{{Caption of Task={self.top}}}', id=714 frame=[3,3][1120,4]\n"
                    "      7: name='Embedded{Caption of Task=7}', id=674\n")
        if command.startswith("dumpsys"):
            return ("  * Task{abc #7 type=standard A=1000:org.example U=0 visible=true mode=freeform translucent=false sz=1}\n"
                    "    mBounds=Rect(3, 3 - 1120, 633)\n")
        return ""


front = windows.Front.__new__(windows.Front)
front.shell = Shell()
front.reorder(7)
ok = ok and len(front.shell.commands) == 3
ok = ok and "activity_task 49 i32 7 i32 1 i32 3 i32 3 i32 1120 i32 633 i32 3" in front.shell.commands[2]
ok = ok and "service call window 104 i32 1" in front.shell.commands[2]
front.shell = Shell()
front.reorder(8)
ok = ok and len(front.shell.commands) == 2
front.shell = Shell(top=7)
front.reorder(7)
ok = ok and front.shell.commands == ["dumpsys input"]
sys.exit(0 if ok else 1)
EOF
python3 "$project_root/tests/android-permissions/run.py" \
  || fail "Android permission layers expand the window or lose their stacking order"
grep -Fq 'loadTemplate("org.kde.plasma.desktop.defaultPanel")' \
  "$data_root/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  && ! grep -Fq 'new Panel' "$data_root/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  || fail "the first login does not use the default panel template"
grep -Fxq 'data/panel/layout.js usr/share/plasma/layout-templates/org.kde.plasma.desktop.defaultPanel/contents' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/panel/kernora-panel-shortcuts usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'org.kde.plasma.desktop.defaultPanel/contents/layout.js' "$package_root/debian/kernora-desktop.preinst" \
  && grep -Fq 'org.kde.plasma.desktop.defaultPanel/contents/layout.js' "$package_root/debian/kernora-desktop.postrm" \
  && [[ -x "$data_root/panel/kernora-panel-shortcuts" ]] \
  || fail "Add Panel does not offer the Kernora panel"
! grep -Eq 'kickoff|pager|digitalclock|showdesktop' "$data_root/panel/layout.js" \
  || fail "the default panel still has KDE's widgets"
grep -Fxq 'data/panel/kernora-panel-layout usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/panel/Panel.qml usr/share/plasma/shells/org.kde.plasma.desktop/contents/views' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'generated/plasmoids/org.kernora.datetime usr/share/plasma/plasmoids' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/panel/statusbar/contents/layout.js usr/share/plasma/layout-templates/org.kernora.desktop.statusBar/contents' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'datetime:org.kernora.datetime' "$package_root/debian/rules" \
  && grep -Fq '"$shell/views/Panel.qml"' "$package_root/debian/kernora-desktop.preinst" \
  && grep -Fq '"$shell/views/Panel.qml"' "$package_root/debian/kernora-desktop.postrm" \
  && grep -Fq '"Id": "org.kernora.desktop.statusBar"' "$data_root/panel/statusbar/metadata.json" \
  && grep -Fq 'loadTemplate("org.kernora.desktop.statusBar")' "$data_root/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  && grep -Fq 'bar.addWidget("org.kernora.datetime")' "$data_root/panel/statusbar/contents/layout.js" \
  && grep -Fq 'bar.location = "top"' "$data_root/panel/statusbar/contents/layout.js" \
  || fail "the status bar is not installed"
grep -Fq 'applet.pluginName === "org.kernora.datetime"' "$data_root/panel/Panel.qml" \
  && grep -Fq 'Kirigami.Theme.textColor: root.statusBar ? root.statusBarInk : undefined' "$data_root/panel/Panel.qml" \
  && ! grep -Fq 'color: Kirigami.Theme.backgroundColor' "$data_root/panel/Panel.qml" \
  && ! grep -Fq 'shadowEnabled' "$data_root/panel/Panel.qml" \
  && grep -Fq 'return root.statusBar ? PlasmaCore.Types.NoBackground' "$data_root/panel/Panel.qml" \
  && grep -Fq 'panel.thickness = 36' "$data_root/panel/Panel.qml" \
  && grep -Fq 'if (statusBar) {' "$data_root/panel/Panel.qml" \
  && grep -Fq 'squarePanel ? ["square", pre, ""] : [pre, ""]' "$data_root/panel/Panel.qml" \
  && grep -Fq 'launcherApplet.configuration?.panelShape' "$data_root/panel/Panel.qml" \
  || fail "the status bar does not draw like a status bar"
shade_ui="$package_root/data/shell/shade/contents/ui"
grep -Fq 'readonly property bool googlebook: fromTop' "$shade_ui/ShadeSheet.qml" \
  && grep -Fq 'sourceComponent: QuickPanel {' "$shade_ui/ShadeSheet.qml" \
  && grep -Fq 'category: "GooglebookTiles"' "$shade_ui/QuickPanel.qml" \
  && grep -Fq '["quickshare", 2], ["mic", 2], ["dark", 2], ["keyboard", 2]' "$shade_ui/QuickPanel.qml" \
  && grep -Fq 'icon: "kernora-tiles-edit"' "$shade_ui/QuickPanel.qml" \
  && grep -Fq 'panel.backend.powerMenu();' "$shade_ui/QuickPanel.qml" \
  && grep -Fq 'onIconClicked: panel.backend.toggleMute()' "$shade_ui/QuickPanel.qml" \
  && grep -Fq 'onClicked: panel.sheet.detail = "audio"' "$shade_ui/QuickPanel.qml" \
  && grep -Fq 'Keyboards.KeyboardLayout' "$shade_ui/KeyboardPanel.qml" \
  && grep -Fq 'model.PulseObject.default = true' "$shade_ui/AudioPanel.qml" \
  && grep -Fq 'function undo(): void' "$shade_ui/TileGrid.qml" \
  && grep -Fq 'onMediaRequested: mediaPopup.toggle()' "$shade_ui/main.qml" \
  && grep -Fq 'property bool googlebook: false' "$shade_ui/TileGrid.qml" \
  && grep -Fq 'signal iconClicked()' "$package_root/data/shell/m3/MSlider.qml" \
  && grep -Fq '("dashboard_2_edit", True, "actions", ["kernora-tiles-edit"])' "$package_root/tools/symbols_map.py" \
  && grep -Fq 'msgstr "Доступ к микрофону"' "$package_root/data/shell/po/plasma_applet_org.kernora.quicksettings.ru.po" \
  || fail "the Googlebook quick settings are incomplete"
launcher_ui="$package_root/data/shell/launcher/contents/ui"
grep -Fxq 'singleton LauncherState 1.0 LauncherState.qml' "$package_root/data/shell/bartint/qmldir" \
  && grep -Fq 'entry name="menuStyle"' "$package_root/data/shell/launcher/contents/config/main.xml" \
  && grep -Fq 'preferredRepresentation: googlebook ? fullRepresentation : compactRepresentation' "$launcher_ui/main.qml" \
  && grep -Fq 'backgroundHints: PlasmaCore.Dialog.NoBackground' "$launcher_ui/DrawerWindow.qml" \
  && grep -Fq 'readonly property real scrimOpacity: pixel ? (M3.dark ? 0.64 : 0.32) : M3.dark ? 0.55 : 0' "$launcher_ui/DrawerScene.qml" \
  && grep -Fq 'import org.kernora.shell\nWindowBlur { radius: 28 }' "$launcher_ui/DrawerScene.qml" \
  && grep -Fq 'M3.withAlpha(M3.surfaceContainerHigh, M3.dark ? 0.72 : 0.62)' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'layer.enabled: root.whiteDock' "$data_root/panel/Panel.qml" \
  && grep -Fq '(root.fromTop && !M3.dark ? 0 : 0.32)' "$package_root/data/shell/shade/contents/ui/ShadeWindow.qml" \
  && grep -Fq 'property: "scrim"' "$launcher_ui/DrawerScene.qml" \
  && grep -Fq 'width: scene.pixel ? Math.min(scene.areaWidth, 848) : Math.min(scene.areaWidth - 32, Math.round(height / 1.19))' "$launcher_ui/DrawerScene.qml" \
  && grep -Fq 'roundToIconSize: false' "$launcher_ui/DrawerTile.qml" \
  && grep -Fq 'wrapMode: root.pixel ? Text.NoWrap : fitSize < minSize ? Text.Wrap : Text.WordWrap' "$launcher_ui/DrawerTile.qml" \
  && grep -Fq '(sheet.searching ? input : grid).forceActiveFocus();' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'i18n("Search web and more")' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'source: "librewolf"' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'readonly property int columns: 6' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'runners: ["org.kernora.settings"]' "$launcher_ui/DrawerResults.qml" \
  && grep -Fq 'runDetached("librewolf --search " + quoted(text));' "$launcher_ui/main.qml" \
  && grep -Fq 'typeof item.removeLauncher === "function"' "$launcher_ui/main.qml" \
  && grep -Fq 'i18n("Add to Home screen")' "$launcher_ui/DrawerSheet.qml" \
  && grep -Fq 'onDragStarted: window.dragging = true' "$launcher_ui/DrawerWindow.qml" \
  && grep -Fq 'LauncherState.requestOpen(Screen.name);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'LauncherState.screen === Screen.name ? LauncherState.scrim : 0' "$data_root/panel/Panel.qml" \
  && grep -Fq 'launcher.writeConfig("menuStyle", "googlebook");' "$data_root/panel/statusbar.js" \
  && grep -Fq 'launcher.writeConfig("menuStyle", "classic");' "$data_root/panel/classic.js" \
  && grep -Fq 'msgstr "Поиск в интернете и не только"' "$package_root/data/shell/po/plasma_applet_org.kernora.launcher.ru.po" \
  || fail "the Googlebook apps menu is incomplete"
grep -Fxq 'module org.kernora.bartint' "$package_root/data/shell/bartint/qmldir" \
  && grep -Fxq 'singleton BarTint 1.0 BarTint.qml' "$package_root/data/shell/bartint/qmldir" \
  && grep -Fq 'cp -a data/shell/bartint generated/style/org/kernora/bartint' "$package_root/debian/rules" \
  && grep -Fxq 'data/folderview/StatusBarProbe.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'wallpaper: root.wallpaper ?? null' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'mean > 0.7 && darkPixels <= count * 0.05' "$data_root/folderview/StatusBarProbe.qml" \
  && grep -Fq 'BarTint.report(Screen.name, left.dark, right.dark);' "$data_root/folderview/StatusBarProbe.qml" \
  && grep -Fq 'BarTint.ink(Screen.name, "left")' "$package_root/data/shell/datetime/contents/ui/main.qml" \
  && grep -Fq 'BarTint.ink(Screen.name, "right")' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'BarTint.ink(Screen.name, "right")' "$data_root/notifications/kernora/CompactRepresentation.qml" \
  || fail "the status bar does not follow the wallpaper under it"
grep -Fq 'ConfigFile("kernora-shellrc", "Layout")' "$data_root/panel/layout.js" \
  && grep -Fq 'panel.floating = false;' "$data_root/panel/layout.js" \
  && [[ $(grep -c 'panel.addWidget("org.kde.plasma.panelspacer");' "$data_root/panel/layout.js") -eq 2 ]] \
  && ! grep -Fq 'lengthMode = "fit"' "$data_root/panel/layout.js" "$data_root/panel/statusbar.js" "$data_root/panel/classic.js" \
  && grep -Fq '["org.kde.plasma.systemtray", "org.kde.plasma.notifications", "org.kernora.quicksettings"]' "$data_root/panel/statusbar.js" \
  && grep -Fq 'dock.floating = false;' "$data_root/panel/statusbar.js" \
  && grep -Fq 'layoutConfig.writeEntry("style", "classic");' "$data_root/panel/classic.js" \
  && grep -Fq 'quick.globalShortcut = "Meta+A";' "$data_root/panel/classic.js" \
  && [[ -x "$data_root/panel/kernora-panel-layout" ]] \
  && python3 -c 'import ast, sys; ast.parse(open(sys.argv[1]).read())' "$data_root/panel/kernora-panel-layout" \
  && grep -Fq 'usage: kernora-panel-layout status | migrate | style statusbar|classic | shape square|round | panel square|round' "$data_root/panel/kernora-panel-layout" \
  && grep -Fq 'fcntl.flock(lock, fcntl.LOCK_EX)' "$data_root/panel/kernora-panel-layout" \
  && grep -Fxq 'data/panel/org.kernora.panel-layout.desktop etc/xdg/autostart' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'Exec=/usr/libexec/kernora-panel-layout migrate' "$data_root/panel/org.kernora.panel-layout.desktop" \
  && grep -Fxq 'X-KDE-autostart-phase=2' "$data_root/panel/org.kernora.panel-layout.desktop" \
  && ! grep -rq 'kernora_status_bar' "$package_root/debian" \
  && grep -Fq 'panel.floating = false;' "$data_root/panel/Panel.qml" \
  || fail "the bottom panel does not keep its full width when the status bar moves up"
theme_out=$(mktemp -d)
(cd "$package_root/tools" && python3 gen-plasma-theme ../data/symbols "$theme_out/kernora") >/dev/null
grep -Fq 'id="square-center"' "$theme_out/kernora/widgets/panel-background.svg" \
  && grep -Fq 'id="mask-square-center"' "$theme_out/kernora/widgets/panel-background.svg" \
  && grep -Fq 'id="square-center"' "$theme_out/kernora/solid/widgets/panel-background.svg" \
  || fail "the theme has no square panel"
rm -rf "$theme_out"
grep -Fq '"kernora-bar-notifications"' "$package_root/tools/symbols_map.py" \
  && grep -Fq 'implicitHeight: 13 * iconScale' "$package_root/data/shell/shade/contents/ui/EthernetSignal.qml" \
  && grep -Fq 'EthernetSignal {' "$package_root/data/shell/shade/contents/ui/StatusIcons.qml" \
  && grep -Fxq 'Files: data/shell/shade/contents/ui/EthernetSignal.qml' "$package_root/debian/copyright" \
  && grep -Fq '"kernora-bar-wifi-4"' "$package_root/tools/symbols_map.py" \
  && grep -Fq 'UnifiedBattery {' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq '"kernora-bar-wifi-off"' "$package_root/data/shell/shade/contents/ui/StatusIcons.qml" \
  && grep -Fq 'source: root.backend.mediaIconName || "audio-x-generic"' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq '"kernora-bar-notifications"' "$data_root/notifications/kernora/CompactRepresentation.qml" \
  && grep -Fq 'NotificationBell {' "$data_root/notifications/kernora/CompactRepresentation.qml" \
  && grep -Fq 'ic_notification_bell_unread_base' "$package_root/debian/copyright" \
  && grep -Fq 'WifiSignal {' "$package_root/data/shell/shade/contents/ui/StatusIcons.qml" \
  && grep -Fq 'readonly property int drawn: [0, 1, 2, 2, 3]' "$package_root/data/shell/shade/contents/ui/WifiSignal.qml" \
  && grep -Fq 'fromTop: root.fromTop' "$package_root/data/shell/shade/contents/ui/ShadeWindow.qml" \
  && grep -Fq 'Qt.locale().amText, Qt.locale().pmText' "$package_root/data/shell/datetime/contents/ui/main.qml" \
  && grep -Fq 'msgid "Time and Date"' "$package_root/data/shell/po/plasma_applet_org.kernora.datetime.ru.po" \
  && grep -Fq 'entry name="panelShape"' "$package_root/data/shell/launcher/contents/config/main.xml" \
  && grep -Fq 'square: Plasmoid.configuration.buttonShape !== "round"' "$package_root/data/shell/launcher/contents/ui/main.qml" \
  || fail "the status bar does not look like Googlebook"
grep -Fq 'return main.homeCellWidth;' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'return main.homeCellHeight;' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'Math.floor(homeRect.height / iconCellHeight)' "$data_root/folderview/FolderView.qml" \
  || fail "home icons and widgets do not share one grid like Pixel"
grep -Fq 'readonly property string itemUrl: model.blank ? "" : String(model.url)' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'launcherHelper.connectSource("/usr/bin/kernora-appgroup drop "' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'if (row !== -1 && main.groupDrop(gridView.itemAt(dropPos.x, dropPos.y), event.mimeData)) {' "$data_root/folderview/FolderView.qml" \
  || fail "dropping an app onto another app does not make a group"
grep -Fxq 'data/folderview/HomeOptions.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'interval: 400' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'ContainmentLayoutManager.AppletsLayout.Manual' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'readonly property real narrowWidth: 216' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq 'readonly property real wideWidth: 348' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq 'readonly property real tileLarge: 137' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq '"activateLauncherMenu"' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq 'Files.setWallpaper(item.entry);' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq '"kernora-settings --fullscreen "' "$data_root/folderview/HomeOptions.qml" \
  && grep -Fq 'property bool edgeBack: false' "$data_root/ui/Page.qml" \
  || fail "the Android home menu is missing"
grep -Fxq 'data/folderview/SpringLoaded.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'return (1 - 0.35 / (0.35 + value)) / (1 - 0.35 / 1.35);' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'readonly property real springShift: shrunkTop - height * (1 - springScale) / 2' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'opacity: 0.2 * Math.max(0, spring.linear)' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'const duration = spring.motionMs(285);' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'value: main.homeScale * spring.pageScale' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'main.springBegin(pressedItem, mouse.x, mouse.y);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'dir.drop(target, springDrop, row, root.isContainment && !Plasmoid.immutable);' "$data_root/folderview/FolderView.qml" \
  || fail "dragging a desktop icon does not open the Pixel drag screen"
grep -Fxq 'data/folderview/UninstallDialog.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/folderview/AppToast.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'readonly property real buttonGap: wide ? 32 : 28' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'spring.uninstall(url);' "$data_root/folderview/SpringLoaded.qml" \
  && grep -Fq 'text: i18nd("kernora-ui", "Uninstall this app?")' "$data_root/folderview/UninstallDialog.qml" \
  && grep -Fq 'easing.bezierCurve: [0.1, 0.7, 0.1, 1, 1, 1]' "$data_root/folderview/UninstallDialog.qml" \
  && grep -Fq 'interval: 3500' "$data_root/folderview/AppToast.qml" \
  && grep -Fq 'const command = "/usr/libexec/kernora-uninstall " + [removal.kind, removal.target, removal.name || ""].map(main.quoted).join(" ");' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'main.grabIconOnly(item);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq '"uninstall": removable(name, entry) if app and name.endswith(".desktop") else None,' "$data_root/folderview/kernora-home-entry" \
  && grep -Fq 'if not package or package.startswith(SYSTEM_PREFIXES) or needed(package):' "$data_root/folderview/kernora-home-entry" \
  && grep -Fq '"launchers": launchers, "also": also}' "$data_root/folderview/kernora-home-entry" \
  && grep -Fq 'i18nd("kernora-ui", "This also uninstalls %1.", dialog.alsoRemoved.join(", "))' "$data_root/folderview/UninstallDialog.qml" \
  && grep -Fq 'msgid "This also uninstalls %1."' "$data_root/shell/po/kernora-ui.ru.po" \
  || fail "dragging an app to Uninstall does not ask like Android and remove it"
grep -Fxq 'generated/picker/* usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui/picker' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/folderview/HomeGrid.js usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'cp data/folderview/picker/*.qml data/explorer/WidgetPreview.qml' "$package_root/debian/rules" \
  && grep -Fq 'explorer.addApplet(HomeGrid.plugin(entry));' "$data_root/folderview/picker/WidgetPicker.qml" \
  && grep -Fq '"text/x-plasmoidservicename": cell.plugin' "$data_root/folderview/picker/WidgetCell.qml" \
  && grep -Fq 'property: "cellWidth"' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'longPressThreshold: 0.4' "$data_root/widgets/common/LiftHandler.qml" \
  && grep -Fq 'readonly property bool overRemove: dragging && removeTarget.hit(pointer)' "$data_root/editmode/ConfigOverlay.qml" \
  || fail "the Android widget picker or widget grid is missing"
grep -Fq '"org.kernora.widget.clock#analog", "org.kernora.widget.clock#digital"' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '"org.kernora.widget.clock#stacked", "org.kernora.widget.stopwatch",' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '"org.kernora.widget.timer", "org.kernora.widget.worldclock"] },' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '0.965 + 0.033 * Math.cos(12 * angle)' "$data_root/widgets/common/ClockFace.qml" \
  && grep -Fq 'face.dark ? M3.accent1_100 : M3.accent1_500' "$data_root/widgets/common/ClockFace.qml" \
  && grep -Fq 'data/widgets/common/ClockFace.qml data/widgets/common/WeatherFace.qml' "$package_root/debian/rules" \
  && grep -Fq 'return first.concat(rest).slice(0, 8);' "$data_root/widgets/worldclock/contents/ui/ConfigCity.qml" \
  && grep -Fq '<default>stacked</default>' "$data_root/widgets/clock/contents/config/main.xml" \
  || fail "the clock widgets are not the Google Clock analog, digital, stacked and world clocks"
grep -Fxq 'data/editmode/HomeDrop.qml usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/editmode/GridReorder.js usr/share/plasma/plasmoids/org.kde.desktopcontainment/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'function calculate(ctx, pixelX, pixelY, spanX, spanY)' "$data_root/editmode/GridReorder.js" \
  && grep -Fq 'interval: 650' "$data_root/editmode/HomeDrop.qml" \
  && grep -Fq 'overlay.place(homeDrop.finish());' "$data_root/editmode/ConfigOverlay.qml" \
  && grep -Fq 'main.followPicker(event.x, event.y);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'function makeRoom(ctx, rect, direction)' "$data_root/editmode/GridReorder.js" \
  && grep -Fq 'if (!homeDrop.makeRoom(rect, direction)) {' "$data_root/editmode/ConfigOverlay.qml" \
  && grep -Fq 'scene.waitForShrink(widgetCell);' "$data_root/folderview/picker/WidgetPicker.qml" \
  && grep -Fq 'HomeGrid.reconfigurable.indexOf(pluginName) >= 0' "$data_root/editmode/ConfigOverlay.qml" \
  || fail "widgets do not move on the grid like on a Pixel"
grep -Fq 'data/widgets/common/TimerFace.qml data/widgets/common/SymbolIcon.qml data/widgets/common/ShapedPhoto.qml generated/picker/' "$package_root/debian/rules" \
  && grep -Fq 'data/widgets/common/TimerFace.qml data/widgets/common/SymbolIcon.qml data/widgets/common/ShapedPhoto.qml generated/explorer/' "$package_root/debian/rules" \
  && grep -Fq 'lapText: i18n("Lap %1", Plasmoid.configuration.laps + 1)' "$data_root/widgets/stopwatch/contents/ui/main.qml" \
  && grep -Fq '<entry name="startedAt" type="Double">' "$data_root/widgets/stopwatch/contents/config/main.xml" \
  && grep -Fq '<default>600,60,300</default>' "$data_root/widgets/timer/contents/config/main.xml" \
  && grep -Fq 'flags: Notification.Persistent | Notification.LoopSound' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'eventId: "timerFinished"' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'Sound=alarm-clock-elapsed' "$data_root/knotifications/kernora-clock.notifyrc" \
  && grep -Fxq 'data/knotifications/kernora-clock.notifyrc usr/share/knotifications6' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq ' qml6-module-org-kde-notifications,' "$package_root/debian/control" \
  && grep -Fq 'Plasmoid.configuration.presets = list.join(",");' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'state.state === "running" && state.endsAt <= time - 60000' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'mode === "columns" && bodyHeight >= 2 * 52 + gap' "$data_root/widgets/common/TimerFace.qml" \
  && grep -Fq 'Keys.onPressed: event => {' "$data_root/widgets/timer/contents/ui/TimerKeypad.qml" \
  || fail "the clock app lacks Google Clock's Stopwatch and Timer starter widgets"
grep -Fq 'eventId: "timerRunning"' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fxq '[Event/timerRunning]' "$data_root/knotifications/kernora-clock.notifyrc" \
  && grep -Fq '"x-kde-origin-name": category === "x-kernora.timer.expired" ? category : "x-kernora.timer"' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'post(note, anyRunning ? "x-kernora.timer.running" : "x-kernora.timer.paused", chronometer(seconds), text, actions, signature, runningKey);' "$data_root/widgets/timer/contents/ui/main.qml" \
  && grep -Fq 'msgstr "Завершено таймеров: %1"' "$data_root/shell/po/plasma_applet_org.kernora.widget.timer.ru.po" \
  && grep -Fq 'NotificationManager.Notifications.CategoryRole) || "").startsWith("x-kernora.timer.")' "$data_root/notifications/main.qml" \
  && grep -Fq 'blocks.sort((a, b) => (b.colorized ? 1 : 0) - (a.colorized ? 1 : 0)' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'readonly property real sectionGap: !leaving && !lastInList && position >= 0 && position === fullRep.fgsRows - 1 ? 16 : 0' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'readonly property bool headsUpLayout: handoff && !Globals.headsUp.handoffSettled && !(position === 0 && Globals.headsUp.handoffLanded)' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'readonly property string originText: timerState === "" && !android ? originName : ""' "$data_root/notifications/kernora/components/ModelInterface.qml" \
  || fail "timer notifications are not like Pixel Clock: running card, Time's up on top, ongoing"
grep -Fq 'groupLimit: 5' "$data_root/notifications/main.qml" \
  && grep -Fq 'block.children.slice(i === 0 ? 5 : 2)' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'function overflowAt(position) {' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'displayMarginEnd: Math.ceil(Math.max(0, -heightLag))' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'single: delegate.groupFolded' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'function grouped(m) {' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'readonly property Connections handoffWatcher: Connections {' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'if (card.groupFolded === true && cards.length > 0) {' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'if (main && hunId === null && (fullRep.shown || regroupAfterClose.running) && list.promotedId !== null) {' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'x: M3.classic && index === 0 && !topLine.header ? 4 : 3' "$data_root/notifications/kernora/components/TopLine.qml" \
  && grep -Fq 'x: bullet.visible ? bullet.x + bullet.implicitWidth + 4 : 0' "$data_root/notifications/kernora/components/TopLine.qml" \
  || fail "notification groups are not like Android 17: 5 lines on top, 2 below, one card, heads-up child kept apart while the shade is open"
grep -Fq 'const left = at > 0 && timerState === "" && notificationType !== NotificationManager.Notifications.JobType ? at + 30000 - Date.now() : 0;' "$data_root/notifications/kernora/components/ModelInterface.qml" \
  && grep -Fq 'visible: topLine.modelInterface.alertedRecently && topLine.modelInterface.showWhen' "$data_root/notifications/kernora/components/TopLine.qml" \
  && grep -Fq 'source: PixelGlyphs.alerted' "$data_root/notifications/kernora/components/TopLine.qml" \
  && grep -Fq 'readonly property string alerted: base + "ic_notifications_alerted.svg"' "$data_root/shell/m3/PixelGlyphs.qml" \
  && [ -s "$data_root/notification-glyphs/ic_notifications_alerted.svg" ] \
  && [ "$(grep -Fc 'alertTime: Globals.inhibited ? null : (model.updated || model.created)' "$data_root/notifications/kernora/FullRepresentation.qml")" -eq 2 ] \
  && grep -Fq 'alertTime: model.updated || model.created' "$data_root/notifications/kernora/global/Globals.qml" \
  || fail "notifications lack the Android 17 recently alerted bell after the time"

g="$data_root/notifications/kernora/global/Globals.qml"
grep -Fq 'property QtObject updateWatchModel: NotificationManager.Notifications {' "$g" \
  && grep -Fq 'function onDataChanged(topLeft, bottomRight) {' "$g" \
  && grep -Fq 'globals.watchRows(topLeft.row, bottomRight.row, true);' "$g" \
  && grep -Fq '|| !model.data(index, NotificationManager.Notifications.ExpiredRole)' "$g" \
  && grep -Fq '|| shadeOpen) {' "$g" \
  && grep -Fq 'Qt.callLater(realert);' "$g" \
  && grep -Fq 'model.setData(index, false, NotificationManager.Notifications.ExpiredRole);' "$g" \
  && grep -Fq 'onTimeChanged: globals.headsUp.update(entry)' "$g" \
  || fail "updated notifications do not heads up again like Android 17"
grep -Fq '"org.kernora.widget.photo#cookie9", "org.kernora.widget.photo#sunny",' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '"org.kernora.widget.photo#fill"] },' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '"org.kernora.widget.photo": "shape"' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq 'visible: root.fill' "$data_root/widgets/common/ShapedPhoto.qml" \
  && grep -Fq 'ShapedPhoto {' "$data_root/widgets/photo/contents/ui/main.qml" \
  && grep -Fq '"square", "pill", "fill"' "$data_root/widgets/photo/contents/ui/ConfigGeneral.qml" \
  && grep -Fq 'kernora-landscapes-snowy-peaks/contents/images/3840x2160.jpg' "$data_root/explorer/WidgetPreview.qml" \
  || fail "photo shapes are not offered in the widget picker like in Google Photos"
grep -Fq 'sourceComponent: Picker.AppWidgets {' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'appWidgets.active = true;' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'sheet.current = HomeGrid.entryOf(name, plasmoid.configuration);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'function entryOf(name, configuration)' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq 'overlay.openVariants();' "$data_root/editmode/ConfigOverlay.qml" \
  && grep -Fq 'overlay.closeVariants();' "$data_root/editmode/ConfigOverlay.qml" \
  && grep -Fq 'readonly property bool atTop: avoid.height > 0 && coverTop < coverBottom' "$data_root/folderview/picker/AppWidgets.qml" \
  && grep -Fq 'WidgetNames {' "$data_root/folderview/picker/WidgetPicker.qml" \
  && grep -Fq 'property bool current: false' "$data_root/folderview/picker/WidgetCell.qml" \
  || fail "a long press on a widget does not offer the other widgets of its app"
grep -Fq 'const insetX = cellWidth * 0.15;' "$data_root/folderview/IconPlacement.js" \
  && grep -Fq 'if (item.index < capacity && !blocked.has(item.index)) {' "$data_root/folderview/IconPlacement.js" \
  && grep -Fq 'const candidate = cover[i] * 1000' "$data_root/folderview/IconPlacement.js" \
  && grep -Fq 'no off-screen icons while room is left' "$project_root/tests/desktop-icon-layout/placement.cjs" \
  || fail "desktop shortcuts can be pushed below the screen, which makes the desktop scroll"
grep -Fq 'const origin = sorted ? current[source] : home[source];' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq 'positioner.move(moves.length > 0 ? moves : [first, first], save);' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq 'const save = commit && !sorted;' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq 'interval: 400' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq '|| directory.dragging || grid.cellWidth <= 0' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq 'grid.count <= positioner.rowCount()' "$data_root/folderview/KernoraIconLayout.qml" \
  && grep -Fq 'iconLayout.remember();' "$data_root/folderview/FolderView.qml" \
  || fail "desktop shortcuts move and the desktop scrolls after every reboot"
grep -Fq 'const outside = inside.x !== x || inside.y !== y;' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'const free = main.nearestFreeCell(layout, columns, rows, x, y);' "$data_root/folderview/FolderView.qml" \
  || fail "a widget past the edge of the screen stays there"
grep -Fq '!item.layout || item.layout.editMode) {' "$data_root/editmode/ConfigOverlay.qml" \
  || fail "the widgets sheet opens on hover in the Plasma edit mode"
grep -Fq 'main.insetCard(child);' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'card.anchors.margins = gap;' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'itemContainer ? Math.min(itemContainer.leftPadding, 8) : 0' "$data_root/editmode/ConfigOverlay.qml" \
  && grep -Fq 'function onHeightChanged(): void {' "$data_root/folderview/FolderView.qml" \
  || fail "Plasma widgets touch each other instead of keeping the grid gap"
grep -Fq 'property: "relayoutLock"' "$data_root/folderview/FolderView.qml" \
  && grep -Fq 'if (!main.homeView || !main.homeSteady || !layout' "$data_root/folderview/FolderView.qml" \
  || fail "widgets in the bottom row shrink while the panels load at login"
grep -Fq '"org.kernora.widget.weather#current",' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq '"org.kernora.widget.weather#forecast"' "$data_root/folderview/HomeGrid.js" \
  && grep -Fq 'readonly property real r: side * 0.4293' "$data_root/widgets/common/WeatherFace.qml" \
  && grep -Fq 'MaterialShapes.shapes.sunny.path' "$data_root/widgets/common/WeatherGlyph.qml" \
  && grep -Fq '&hourly=temperature_2m,weather_code,is_day&forecast_hours=8' "$data_root/widgets/common/WeatherModel.qml" \
  && grep -Fq 'data/widgets/common/WeatherFace.qml data/widgets/common/WeatherGlyph.qml data/widgets/common/StopwatchFace.qml' "$package_root/debian/rules" \
  && grep -Fq '<default>current</default>' "$data_root/widgets/weather/contents/config/main.xml" \
  || fail "the weather widgets are not Google's current weather and forecast widgets"
for widget_qml in "$data_root"/widgets/*/contents/ui/main.qml; do
  if grep -E '^        Layout\.preferred(Width|Height): ' "$widget_qml" | grep -vq 'root.inPanel ?'; then
    fail "$(basename "$(dirname "$(dirname "$(dirname "$widget_qml")")")") asks for a desktop size, so Plasma resizes it on login"
  fi
done
for widget in battery calendar clock cputemperature glance media note photo stopwatch timer weather worldclock; do
  grep -Fq 'LiftHandler {}' "$data_root/widgets/$widget/contents/ui/main.qml" || fail "the $widget widget has no long press"
done
grep -Fq 'taken.indexOf(shortcut) < 0' "$data_root/panel/layout.js" \
  && grep -Fq 'launcher.writeConfig("reclaimShortcuts", true)' "$data_root/panel/layout.js" \
  && grep -Fq 'launcher.reloadConfig()' "$data_root/panel/layout.js" \
  && grep -Fq 'entry name="reclaimShortcuts"' "$package_root/data/shell/launcher/contents/config/main.xml" \
  && grep -Fq '/usr/libexec/kernora-panel-shortcuts' "$package_root/data/shell/launcher/contents/ui/main.qml" \
  || fail "a new panel does not get its shortcuts back"
grep -Fq 'bell.globalShortcut = "Meta+N";' "$data_root/panel/statusbar/contents/layout.js" \
  && grep -Fq 'quick.globalShortcut = "Meta+Q";' "$data_root/panel/statusbar/contents/layout.js" \
  && grep -Fq '["org.kernora.quicksettings", false, bar ? "Meta+Q" : "Meta+A", bar ? "Meta+A" : "Meta+Q"]' "$data_root/panel/kernora-panel-shortcuts" \
  && grep -Fq 'wanted.push(["org.kde.plasma.notifications", false, "Meta+N", ""]);' "$data_root/panel/kernora-panel-shortcuts" \
  && grep -Fq '"org.kde.KGlobalAccel.setForeignShortcut", ACTIVITIES, "@ai []"' "$data_root/panel/kernora-panel-shortcuts" \
  && grep -Fxq 'manage activities=none,Meta+Q,Show Activity Switcher' "$data_root/skel-config/kglobalshortcutsrc" \
  || fail "the status bar has no Googlebook shortcuts"
grep -Fq 'readonly property bool bar: Plasmoid.location === PlasmaCore.Types.TopEdge' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'model: fullRep.bar && fullRep.shown ? silentModel : null' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'revealButtons: !fullRep.bar || cardHover.hovered' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'Layout.maximumHeight: bar ? Math.min(fittedHeight, 560)' "$data_root/notifications/kernora/FullRepresentation.qml" \
  && grep -Fq 'opacity: modelInterface.revealButtons ? 1 : 0' "$data_root/notifications/kernora/components/HeadingButtons.qml" \
  && grep -Fq 'id: silentModel' "$data_root/notifications/main.qml" \
  && grep -Fq 'closeClearable(silentModel);' "$data_root/notifications/main.qml" \
  && grep -Fq 'msgid "Silent"' "$package_root/data/shell/po/kernora-notifications.ru.po" \
  || fail "the status bar's notification panel does not look like Googlebook"
notif_root="$data_root/notifications/kernora"
grep -Fq 'DelegateCard {' "$notif_root/delegates/DelegatePopup.qml" \
  && grep -Fq 'headsUp: true' "$notif_root/delegates/DelegatePopup.qml" \
  && grep -Fq 'readonly property bool expandable: hasTitle || (hasText && (collapsedText.truncated || barRunning)) || (hasActions && !headsUp)' "$notif_root/delegates/DelegateCard.qml" \
  && grep -Fq 'readonly property real baseHeight: barRunning ? 37 : 40' "$notif_root/delegates/DelegateCard.qml" \
  && grep -Fq 'readonly property bool showNumber: number > 1' "$notif_root/components/ExpandButton.qml" \
  && grep -Fq 'number >= 100 ? "99+" : String(number)' "$notif_root/components/ExpandButton.qml" \
  && grep -Fq 'return i18nd("kernora-notifications", "now");' "$notif_root/components/TopLine.qml" \
  && grep -Fq 'text: "\u2022"' "$notif_root/components/TopLine.qml" \
  && grep -Fq 'for (let i = 0; i < actionNames.length && list.length < 3; ++i) {' "$notif_root/components/ActionContainer.qml" \
  && grep -Fq 'color: M3.primary' "$notif_root/components/ActionContainer.qml" \
  && grep -Fq 'Components.DismissButton {' "$notif_root/HeadsUpCard.qml" \
  && grep -Fq 'Components.DismissButton {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'number: delegate.groupCount' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'expanded: delegate.position === 0' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'NotificationManager.Notifications.IsInGroupRole' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'blocks.sort((a, b) => (b.colorized ? 1 : 0) - (a.colorized ? 1 : 0) || (b.promoted ? 1 : 0) - (a.promoted ? 1 : 0) || (b.critical ? 1 : 0) - (a.critical ? 1 : 0) || (b.people || 0) - (a.people || 0) || stable(a, b));' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'function blockKey(source, row): string {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'const held = fullRep.shown ? view.heldOrder : null;' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'block.children.sort(stable);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'view.heldOrder = fullRep.shown ? order : null;' "$notif_root/FullRepresentation.qml" \
  && [ "$(grep -Fc 'property var heldOrder: null' "$notif_root/FullRepresentation.qml")" -eq 2 ] \
  && grep -Fq 'fullRep.orderNewestFirst(shadeModel, historyModel);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'fullRep.orderNewestFirst(silentShade, silentModel);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'readonly property bool shadeOpen: plasmoidItem ? plasmoidItem.shadeShown : false
shadeOpen: globals.shadeOpen' "$notif_root/global/Globals.qml" \
  && grep -Fq 'shadeOpen: globals.shadeOpen' "$notif_root/global/Globals.qml" \
  && grep -Fq 'if (shadeOpen || isSnoozed(entry) || timerState === "running" || timerState === "paused") {' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'mi.dismissClicked();' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'msgstr "Настройки уведомлений"' "$package_root/data/shell/po/kernora-notifications.ru.po" \
  && grep -Fq 'Files: data/notifications/kernora/components/TopLine.qml' "$package_root/debian/copyright" \
  || fail "notifications do not look like Android 17"

android_notify="$package_root/data/android/kernora-android-notify"
grep -Fq 'onObjectAdded: (index, object) => object.start()' "$notif_root/global/Globals.qml" \
  && grep -Fq 'admitted(!data || data.peek === true);' "$notif_root/HeadsUpEntry.qml" \
  && grep -Fq 'member: "Rich",' "$notif_root/components/ModelInterface.qml" \
  && grep -Fq 'Qt.callLater(() => root.replying = false);' "$notif_root/components/ModelInterface.qml" \
  && grep -Fq 'group.showAvatar = root.groupConversation && !group.self;' "$notif_root/components/AndroidMessages.qml" \
  && grep -Fq 'readonly property bool facePile: pile.length === 2' "$notif_root/components/ConversationIcon.qml" \
  && grep -Fq 'readonly property color declineColor: M3.dark ? "#e66a5e" : "#d93025"' "$notif_root/components/ActionContainer.qml" \
  && grep -Fq 'Files: data/notifications/kernora/components/CallGlyph.qml' "$package_root/debian/copyright" \
  && grep -Fq 'entry.peek = entry.audible and importance >= IMPORTANCE_HIGH and not data.get("summary")' "$android_notify" \
  && grep -Fq 'dbus.Dictionary(hints, signature="sv"), dbus.Int32(-1)))' "$android_notify" \
  && grep -Fq 'follow_name_owner_changes=True' "$android_notify" \
  && grep -Fq 'json.put("resync", true);' "$package_root/data/android/notify/src/org/kernora/android/notify/HostLink.java" \
  && grep -Fq 'android.permission.ACCESS_SHORTCUTS' "$package_root/tools/gen-android-overlay" \
  && grep -Fq 'entry.origin = self.group_of(entry.key, data, importance)' "$android_notify" \
  && grep -Fq 'return "Aggregate_AlertingSection" if importance >= IMPORTANCE_DEFAULT else "Aggregate_SilentSection"' "$android_notify" \
  && grep -Fq '"launcherHidden": launcher_hidden(entry.data.get("pkg", "")),' "$android_notify" \
  && grep -Fq 'o.put("appIcon", appIcon(context, pkg, images));' "$package_root/data/android/notify/src/org/kernora/android/notify/Codec.java" \
  && grep -Fq 'PixelGlyphs.appIcon(modelInterface.notifyRcName) || modelInterface.androidAppIcon' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'notificationId: model.notificationId' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'modelInterface.androidCommand("importance", 0, "", chosenSilent ? 2 : 3);' "$notif_root/components/NotificationGuts.qml" \
  && grep -Fq 'modelInterface.androidCommand("settings", 0, "", 0);' "$notif_root/components/NotificationGuts.qml" \
  && grep -Fq 'modelInterface.androidCommand("app", 0, "", 0);' "$notif_root/BlockerDialog.qml" \
  && grep -Fq 'elif verb in ("importance", "conversation", "app", "settings"):' "$android_notify" \
  && grep -Fq 'android.permission.STATUS_BAR_SERVICE' "$package_root/tools/gen-android-overlay" \
  && grep -Fq 'modelInterface.androidCommand("conversation", 0, "", chosenMode);' "$notif_root/components/NotificationGuts.qml" \
  && grep -Fq 'border.color: "#f9ab00"' "$notif_root/components/ConversationIcon.qml" \
  && grep -Fq 'category = "x-kernora.android.priority"' "$android_notify" \
  && grep -Fq 'msgstr "Без звука и вибрации, но появляется в списке разговоров"' "$package_root/data/shell/po/kernora-notifications.ru.po" \
  && grep -Fq 'android("settings", "put", "global", "settings_support_large_screen", "false")' "$package_root/data/android/kernora-android-windows" \
  || fail "Android app notifications do not follow Android 17 alert and template rules"
grep -Fq 'Components.FooterButton {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'easing.bezierCurve: clearAllButton.shown ? [0.4, 0, 1, 1, 1, 1] : [0, 0, 0.8, 1, 1, 1]' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'onTapped: fullRep.openNotificationHistory()' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'path: fullRep.trophyPath' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'property color fill: M3.surfaceContainerHigh' "$notif_root/components/FooterButton.qml" \
  && grep -Fq 'msgstr "Вы прочитали все уведомления"' "$package_root/data/shell/po/kernora-notifications.ru.po" \
  && grep -Fq 'Files: data/notifications/kernora/components/AospGlyph.qml' "$package_root/debian/copyright" \
  || fail "the notification shade footer and empty state are not like Android 17"
grep -Fq 'LayerShell.Window.layer: LayerShell.Window.LayerOverlay' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'WindowInputMask {}' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'if (hun.handoffLanded) {' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'hun.settleLate = true;' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'if (settleLate) {' "$notif_root/HeadsUpWindow.qml" \
  && grep -Fq 'Globals.headsUp.shadeLocator = fullRep.locate;' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'readonly property bool headsUpLayout: handoff && !Globals.headsUp.handoffSettled' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'if (fullRep.opening) {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'model.expired = true;' "$notif_root/global/Globals.qml" \
  && grep -Fq 'easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]' "$notif_root/delegates/DelegateCard.qml" \
  && grep -Fq 'Files: data/notifications/kernora/HeadsUpCard.qml data/notifications/kernora/HeadsUpWindow.qml' "$package_root/debian/copyright" \
  && grep -Fq 'qml6-module-org-kde-layershell' "$package_root/debian/control" \
  && [ ! -e "$notif_root/NotificationPopup.qml" ] \
  || fail "heads-up notifications do not move into the shade like Android 17"
grep -Fq 'readonly property var translationMultipliers: [0.04, 0.12, 0.5, 0.12, 0.04]' "$notif_root/MagneticSwipe.qml" \
  && grep -Fq 'readonly property var roundnessMultipliers: [0.5, 0.7, 0.9, 1.0, 0.9, 0.7, 0.5]' "$notif_root/MagneticSwipe.qml" \
  && grep -Fq 'readonly property real detachThreshold: 72' "$notif_root/MagneticSwipe.qml" \
  && grep -Fq 'readonly property real attachThreshold: 56' "$notif_root/MagneticSwipe.qml" \
  && grep -Fq 'magnet: shadeMagnet' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'magnet: silentMagnet' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'findTargets: lead => fullRep.silentTargets(lead)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'grabPermissions: PointerHandler.CanTakeOverFromAnything' "$notif_root/DraggableDelegate.qml" \
  && grep -Fq 'Files: data/notifications/kernora/MagneticSwipe.qml data/notifications/kernora/DraggableDelegate.qml' "$package_root/debian/copyright" \
  || fail "notifications do not swipe away with magnetic neighbours like Android 17"
grep -Fq 'readonly property real stiffness: 380' "$notif_root/PhysicsMove.qml" \
  && grep -Fq 'property real damping: 0.68' "$notif_root/PhysicsMove.qml" \
  && grep -Fq 'function avoidOverlaps(): void {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'readonly property real heightLag: heightMove.value' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'id: disappearAnim' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'z: pinned ? 0.5 : leaving ? 0.25 : (model.isGroup ? (gutsShown ? 2 : 1.5) : groupChild && cardMorphing ? 1.2 : 1)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'c.growClip = rising && !c.leaving ? Math.max(0, Math.min(c.height, excess)) : 0;' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'x: bullet.parent.last && topLine.bulletStays ? -topLine.partsShiftX : 0' "$notif_root/components/TopLine.qml" \
  && grep -Fq 'height: leaving || hiddenHeader ? -list.spacing : (implicitHeight * fold * grow + gap + list.spacing) * Math.max(0, unfold) - list.spacing' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'yMove.shift(Math.max(0, oldY) - y);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'Files: data/notifications/kernora/PhysicsMove.qml' "$package_root/debian/copyright" \
  || fail "notifications do not move on Android 17 springs or leave the shade like Android 17"
grep -Fq 'role: "bodyMedium"' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'topPadding: list.count > 0 ? 19.5 : 0' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'onClicked: fullRep.clearAll(true)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'onClicked: fullRep.clearAll(false)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'step = Math.max(30, step - 5);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'x: delegate.clearProgress * (delegate.width + 4)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'visible: root.hasClearable' "$notif_root/../main.qml" \
  && grep -Fq 'msgstr "Отклонить все беззвучные уведомления"' "$package_root/data/shell/po/kernora-notifications.ru.po" \
  && grep -Fxq 'ShowInHistory=true' "$package_root/data/xdg-plasmanotifyrc/plasmanotifyrc" \
  && grep -Fxq 'data/xdg-plasmanotifyrc/plasmanotifyrc usr/share/kernora/xdg' "$package_root/debian/kernora-desktop.install" \
  || fail "the silent section and notification order are not like Android 17"
grep -Fq 'NotificationAppIcon { anchors.centerIn: parent }' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'Math.round(badge.width * 48 / 44)' "$notif_root/components/AppBadge.qml" \
  && grep -Fxq '        color: M3.primary' "$notif_root/components/AppBadge.qml" \
  && ! grep -Fq 'M3.error' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'color: M3.surfaceContainerHigh' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'desktopEntry: model.desktopEntry || ""' "$notif_root/global/Globals.qml" \
  && grep -Fq 'desktopEntry: silentCard.model.desktopEntry || ""' "$notif_root/FullRepresentation.qml" \
  || fail "notification icons are not like Android 17: app icons for apps, a primary circle for system services"
glyphs="$package_root/data/notification-glyphs"
for glyph in ic_power_saver.svg ic_usb_48dp.svg ic_sd_card_48dp.svg stat_notify_disk_full.png ic_system_update.svg \
  stat_notify_wifi_in_range.svg stat_sys_vpn_ic.svg stat_sys_data_bluetooth.png ic_lock_locked.svg ic_accessibility_24dp.svg \
  ic_print.svg stat_sys_warning.png stat_notify_error.png ic_info.svg ic_volume_media.svg stat_notify_chat.png \
  ic_settings_24dp.svg ic_notifications.svg ic_timer_white_24dp.png ic_alarm_white_24dp.png ic_stopwatch_white_24dp.png; do
  [ -s "$glyphs/$glyph" ] && grep -Fq "$glyph" "$package_root/data/shell/m3/PixelGlyphs.qml" \
    || fail "the Pixel notification glyph $glyph is missing"
done
grep -Fxq 'singleton PixelGlyphs PixelGlyphs.qml' "$package_root/data/shell/m3/qmldir" \
  && grep -Fq 'readonly property string base: "file:///usr/share/kernora/notification-glyphs/"' "$package_root/data/shell/m3/PixelGlyphs.qml" \
  && grep -Fxq 'data/notification-glyphs/* usr/share/kernora/notification-glyphs' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'Files: data/notification-glyphs/*' "$package_root/debian/copyright" \
  && grep -Fq '"powerdevil": "ic_power_saver.svg"' "$package_root/data/shell/m3/PixelGlyphs.qml" \
  && grep -Fq '"kernora-updates": "ic_system_update.svg"' "$package_root/data/shell/m3/PixelGlyphs.qml" \
  && grep -Fq 'readonly property var system: ["kernora-updates", "kernora-devices", "kernora-clock"]' "$package_root/data/shell/m3/PixelGlyphs.qml" \
  && grep -Fq 'source: badge.pixelGlyph || badge.iconName || badge.modelInterface.applicationIconSource || PixelGlyphs.bell' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'icon.visible = Qt.binding(() => !badge.system);' "$notif_root/components/AppBadge.qml" \
  && grep -Fq 'notifyRcName: model.notifyRcName || "",' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'const pixel = entry.length === 0 || PixelGlyphs.isSystem(service) ? PixelGlyphs.find(iconName, service, appIcon) : "";' "$package_root/data/shell/datetime/contents/ui/NotificationIcons.qml" \
  && grep -Fq 'source: art.pixel ? slot.icon : PixelGlyphs.bell' "$package_root/data/shell/datetime/contents/ui/NotificationIcons.qml" \
  && ! grep -Fq '"notification-inactive" : slot.icon' "$package_root/data/shell/datetime/contents/ui/NotificationIcons.qml" \
  && ! grep -Fq 'M3.error' "$notif_root/components/ConversationIcon.qml" \
  || fail "system notification icons are not the ones Pixel shows"
grep -Fq 'ctx.arc(cx, cy, r, start, start + span, false);' "$notif_root/CompactRepresentation.qml" \
  && grep -Fq 'readonly property color arcColor: root.shadeOpening ? compactRoot.ink : M3.primary' "$notif_root/CompactRepresentation.qml" \
  && grep -Fq 'anchors.fill: container' "$notif_root/CompactRepresentation.qml" \
  && ! grep -Fq 'PathAngleArc' "$notif_root/CompactRepresentation.qml" \
  && grep -Fq 'ctx.translate(width / 2 - root.bodyWidth * s / 2, height / 2 - root.iconHeight / 2);' "$notif_root/NotificationBell.qml" \
  || fail "the job progress ring around the bell is not round or not centred"
grep -Fq 'role: Monitor.MediaRole.Camera' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'filters: [{ role: "VirtualStream", value: false }]' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'source: "kernora-bar-mic"' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'source: "kernora-bar-camera"' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq '("mic", True, "status", ["kernora-bar-mic"])' "$package_root/tools/symbols_map.py" \
  && grep -Fq '("videocam", True, "status", ["kernora-bar-camera"])' "$package_root/tools/symbols_map.py" \
  || fail "the status bar does not show when the camera or microphone is in use"
timeout 60 python3 -I - "$data_root/panel/kernora-panel-shortcuts" <<'EOF' \
  || fail "the panel shortcut helper removes the wrong entries"
import importlib.machinery
import importlib.util
import sys

loader = importlib.machinery.SourceFileLoader("shortcuts", sys.argv[1])
shortcuts = importlib.util.module_from_spec(importlib.util.spec_from_loader("shortcuts", loader))
loader.exec_module(shortcuts)
config = """[kwin]
activate widget 9=Alt+Space,none,Not Plasma

[plasmashell]
activate widget 3=Alt+Space,none,Activate Applications Widget
activate widget 19=Meta+A,none,Activate Quick Settings Widget
activate widget 20=,none,Activate Clipboard Widget
activate widget 21=Meta+Shift+Y,none,Activate Something Of The User
activate widget 64=Meta+V,none,Activate Clipboard Widget
show-on-mouse-pos=none,Meta+V,Show Clipboard Items at Mouse Position

[other]
activate widget 7=Meta+A,none,Not Plasma
"""
ok = shortcuts.stale(config, {"19", "20", "21"}) == ["activate widget 3", "activate widget 64"]
ok = ok and shortcuts.stale(config, {"3", "19", "64"}) == []
ok = ok and shortcuts.stale("[kwin]\n", set()) == []
sys.exit(0 if ok else 1)
EOF
grep -Fq '"ro.product.waydroid.model": model' "$android/kernora-android-device" \
  && grep -Fq '"persist.waydroid.fake_wifi": "*"' "$android/kernora-android-device" \
  && grep -Fq 'Kernora Laptop' "$android/kernora-android" \
  || fail "Android does not call this computer a Kernora laptop or PC"
grep -Fq 'APT::Status-Fd=3' "$android/kernora-android" \
  && grep -Fq 'finish ready' "$android/kernora-android" \
  && grep -Fq 'PathChanged=/var/lib/kernora/android/done' "$android/kernora-android-done.path" \
  && grep -Fq 'ExecStart=/usr/libexec/kernora-android-session --done' "$android/kernora-android-done.service" \
  && grep -Fq 'default.target.wants/kernora-android-done.path' "$package_root/debian/kernora-desktop.links" \
  && grep -Fq 'if len(sys.argv) > 1 and sys.argv[1] == "--google":' "$android/kernora-android-session" \
  && grep -Fq '"sys.user.0.ce_available"' "$android/kernora-android-session" \
  && grep -Fq '"systemd-run", "--user"' "$android/kernora-android-session" \
  && grep -Fq "s/^ *Accounts: " "$android/kernora-android-sync" \
  || fail "setting up Android apps does not show its whole progress or tell when it is done"
grep -Fq 'kernora-appsplash' "$android/waydroid" \
  && ! grep -Fq 'Starting Android' "$android/kernora-android-session" \
  || fail "opening an Android app still talks about starting Android"
grep -Fq 'if setting("kernorarc", "Android", "googleRegistered", "") == found:' "$android/kernora-android-session" \
  && grep -Fq 'ASKED = pathlib.Path.home() / ".cache/kernora/android-google-asked"' "$android/kernora-android-session" \
  && grep -Fq 'if not found or WARMING.exists():' "$android/kernora-android-session" \
  && grep -Fq 'wait_for_click(notify("register", 0, clickable=True), ["kernora-settings", "android"])' "$android/kernora-android-session" \
  && grep -Fq 'if session_running() and registered_later(session_started()):' "$android/kernora-android-session" \
  && grep -Fq 'Осталось зарегистрировать компьютер в Google и войти в Google Play.' "$android/kernora-android-session" \
  || fail "Android apps do not ask to register the computer with Google or restart after it"
grep -Fq 'environment = [f"--setenv=XDG_ACTIVATION_TOKEN={token}"] if token else []' "$android/kernora-android-session" \
  && grep -Fq 'found = re.search(rf"ActivationToken \(uint32 {notification}, '"'"'([^'"'"']*)'"'"'\)", line)' "$android/kernora-android-session" \
  || fail "clicking an Android apps notification does not bring the opened window to the front"
for component in android com.android.permissioncontroller com.android.packageinstaller com.google.android.gms; do
  grep -Fxq 'Icon=org.kernora.android' "$android/applications/waydroid.$component.desktop" \
    || fail "Android's $component windows have no Kernora icon"
done
! grep -rh --include='*.desktop' '^Name' "$android" | grep -qi waydroid \
  || fail "a desktop entry shows the Waydroid name"
overlay=$(mktemp -d)
python3 "$package_root/tools/gen-android-overlay" "$overlay/KernoraCaption.apk" >/dev/null || fail "gen-android-overlay fails"
python3 - "$overlay/KernoraCaption.apk" <<'PY' || fail "the caption overlay is incomplete"
import sys, zipfile
names = set(zipfile.ZipFile(sys.argv[1]).namelist())
wanted = {"AndroidManifest.xml", "resources.arsc", "META-INF/CERT.RSA", "META-INF/CERT.SF", "META-INF/MANIFEST.MF",
          "res/drawable/decor_caption_title_focused.xml", "res/drawable/kernora_button_close.xml"}
sys.exit(0 if wanted <= names else 1)
PY
(cd "$overlay" && unzip -q KernoraCaption.apk 'META-INF/*' && openssl smime -verify -inform DER -in META-INF/CERT.RSA -content META-INF/CERT.SF -binary -noverify -out /dev/null 2>/dev/null) \
  || fail "the caption overlay signature does not verify"
cmp -s <(python3 "$package_root/tools/gen-android-overlay" "$overlay/again.apk" >/dev/null && cat "$overlay/again.apk") "$overlay/KernoraCaption.apk" \
  || fail "the caption overlay is not reproducible"
rm -rf "$overlay"
for script in preinst postrm; do
  grep -Fq '/usr/share/applications/waydroid.market.desktop \' "$package_root/debian/kernora-desktop.$script" \
    && grep -Fq '/usr/lib/waydroid/tools/services/notification_manager.py; do' "$package_root/debian/kernora-desktop.$script" \
    && grep -Fq -- '--divert "$file.waydroid" "$file"' "$package_root/debian/kernora-desktop.$script" \
    || fail "$script does not divert Waydroid's command and entries"
done
grep -Fxq 'application/vnd.android.package-archive=org.kernora.apkinstaller.desktop;' "$package_root/data/xdg-mimeapps/mimeapps.list" \
  || fail "APK files do not open in the installer"
grep -Fxq '  - shellprocess@drivers' "$package_root/data/calamares/settings.conf" \
  && grep -Fq 'kernora-drivers install --target' "$package_root/data/calamares/modules/shellprocess-drivers.conf" \
  || fail "the installer does not install graphics drivers"
grep -Fxq 'ColorScheme=KernoraDark' "$defaults" \
  || fail "look-and-feel does not select the Kernora colour scheme"
grep -Fxq 'name=kernora' "$defaults" \
  || fail "look-and-feel does not select the Kernora Plasma theme"

tools_root="$package_root/tools"
python3 "$project_root/tests/test-panel-transparency.py" || fail "panel transparency variants are inconsistent"
for tool in gen-color-schemes gen-icon-theme gen-kdeglobals gen-plasma-theme \
  gen-qml-tokens gen-translations fetch-symbols gen-wallpaper-assets \
  gen-kvantum-theme gen-aurorae-theme gen-avatar gen-avatars gen-terminal-theme gen-greeter-palette \
  gen-keyboard-maps gen-qm gen-installer-icons gen-installer-style gen-browser-theme gen-gtk-theme gen-sound-theme gen-plymouth-theme gen-grub-theme gen-emoji-data; do
  [[ -x "$tools_root/$tool" ]] || fail "design-system tool missing: $tool"
done
grep -Fxq 'pref("extensions.activeThemeID", "theme@kernora.os");' "$package_root/data/librewolf/kernora.js" \
  || fail "LibreWolf does not default to the Kernora theme"
grep -Fxq 'pref("widget.use-xdg-desktop-portal.file-picker", 1);' "$package_root/data/librewolf/kernora.js" \
  || fail "LibreWolf does not pick files in the Kernora chooser"
mimeapps="$package_root/data/xdg-mimeapps/mimeapps.list"
for default in 'x-scheme-handler/https=librewolf.desktop;' 'text/html=librewolf.desktop;' \
  'image/png=org.kernora.photos.desktop;' 'application/json=org.kernora.editor.desktop;'; do
  grep -Fxq "$default" "$mimeapps" || fail "mimeapps.list lacks $default"
done
grep -Fxq "gtk-theme='Kernora'" "$package_root/data/gtk/90_kernora.gschema.override" \
  || fail "GTK applications do not default to the Kernora theme"
for version in 3.0 4.0; do
  grep -Fxq 'gtk-theme-name=Kernora' "$package_root/data/skel-config/gtk-$version/settings.ini" \
    || fail "new accounts do not start with the Kernora GTK $version theme"
done
sh -n "$package_root/data/kconf_update/kernora-gtk-theme.sh" || fail "the GTK theme migration does not parse"
gtk_themes=$(mktemp -d)
for generation in md1 md2 md3; do
  KERNORA_GENERATION=$generation python3 "$tools_root/gen-gtk-theme" "$gtk_themes" >/dev/null \
    || fail "gen-gtk-theme fails for $generation"
done
for theme in Kernora KernoraMD1 KernoraMD2; do
  for file in gtk-3.0/gtk.css gtk-3.0/gtk-dark.css gtk-4.0/gtk.css gtk-4.0/gtk-dark.css; do
    grep -q '@import url("../../Breeze/' "$gtk_themes/$theme/$file" || fail "$theme/$file does not build on Breeze"
  done
done
rm -rf "$gtk_themes"
grep -Fxq 'pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);' "$package_root/data/librewolf/kernora.js" \
  || fail "LibreWolf does not load the Kernora dialog style"
link_script="$package_root/data/kconf_update/kernora-librewolf-chrome.sh"
sh -n "$link_script" || fail "the LibreWolf dialog style script does not parse"
browser=$(mktemp -d)
python3 "$tools_root/gen-browser-theme" "$browser/theme.xpi" "$browser/userChrome.css" >/dev/null \
  || fail "gen-browser-theme fails"
grep -Fq 'button[dlgtype][default] {' "$browser/userChrome.css" \
  || fail "the LibreWolf dialog style does not fill the default button"
sed "s|^sheet=.*|sheet=$browser/userChrome.css|" "$link_script" > "$browser/link.sh"
HOME="$browser/new" XDG_CONFIG_HOME="$browser/new/.config" sh "$browser/link.sh"
new_root="$browser/new/.config/librewolf/librewolf"
[[ "$(readlink "$new_root/kernora.default-default/chrome/userChrome.css")" == "$browser/userChrome.css" ]] \
  || fail "a new account's LibreWolf profile does not get the Kernora dialog style"
grep -Fxq '[Install6C4726F70D182CF7]' "$new_root/profiles.ini" \
  && grep -Fxq 'Default=kernora.default-default' "$new_root/installs.ini" \
  || fail "LibreWolf would not use the prepared profile"
own_root="$browser/own/.config/librewolf/librewolf"
mkdir -p "$own_root/mine.default/chrome" "$own_root/plain.default"
printf '[Profile0]\nIsRelative=1\nPath=mine.default\n\n[Profile1]\nIsRelative=1\nPath=plain.default\n' > "$own_root/profiles.ini"
printf 'own\n' > "$own_root/mine.default/chrome/userChrome.css"
HOME="$browser/own" XDG_CONFIG_HOME="$browser/own/.config" sh "$browser/link.sh"
[[ "$(<"$own_root/mine.default/chrome/userChrome.css")" == own ]] \
  || fail "the Kernora dialog style replaced a user's own userChrome.css"
[[ "$(readlink "$own_root/plain.default/chrome/userChrome.css")" == "$browser/userChrome.css" ]] \
  || fail "an existing LibreWolf profile does not get the Kernora dialog style"
[[ ! -e "$own_root/kernora.default-default" ]] || fail "a profile was added next to existing ones"
rm -rf "$browser"
grep -Fxq "theme-name='kernora'" "$package_root/data/gtk/90_kernora.gschema.override" \
  || fail "GTK applications do not default to the Kernora sounds"
grep -Fxq 'gtk-sound-theme-name=kernora' "$package_root/data/skel-config/gtk-3.0/settings.ini" \
  || fail "new accounts do not start with the Kernora sounds"
sh -n "$package_root/data/kconf_update/kernora-sound-theme.sh" || fail "the sound theme migration does not parse"
sh -n "$package_root/data/kconf_update/kernora-terminal-entry.sh" || fail "the terminal entry migration does not parse"
sh -n "$package_root/data/kconf_update/kernora-add-widgets-menu.sh" || fail "the widgets menu migration does not parse"
menu_home=$(mktemp -d)
XDG_CONFIG_HOME="$menu_home" sh "$package_root/data/kconf_update/kernora-add-widgets-menu.sh"
XDG_CONFIG_HOME="$menu_home" sh "$package_root/data/kconf_update/kernora-add-widgets-menu.sh"
[[ "$(grep -c "add widgets=true" "$menu_home/plasma-org.kde.plasma.desktop-appletsrc")" == 1 ]] \
  || fail "the desktop menu does not offer Add Widgets exactly once"
rm -rf "$menu_home"
sh -n "$package_root/data/crash/kernora-panic-report" || fail "the panic report does not parse"
for widget in clock worldclock stopwatch timer glance weather battery cputemperature calendar media photo note; do
  python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$package_root/data/widgets/$widget/metadata.json" \
    || fail "the $widget widget metadata is not JSON"
  xmllint --noout "$package_root/data/widgets/$widget/contents/config/main.xml" \
    || fail "the $widget widget configuration is not XML"
  grep -q "^WIDGETS = .*\b$widget\b" "$package_root/debian/rules" || fail "the $widget widget is not built"
  widget_qml="$package_root/data/widgets/$widget/contents/ui/main.qml"
  grep -Fq 'preferredRepresentation: inPanel ? null : fullRepresentation' "$widget_qml" \
    && grep -Fq 'Layout.maximumWidth: root.inPanel ? Layout.preferredWidth : Infinity' "$widget_qml" \
    && grep -Fq 'Layout.maximumHeight: root.inPanel ? Layout.preferredHeight : Infinity' "$widget_qml" \
    || fail "the $widget widget does not become an icon on a panel"
done
grep -Fq 'shown: !otherCard.pluginName.startsWith(main.forPanel ? main.kernoraPrefix : "org.kernora.")' \
    "$package_root/data/explorer/WidgetExplorer.qml" \
  || fail "the panel widget list offers Kernora desktop widgets"
for po in "$package_root"/data/shell/po/plasma_applet_org.kernora.widget.*.ru.po; do
  msgfmt -c -o /dev/null "$po" 2>/dev/null || fail "$(basename "$po") does not compile"
done
grep -Fq 'api.open-meteo.com/v1/forecast' "$package_root/data/widgets/common/WeatherModel.qml" \
  || fail "the weather widgets do not use Open-Meteo"
grep -Fxq 'kernel.panic = 10' "$package_root/data/crash/90-kernora-panic.conf" \
  || fail "a kernel panic would not restart the computer"
python3 "$tools_root/check-contrast" >/dev/null || fail "a colour theme draws text or icons that blend into their background"
grep -Fxq '  - shellprocess@upgrade' "$package_root/data/calamares/settings.conf" \
  || fail "the installer does not bring the new system up to date"
grep -Fq 'full-upgrade' "$package_root/data/calamares/modules/shellprocess-upgrade.conf" \
  || fail "the installer's update step does not upgrade"
sounds=$(mktemp -d)
python3 "$tools_root/gen-sound-theme" "$sounds" desktop-login,bell >/dev/null || fail "gen-sound-theme fails"
grep -Fxq 'Inherits=freedesktop' "$sounds/kernora/index.theme" || fail "the sound theme does not fall back to freedesktop"
[[ "$(head -c 4 "$sounds/kernora/stereo/desktop-login.wav")" == RIFF ]] || fail "the login sound is not a WAV file"
[[ "$(readlink "$sounds/kernora/stereo/bell-window-system.wav")" == bell.wav ]] || fail "the window bell does not use the bell sound"
rm -rf "$sounds"
avatars=$(mktemp -d)
python3 "$tools_root/gen-avatars" "$avatars" >/dev/null || fail "gen-avatars fails"
[[ "$(find "$avatars" -name '*.svg' | wc -l)" -eq 14 ]] || fail "the profile pictures are not fourteen plus the Kernora mark"
grep -l '<path ' "$avatars"/*.svg | wc -l | grep -qx 14 || fail "a profile picture has no waves"
rm -rf "$avatars"
if grep -rIl 'firefox-esr' "$package_root/data" >/dev/null; then
  fail "the desktop still refers to Firefox: $(grep -rIl 'firefox-esr' "$package_root/data" | head -1)"
fi
PYTHONDONTWRITEBYTECODE=1 python3 - "$tools_root" <<'PY' || fail "the Material generations are incomplete"
import sys
sys.path.insert(0, sys.argv[1])
import kernora_design as design
roles = set(design.palette("md3", True))
for generation in design.GENERATIONS:
    for dark in (True, False):
        assert set(design.palette(generation, dark)) == roles, (generation, dark)
for kind, values in design.CORNERS.items():
    assert len(values) == len(design.GENERATIONS), kind
for kind, values in design.ELEVATION_LEVEL.items():
    assert len(values) == len(design.GENERATIONS), kind
PY
icons=$(mktemp -d)
python3 "$tools_root/gen-icon-theme" "$package_root/data/symbols" "$icons/Kernora" >/dev/null \
  || fail "gen-icon-theme fails"
grep -Fxq 'Inherits=breeze-dark,breeze,hicolor' "$icons/Kernora/index.theme" \
  || fail "icon theme does not inherit Breeze and would lose every other icon"
KERNORA_COLOUR=blue python3 "$tools_root/gen-icon-theme" "$package_root/data/symbols" "$icons/Kernora-blue" >/dev/null \
  || fail "gen-icon-theme fails for a colour"
grep -Fxq 'Inherits=Kernora,breeze-dark,breeze,hicolor' "$icons/Kernora-blue/index.theme" \
  || fail "a colour's icons do not fall back to Kernora's"
[[ "$(find "$icons/Kernora-blue/scalable" -name '*.svg' -type f | wc -l)" -eq 23 ]] \
  || fail "a colour's icon theme should hold only the twenty-three app icons"
for icon in actions/kernora-quickshare status/kernora-tile-quickshare-on apps/org.kernora.quickshare \
  mimetypes/application-octet-stream mimetypes/text-rust mimetypes/message-rfc822 emblems/emblem-warning \
  emblems/emblem-ok actions/kernora-shapes actions/measure actions/system-shutdown-update categories/contrast; do
  [[ -e "$icons/Kernora/scalable/$icon.svg" ]] || fail "the icon theme has no $icon"
done
find "$icons/Kernora-blue" -name 'preferences-system*' | grep -q . \
  && fail "a colour's icons would shadow preferences-system-* through KDE's generic fallback"
python3 - "$package_root/data/explorer" "$icons/Kernora" <<'PY' || fail "the widget picker uses an icon or a preview Kernora does not have"
import pathlib, re, sys
explorer, theme = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
table = (explorer / "widgets.js").read_text()
preview = (explorer / "OtherPreview.qml").read_text()
names = set(re.findall(r'(?:icon|badge|glyph|trailing): "([^"]+)"', table))
for group in re.findall(r'buttons: \[([^\]]*)\]', table):
    names.update(re.findall(r'"([^"]+)"', group))
names.update(re.findall(r'(?:source|icon): "([^"]+)"', preview))
for group in re.findall(r'model: \[([^\]]*)\]', preview, re.S):
    names.update(re.findall(r'"([a-z][a-z0-9.-]*)"', group))
names -= {"primary", "secondary", "tertiary"}
have = {path.stem for path in theme.glob("scalable/*/*.svg")} | {"start-here-kde-symbolic"}
missing = sorted(names - have)
assert not missing, missing
cases = set(re.findall(r'case "([a-z]+)":', preview)) | {"glyph", "button"}
kinds = set(re.findall(r'(?:preview|content): "([a-z]+)"', table))
assert kinds <= cases, sorted(kinds - cases)
PY
rm -rf "$icons"
grep -Fq 'LookAndFeelPackage=org.kernora.desktop' "$tools_root/gen-kdeglobals" \
  || fail "Kernora look-and-feel is not the system default"
PYTHONDONTWRITEBYTECODE=1 python3 "$tools_root/fetch-symbols" --check >/dev/null \
  || fail "vendored Material Symbols do not match data/symbols.lock"
PYTHONDONTWRITEBYTECODE=1 python3 - "$package_root" <<'PY' || fail "data/platform-symbols and the PLATFORM list do not match"
import pathlib
import sys
root = pathlib.Path(sys.argv[1])
sys.path.insert(0, str(root / "tools"))
import symbols_map
drawn = {path.stem for path in (root / "data/platform-symbols").glob("*.svg")}
assert drawn == {name for name, _context, _names in symbols_map.PLATFORM}, drawn
qml = "".join(path.read_text() for path in (root / "data/shell/shade").rglob("*.qml"))
known = {icon for _name, _context, icons in symbols_map.PLATFORM for icon in icons}
import re
used = set(re.findall(r'"(kernora-platform-[a-z-]+)"', qml))
assert used <= known, used - known
PY
[[ -s "$data_root/symbols/LICENSE" ]] || fail "Material Symbols licence is missing"
[[ -x "$tools_root/draw-symbols" ]] || fail "draw-symbols is missing"
grep -Eq '^[0-9a-f]{64}  kernora_quick_share_(fill1_)?24px.svg$' "$data_root/symbols.lock" \
  || fail "the Quick Share symbol is not in data/symbols.lock"
grep -Fxq 'MShape MShape.qml' "$data_root/shell/m3/qmldir" || fail "m3 has no MShape"

shell_root="$data_root/shell"
for applet in launcher:org.kernora.launcher shade:org.kernora.quicksettings clipboard:org.kernora.clipboard; do
  directory=${applet%%:*}
  id=${applet#*:}
  grep -Fq "\"Id\": \"$id\"" "$shell_root/$directory/metadata.json" \
    || fail "applet $directory does not declare the id $id"
  [[ -s "$shell_root/$directory/contents/ui/main.qml" ]] \
    || fail "applet $directory has no main.qml"
  grep -Fq "\"$id\"" "$data_root/panel/layout.js" \
    || fail "default layout does not place $id"
  [[ -s "$shell_root/po/plasma_applet_$id.ru.po" ]] \
    || fail "applet $id has no Russian catalog"
done
while read -r first second third; do
  file=$second
  [[ "$first" == "singleton" ]] && file=$third
  [[ "$file" == "M3.qml" || -s "$shell_root/m3/$file" ]] \
    || fail "qmldir names a missing component: $file"
done < "$shell_root/m3/qmldir"
if grep -rEn 'M3\.on[A-Z]' "$shell_root" "$data_root/style" >/dev/null; then
  fail "QML uses an M3.on* role; use the *Content spelling"
fi

wallpaper_plugin="$data_root/wallpaper/org.kernora.shapes"
grep -Fq '"Id": "org.kernora.shapes"' "$wallpaper_plugin/metadata.json" \
  || fail "live wallpaper does not declare its id"
for file in main.qml Scene.qml choreography.js config.qml; do
  [[ -s "$wallpaper_plugin/contents/ui/$file" ]] \
    || fail "live wallpaper is missing $file"
done
grep -Fq '"org.kernora.shapes"' \
  "$data_root/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  || fail "default layout does not select the live wallpaper"

style="$data_root/style/org.kernora.desktop"
grep -Fxq 'module org.kernora.desktop' "$style/qmldir" \
  || fail "Qt Quick style module is misnamed"
grep -Fxq 'import org.kde.desktop auto' "$style/qmldir" \
  || fail "Qt Quick style has no fallback to the desktop style"
while read -r type _version file; do
  [[ "$type" == module || "$type" == import ]] && continue
  [[ -s "$style/$file" ]] || fail "Qt Quick style names a missing control: $file"
done < "$style/qmldir"
grep -Fxq 'export QT_QUICK_CONTROLS_STYLE=org.kernora.desktop' \
  "$data_root/plasma-env/kernora-qtquick-style.sh" \
  || fail "the session does not select the Kernora Qt Quick style"
grep -Fq 'org.kernora.desktop.so' "$package_root/debian/kernora-desktop.links" \
  || fail "Kirigami has no platform plugin under the Kernora style name"

grep -Fxq 'widgetStyle=kvantum-dark' "$defaults" \
  || fail "look-and-feel does not select the Kvantum widget style"
grep -Fxq 'theme=__aurorae__svg__kernora' "$defaults" \
  || fail "look-and-feel does not select the Kernora window decoration"
grep -Fxq 'library=org.kernora.decoration' "$defaults" \
  && grep -Fxq 'library=org.kernora.decoration' "$data_root/xdg-kwinrc/kwinrc" \
  && grep -Fq 'kwin-decoration-kernora (>= 1.0.1)' "$package_root/debian/control" \
  || fail "windows do not default to the Android app header"
grep -Fq 'data/kconf_update/kernora-window-header.sh usr/share/kconf_update' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'data/kconf_update/kernora-window-header.upd usr/share/kconf_update' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'md1|md2) library=org.kde.kwin.aurorae' "$package_root/data/kconf_update/kernora-window-header.sh" \
  && grep -Fq 'org.kernora.decoration.so' "$package_root/data/kconf_update/kernora-window-header.sh" \
  || fail "updated systems do not move to the Android app header"
grep -Fq 'header = "surfaceContainerHigh" if dark else "secondaryContainer"' "$tools_root/kde_colors.py" \
  && grep -Fq 'header_inactive = "surfaceDim" if dark else "surfaceContainerLow"' "$tools_root/kde_colors.py" \
  || fail "the window header does not use the Android header colours"
grep -Fxq 'theme=Kernora' "$data_root/kvantum/kvantum.kvconfig" \
  || fail "Kvantum does not default to the Kernora theme"
grep -Fq '"widgetStyle=kvantum-dark"' "$tools_root/gen-kdeglobals" \
  || fail "system defaults do not select the Kvantum widget style"
if grep -Fq '"AccentColor"' "$tools_root/kde_colors.py"; then
  fail "colour schemes carry an accent colour"
fi
splash="$data_root/look-and-feel/org.kernora.desktop/contents/splash/Splash.qml"
[[ -s "$splash" ]] || fail "session splash is missing"
if grep '^import' "$splash" | grep -Evq '^import (QtCore|QtQuick|QtQuick\.Effects|QtQuick\.Window|org\.kernora\.m3)$'; then
  fail "splash imports something unexpected"
fi
grep -Fq 'source: "file:///var/lib/kernora/greeter/wallpaper.qml"' "$splash" \
  && grep -Fq 'return (offset + Date.now() / 1000 / loop) % 1;' "$splash" \
  && ! grep -Fq 'MCircularProgress' "$splash" && ! grep -Fq 'kernora.png' "$splash" \
  || fail "the session splash is a loading screen instead of the wallpaper"
grep -Fq 'blurMax: Math.round(34 * M3.scale)' "$splash" \
  && grep -Fq 'MLoadingIndicator {' "$splash" \
  && grep -Fq 'PauseAnimation { duration: root.wait }' "$splash" \
  && grep -Fq 'root.wait = Math.max(0, Math.min(2000, 2000 - (Date.now() - opened)));' "$splash" \
  && grep -Fq 'location: StandardPaths.writableLocation(StandardPaths.RuntimeLocation) + "/kernora-login"' "$splash" \
  && grep -Fq 'Timestamp 2>/dev/null)' "$package_root/data/plasma-env/kernora-login-time.sh" \
  && grep -Fq "printf '[Login]\\nopened=%s\\n'" "$package_root/data/plasma-env/kernora-login-time.sh" \
  && grep -Fxq 'data/plasma-env/kernora-login-time.sh etc/xdg/plasma-workspace/env' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'easing.bezierCurve: [0.4, 0.0, 0.2, 1.0, 1.0, 1.0]' "$splash" \
  && grep -Fq 'blur: root.blur' "$data_root/sddm-theme/kernora/Main.qml" \
  || fail "signing in does not wait on the blurred wallpaper with the Pixel loading indicator"
grep -Fq 'const file = "/var/lib/kernora/greeter-cover/" + Screen.virtualX + "_" + Screen.virtualY + ".bmp";' "$data_root/sddm-theme/kernora/Main.qml" \
  && grep -Fq 'const grabbed = wallpapers.grabToImage(result => {' "$data_root/sddm-theme/kernora/Main.qml" \
  && grep -Fq '}, Qt.size(Math.ceil(width / 4), Math.ceil(height / 4)));' "$data_root/sddm-theme/kernora/Main.qml" \
  && grep -Fxq 'D /var/lib/kernora/greeter-cover 0755 sddm sddm -' "$package_root/debian/kernora-desktop.tmpfiles" \
  || fail "the login screen does not leave its last frame for the session to start from"
grep -Fxq 'Current=kernora' "$data_root/sddm.conf.d/kernora-theme.conf" \
  || fail "greeter does not use the Kernora login screen"
grep -Fxq 'InputMethod=' "$data_root/sddm.conf.d/kernora-theme.conf" \
  || fail "the login screen would show the virtual keyboard"
[[ -s "$data_root/sddm-theme/kernora/Main.qml" ]] || fail "the Kernora login screen is missing"

settings="$data_root/calamares/settings.conf"
[[ -s "$settings" ]] || fail "installer settings are missing"
grep -Fxq 'branding: kernora' "$settings" \
  || fail "installer does not use the Kernora branding"
for module in partition mount unpackfs users removeuser bootloader umount; do
  grep -Fq "  - $module" "$settings" \
    || fail "installer sequence is missing the $module module"
done

for page in $(awk '/^  - [a-z]+q$/ { print $2 }' "$settings" | sort -u); do
  [[ -s "$data_root/calamares/branding/kernora/$page.qml" ]] \
    || fail "installer page has no Kernora QML: $page"
done
keymaps="$data_root/calamares/branding/kernora/keymaps.js"
for layout in '"us":' '"ru":' '"ru(phonetic)":' '"de":'; do
  grep -Fq "$layout" "$keymaps" || fail "keyboard table lacks $layout"
done

scratch_qm=$(mktemp)
python3 "$tools_root/gen-qm" "$data_root/calamares/lang/calamares-kernora_ru.ts" "$scratch_qm" >/dev/null \
  || fail "the installer's Russian supplement does not compile"
rm -f "$scratch_qm"

for config in unpackfs users removeuser shellprocess bootloader packages partition; do
  [[ -s "$data_root/calamares/modules/$config.conf" ]] \
    || fail "missing module configuration: $config.conf"
done

# shellcheck disable=SC1091
source "$project_root/configs/live/live-user.env"
grep -Fxq "username: $LIVE_USER" "$data_root/calamares/modules/removeuser.conf" \
  || fail "installer does not remove the live account defined for the image"
grep -Fq 'getent group autologin | cut -d: -f4 | grep -q . || rm -f /etc/xdg/kwalletrc' \
  "$data_root/calamares/modules/shellprocess.conf" \
  || fail "an installed system with automatic login would ask to set up a wallet"

logo="$data_root/icons/kernora-logo.svg"
[[ -s "$logo" ]] || fail "logo master is missing"
grep -q 'viewBox=' "$logo" || fail "logo has no viewBox and cannot scale"
grep -q '<image' "$logo" && fail "logo embeds a raster image"
grep -Eq 'stroke="(?!none)' "$logo" 2>/dev/null && fail "logo uses strokes"

branding="$data_root/calamares/branding/kernora/branding.desc"
grep -Fq 'productName:         Kernora OS' "$branding" \
  || fail "installer branding does not name Kernora OS"
[[ -s "$data_root/calamares/branding/kernora/kernora-welcome.png" ]] \
  || fail "installer welcome image is missing"
grep -Fq 'productLogo:    "kernora-logo.png"' "$branding" \
  || fail "branding does not point at the generated logo"
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$tools_root" python3 - "$branding" <<'PYTHON_TEST' \
  || fail "installer sidebar colours drifted from the design tokens"
import sys
import kernora_design as design
text = open(sys.argv[1], encoding="utf-8").read()
for key, role in (("SidebarBackground", "surfaceContainerLow"), ("SidebarText", "onSurfaceVariant"),
                  ("SidebarTextCurrent", "onPrimaryContainer"), ("SidebarBackgroundCurrent", "primaryContainer")):
    line = f'{key}:'.ljust(26) + f'"{design.DARK[role]}"'
    if line not in text:
        raise SystemExit(f"{key} is not {role}")
PYTHON_TEST

grep -Fq 'import org.kernora.shell' "$package_root/data/editmode/ConfigOverlay.qml" \
  && grep -Fq 'overlay.appletSettings.open(applet.plasmoid, overlay)' "$package_root/data/editmode/ConfigOverlay.qml" \
  || fail "a widget's settings end edit mode"

grep -Fq ': Kirigami.Units.longDuration > 1 ? Kirigami.Units.longDuration / 200 : 0' "$package_root/tools/gen-qml-tokens" \
  && grep -Fq '!isFinite(x) || !isFinite(v)' "$package_root/data/shell/m3/MSpring.qml" \
  && ! grep -rFq 'Kirigami.Units.longDuration === 0' "$package_root/data/wallpaper" \
  || fail "Reduce motion breaks the shell"
grep -Fq 'function dismiss()' "$package_root/data/editmode/ConfigOverlay.qml" \
  && grep -Fq 'if (!appletsLayout.editMode)' "$package_root/data/editmode/ConfigOverlay.qml" \
  || fail "widget toolbars stay open outside edit mode"
grep -Fq 'elide: Text.ElideRight' "$package_root/data/widgets/common/WeatherFace.qml" \
  && grep -Fq 'width: Math.max(0, card.tempRight - 255 * card.s - x)' "$package_root/data/widgets/common/WeatherFace.qml" \
  || fail "weather text overflows narrow shapes"
! grep -rFq 'filterByScreen: true' "$package_root/data/wallpaper" \
  && grep -Fq 'x >= screen.x && x < screen.x + screen.width' "$package_root/data/wallpaper/org.kernora.starfall/contents/ui/main.qml" \
  || fail "live wallpapers pause for windows on other screens"
grep -Fq 'coverRetry.restart()' "$package_root/data/widgets/media/contents/ui/main.qml" \
  && grep -Fq 'artRetry.restart()' "$package_root/data/shell/shade/contents/ui/MediaCard.qml" \
  || fail "album art is not retried"
grep -Fq 'function kernoraRecolor()' "$package_root/data/systemmonitor/main.qml" \
  && grep -Fq 'name="kernoraColorBase"' "$package_root/data/systemmonitor/main.xml" \
  && grep -Fq 'org.kde.plasma.systemmonitor/contents/ui/main.qml' "$package_root/debian/kernora-desktop.preinst" \
  && grep -Fq 'org.kde.plasma.systemmonitor/contents/config/main.xml' "$package_root/debian/kernora-desktop.postrm" \
  || fail "system monitor colours ignore the theme"
grep -Fq 'session.requestReboot()' "$package_root/data/shell/launcher/contents/ui/main.qml" \
  && grep -Fq 'all.push({ icon: "kernora-power-restart", text: ui("Restart"), run: () => root.rebootRequested() });' "$package_root/data/look-and-feel/org.kernora.desktop/contents/logout/Logout.qml" \
  || fail "the power menu has no restart"
grep -Fq 'easing.bezierCurve: M3.easingStandardAccelerate' "$package_root/data/look-and-feel/org.kernora.desktop/contents/logout/Logout.qml" \
  && grep -Fq 'duration: Math.max(1, Math.round(150 * M3.motionScale))' "$package_root/data/look-and-feel/org.kernora.desktop/contents/logout/Logout.qml" \
  && grep -Fq '+ Math.round(20 * (1 - root.entered) - 10 * root.gone)' "$package_root/data/look-and-feel/org.kernora.desktop/contents/logout/Logout.qml" \
  && grep -Fq 'onFinished: root.cancelRequested()' "$package_root/data/look-and-feel/org.kernora.desktop/contents/logout/Logout.qml" \
  && grep -Fxq 'maximizeEnabled=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  || fail "the power menu does not leave like on Android 17"
for effect in startupfeedback frozenapp highlightwindow screenedge fadingpopups slidingpopups morphingpopups dialogparent dimscreen windowaperture fullscreen shakecursor; do
  grep -Fxq "${effect}Enabled=false" "$package_root/data/xdg-kwinrc/kwinrc" \
    || fail "KDE's $effect effect is still on"
done
outline_qml="$package_root/data/kwin-outline/outline.qml"
grep -Fxq 'QmlPath=kwin/outline/kernora/outline.qml' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fxq 'data/kwin-outline/outline.qml usr/share/kwin/outline/kernora' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'readonly property Window view: Window {' "$outline_qml" \
  && grep -Fq 'property bool __kwin_outline: true' "$outline_qml" \
  && grep -Fq 'readonly property int duration: Math.max(1, Math.round(200 * M3.motionScale))' "$outline_qml" \
  && grep -Fq 'const dx = Math.trunc(bounds.width * 0.015);' "$outline_qml" \
  && grep -Fq 'color: M3.withAlpha(M3.primaryFixed, 0.35 * window.fraction)' "$outline_qml" \
  && grep -Fq 'border.color: M3.withAlpha(M3.primaryFixed, window.fraction)' "$outline_qml" \
  && [ "$(grep -c 'radius: M3.px(28)' "$outline_qml")" = 2 ] \
  && grep -Fq 'if (!dragging() || M3.motionScale <= 0) {' "$outline_qml" \
  && grep -Fq 'easing.type: Easing.OutQuad' "$outline_qml" \
  && ! grep -n '^ *//' "$outline_qml" \
  || fail "the snap zone highlight is not the Android 17 desktop windowing indicator"
grep -Fq 'org.freedesktop.policykit.exec.path">/usr/libexec/kernora-greeter-background' "$package_root/data/greeter/org.kernora.greeter-background.policy" \
  && grep -Fq 'config.wallpaper' "$package_root/data/sddm-theme/kernora/Main.qml" \
  && grep -Fq 'readonly property bool ownBackground' "$package_root/data/lockscreen/LockScreen.qml" \
  && grep -Fxq 'WallpaperPlugin=org.kernora.shapes' "$package_root/data/xdg-kscreenlockerrc/kscreenlockerrc" \
  && grep -Fq '/usr/share/kernora/xdg:' "$package_root/data/plasma-env/kernora-config-dirs.sh" \
  || fail "lock and login screens ignore the wallpaper"

lockscreen="$package_root/data/lockscreen/LockScreen.qml"
bouncer_qml="$package_root/data/shell/m3/MBouncer.qml"
echo_qml="$package_root/data/shell/m3/MShapeEcho.qml"
grep -Fq 'MBouncer {' "$lockscreen" \
  && grep -Fq 'echoMode: root.revealed ? TextInput.Normal : TextInput.NoEcho' "$bouncer_qml" \
  && grep -Fq 'MShapeEcho {' "$bouncer_qml" \
  || fail "the lock screen still shows plain password dots"
[[ "$(grep -c 'M3.darkScheme' "$lockscreen")" -le 4 ]] || fail "the lock screen card ignores the light theme"
greeter_qml="$package_root/data/sddm-theme/kernora/Main.qml"
grep -Fq 'import org.kernora.m3' "$greeter_qml" && grep -Fq 'MBouncer {' "$greeter_qml" \
  && grep -Fq 'M3.colourOverride' "$greeter_qml" && ! grep -Fq 'palette.js' "$greeter_qml" \
  || fail "the login screen does not follow the synced colour and theme"
grep -Fxq 'MShapeEcho MShapeEcho.qml' "$package_root/data/shell/m3/qmldir" \
  && grep -Fxq 'MBouncer MBouncer.qml' "$package_root/data/shell/m3/qmldir" \
  || fail "the bouncer is not registered"
[ "$(grep -o '"parts":' "$package_root/data/shell/m3/bouncershapes.js" | wc -l)" = 6 ] \
  && grep -Fq 'import "bouncershapes.js" as BouncerShapes' "$echo_qml" \
  && grep -Fq 'easing.bezierCurve: [0.7, 0, 0.6, 1, 1, 1]' "$echo_qml" \
  && grep -Fq 'hold.duration = Math.max(0, Math.round(33 * index * M3.motionScale));' "$echo_qml" \
  && grep -Fq 'property: "size"; to: 0; duration: root.time(450)' "$echo_qml" \
  && grep -Fq 'property: "size"; to: 0; duration: root.time(200)' "$echo_qml" \
  && ! grep -Fq 'horizontalCenterOffset"; to: -14' "$lockscreen" \
  && ! grep -Fq 'horizontalCenterOffset"; to: -14' "$greeter_qml" \
  && grep -Fq 'readonly property real shake: cycle > 0 && cycle < 1 ? -4 + 8 * Math.sin(2 * Math.PI * 3 * cycle) : 0' "$lockscreen" \
  || fail "typing a password does not look like the Android 17 bouncer"
grep -Fq 'MLinearProgress {' "$package_root/data/ui/LinearProgress.qml" \
  && grep -Fq 'MCircularProgress {' "$package_root/data/style/org.kernora.desktop/BusyIndicator.qml" \
  && grep -Fq 'contentItem: MLinearProgress {' "$package_root/data/style/org.kernora.desktop/ProgressBar.qml" \
  || fail "progress bars and spinners are not the wavy expressive ones"
grep -Fq 'readonly property bool waving: wavy && !M3.classic' "$package_root/data/shell/m3/MLinearProgress.qml" \
  && grep -Fq 'shown > 0.1 && shown < 0.95' "$package_root/data/shell/m3/MLinearProgress.qml" \
  || fail "the wave does not flatten for md1/md2 or at the ends of the progress"
grep -Fq 'MLoadingIndicator MLoadingIndicator.qml' "$package_root/data/shell/m3/qmldir" \
  && grep -Fq 'gen-loading-shapes generated/style/org/kernora/m3/loadingshapes.js' "$package_root/debian/rules" \
  || fail "the shape morphing loading indicator is not built"
grep -Fq 'return 1 - Math.exp(-8.48528 * s) * (Math.cos(11.31371 * s) + 0.75 * Math.sin(11.31371 * s));' "$package_root/data/shell/m3/MLoadingIndicator.qml" \
  && grep -Fq 'const turn = (140 * step + 50 * t / 650 + 90 * progress - 90) * Math.PI / 180;' "$package_root/data/shell/m3/MLoadingIndicator.qml" \
  || fail "the loading indicator does not move like the Material one"
shapes_out=$(mktemp)
python3 "$package_root/tools/gen-loading-shapes" "$shapes_out"
python3 - "$shapes_out" <<'PY' || fail "loading shapes are not sampled the same way"
import json, re, sys
text = open(sys.argv[1]).read()
samples = int(re.search(r"var samples = (\d+);", text).group(1))
shapes = json.loads(re.search(r"var shapes = (.*);", text).group(1))
assert len(shapes) == 7 and all(len(s) == samples for s in shapes)
names = json.loads(re.search(r"var names = (.*);", text).group(1))
assert names == ["softBurst", "cookie9", "pentagon", "pill", "sunny", "cookie4", "oval"]
assert all(0.2 < r < 0.75 for s in shapes for r in s)
PY
rm -f "$shapes_out"
grep -Fq 'readonly property bool expressive: !M3.classic' "$package_root/data/ui/SegmentedButtons.qml" \
  && grep -Fq '(isFirst ? full : inner + (full - inner) * chosenMorph.value)' "$package_root/data/ui/SegmentedButtons.qml" \
  || fail "segmented buttons are not the connected expressive group"
grep -Fq 'MMorph { id: checkMorph; active: root.checked }' "$package_root/data/ui/IconButton.qml" \
  || fail "icon buttons do not change shape when pressed or checked"
grep -Fq 'MMorph MMorph.qml' "$package_root/data/shell/m3/qmldir" \
  && grep -Fq '"expressiveFast": (0.6, 0.2221)' "$package_root/tools/kernora_design.py" \
  && grep -Fq 'MMorph { id: pressMorph; active: surface.control.down }' "$package_root/data/style/org.kernora.desktop/private/ButtonSurface.qml" \
  && grep -Fq 'MMorph { id: checkMorph; active: root.checkable && root.checked }' "$package_root/data/shell/m3/MIconButton.qml" \
  && grep -Fq 'MMorph { id: pressMorph; active: mouse.pressed }' "$package_root/data/shell/m3/MButton.qml" \
  || fail "buttons do not morph on the expressive springs"
grep -Fq 'height + (parent.width - height) * selectMorph.value' "$package_root/data/ui/NavigationItem.qml" \
  || fail "the navigation indicator does not grow out of the icon"
tokens_out=$(mktemp)
python3 "$package_root/tools/gen-qml-tokens" "$tokens_out" >/dev/null
grep -Fq 'readonly property font bodyLargeEmphasized: Qt.font({ family: tokens.typeface, pixelSize: Math.round(tokens.sp(16)), weight: [400, 400, 500][tokens.generationIndex]' "$tokens_out" \
  && grep -Fq 'readonly property int labelLargeEmphasizedLineHeight:' "$tokens_out" \
  && grep -Fq 'menu: [2, 4, 16]' "$tokens_out" \
  && grep -Fq 'role: root.current ? "bodyLargeEmphasized" : "bodyLarge"' "$package_root/data/ui/NavigationItem.qml" \
  || fail "there is no emphasized type for selected items"
rm -f "$tokens_out"
grep -Fq 'color: M3.classic ? M3.secondaryContainerContent : M3.surfaceContent' "$package_root/data/style/org.kernora.desktop/MenuItem.qml" \
  && grep -Fq 'radius: M3.classic ? M3.cornerMenu : 28' "$package_root/data/shell/m3/MMenu.qml" \
  && grep -Fxq 'MENU_RADIUS = 16' "$package_root/tools/gen-kvantum-theme" \
  || fail "menus are not the expressive ones"
for script in kernora-desktop.preinst kernora-desktop.postrm; do
  grep -q '^pickers=.*\bkcm_landingpage\b' "$package_root/debian/$script" \
    && grep -Fq 'systemsettings_qwidgets/kcm_kwintabbox.so' "$package_root/debian/$script" \
    && grep -Fq '"$tasks/ContextMenu.qml" "$tasks/Task.qml"' "$package_root/debian/$script" \
    || fail "the KDE landing page, task switcher picker or task menu are not replaced ($script)"
done
grep -Fq 'color: M3.inverseOnSurface' "$package_root/data/style/org.kernora.desktop/ToolTip.qml" \
  && grep -Fq 'color: M3.inverseSurface' "$package_root/data/style/org.kernora.desktop/ToolTip.qml" \
  || fail "tooltip text does not match the tooltip background"
! grep -Fq 'sourceComponent: busyIndicator' "$package_root/data/taskmanager/Task.qml" \
  && ! grep -Fq 'running: model.IsStartup' "$package_root/data/taskmanager/Task.qml" \
  && ! grep -Fq 'Easing.InOutSine' "$package_root/data/taskmanager/Task.qml" \
  && ! grep -Fq 'Easing.OutQuad' "$package_root/data/taskmanager/Task.qml" \
  && [ "$(grep -Fc 'duration: Math.max(1, Math.round(500 * M3.motionScale))' "$package_root/data/taskmanager/Task.qml")" = 2 ] \
  && grep -Fxq 'data/taskmanager/Task.qml usr/share/plasma/plasmoids/org.kde.plasma.taskmanager/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'Files: data/taskmanager/Task.qml' "$package_root/debian/copyright" \
  || fail "dock icons still pulse or move the KDE way"
grep -Fq 'sourceComponent: TaskHoverHint' "$package_root/data/taskmanager/Task.qml" \
  && grep -Fq 'tasksRoot.toolTipOpenedByClick === task || task.toolTipOpen' "$package_root/data/taskmanager/Task.qml" \
  && grep -Fq 'duration: 15' "$package_root/data/taskmanager/TaskHoverHint.qml" \
  && grep -Fq 'color: M3.surfaceContainer' "$package_root/data/taskmanager/TaskHoverHint.qml" \
  && grep -Fxq 'data/taskmanager/TaskHoverHint.qml usr/share/plasma/plasmoids/org.kde.plasma.taskmanager/contents/ui' "$package_root/debian/kernora-desktop.install" \
  || fail "hovering a taskbar icon still opens the KDE card instead of the Android 17 name hint"
grep -Fq 'source: "TaskDotOverlay.qml"' "$package_root/data/taskmanager/Task.qml" \
  && ! grep -Fq 'TaskBadgeOverlay' "$package_root/data/taskmanager/Task.qml" \
  && grep -Fq 'dotted: dots.has(task.appId)' "$package_root/data/taskmanager/TaskDotOverlay.qml" \
  && grep -Fq 'Math.round(0.25 * iconSize)' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -Fq 'property color baseColor: M3.dark ? M3.accent3_100 : M3.accent3_200' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -Fq 'radius: root.dotSize / 2' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && ! grep -Fq 'GradientStop' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -Fq 'if (y >= 0.7) {' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -Fq 'dotShape: "circle"' "$package_root/data/shell/launcher/contents/ui/DrawerSheet.qml" \
  && grep -Fq 'easing.type: Easing.InOutSine' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -Fxq 'MNotificationDot MNotificationDot.qml' "$package_root/data/shell/m3/qmldir" \
  && grep -Fq 'NotificationManager.Settings.ShowBadges' "$package_root/data/ui/NotificationDots.qml" \
  && grep -Fxq 'NotificationDots 1.0 NotificationDots.qml' "$package_root/data/ui/qmldir" \
  && grep -Fq 'i18ndp("kernora-ui", "%2 has %1 notification", "%2 has %1 notifications", n, name)' "$package_root/data/ui/NotificationDots.qml" \
  && grep -Fxq 'msgid_plural "%2 has %1 notifications"' "$package_root/data/shell/po/kernora-ui.ru.po" \
  && grep -Fq 'Accessible.name: iconBox.item ? iconBox.item.label : model.display' "$package_root/data/taskmanager/Task.qml" \
  && ! grep -Fq 'There are %1 new messages.' "$package_root/data/taskmanager/Task.qml" \
  && grep -Fq 'Accessible.name: dots ? dots.label(dotEntry, name) : name' "$package_root/data/shell/launcher/contents/ui/DrawerTile.qml" \
  && grep -Fq 'Accessible.name: homeDots.label(homeDots.entryOf(itemUrl), name)' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'dotSuppressed: menu.shown && menu.target === tile' "$package_root/data/shell/launcher/contents/ui/DrawerSheet.qml" \
  && grep -Fq ': homeDots.has(homeDots.entryOf(itemUrl))' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'readonly property bool dotted: groupItem ? groupEntries.some(entry => homeDots.has(entry))' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'accept: cell.groupItem && groupCreate.placed === cell ? groupCreate.grow : 0' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'scale: Math.max(0, root.dotScale - root.accept)' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && ! grep -Fq 'QtQuick.Shapes' "$package_root/data/shell/m3/MNotificationDot.qml" \
  && grep -A5 'MNotificationDot {' "$package_root/data/folderview/FolderView.qml" | grep -Fxq '                        z: 1' \
  && grep -Fq 'dotted: folder.dots !== null && folder.dots.has(folder.dots.entryOf(String(tile.modelData.id || "")))' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'folder.closedAnimated(item);' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'cellDot.popIn();' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'suppressed: root.dotSuppressed || root.launching || (mouse.held && mouse.pressed) || mouse.dragging' "$package_root/data/shell/launcher/contents/ui/DrawerTile.qml" \
  && grep -Fq 'tile.markLaunching();' "$package_root/data/shell/launcher/contents/ui/DrawerSheet.qml" \
  && grep -Fq 'tile.markLaunching();' "$package_root/data/shell/launcher/contents/ui/DrawerResults.qml" \
  && grep -Fq 'suppressed: folder.launching && folder.launchedApp === String(tile.modelData.id)' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq '|| (dir.dragging && cell.selected) || main.launchedIcon === cell.iconArea' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'interval: Math.max(1, Math.round(500 * M3.motionScale))' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fxq 'data/taskmanager/TaskDotOverlay.qml usr/share/plasma/plasmoids/org.kde.plasma.taskmanager/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'Files: data/shell/m3/MNotificationDot.qml data/ui/NotificationDots.qml' "$package_root/debian/copyright" \
  || fail "app icons still show KDE number badges instead of the Pixel notification dot"
grep -Fq 'dragProxy.Drag.startDrag(Qt.MoveAction | Qt.CopyAction);' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'if (!icon.grabToImage(result => folder.beginDrag(app, point, rect, result))) {' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'KernoraSystem.AppGroups.reorder(folder.file, folder.order);' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -A2 'id: reorderTimer' "$package_root/data/folderview/GroupFolder.qml" | grep -Fxq '        interval: 250' \
  && grep -A2 'id: exitClose' "$package_root/data/folderview/GroupFolder.qml" | grep -Fxq '        interval: 400' \
  && grep -Fq 'NumberAnimation { duration: Math.round(230 * M3.motionScale); easing.type: Easing.InOutSine }' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'main.groupDropAt(pos);' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'KernoraSystem.AppGroups.pull(drag.file, drag.app, targetUrl)' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'main.place(String(result.last), home, true);' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'KernoraSystem.AppGroups.restore(drag.file, drag.app, String(result.trash), Number(result.index))' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'popup.openShortcuts(tile, Qt.rect(cell.x, iconRect.y, cell.width, iconRect.height), system, deep);' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'pressAndHoldInterval: 300' "$package_root/data/folderview/GroupFolder.qml" \
  && ! grep -Fq 'MMenu {' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'main.activeFolder.openMenu(system, deep);' "$package_root/data/folderview/FolderView.qml" \
  || fail "apps can't be dragged out of a group or reordered like Pixel folders"
grep -A2 'id: groupOpen' "$package_root/data/folderview/FolderView.qml" | grep -Fxq '        interval: 800' \
  && grep -Fq 'main.receiver.openExternal(item, skip, lift, spring.iconSource);' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'readonly property GroupFolder receiver: main.groupDrag && main.activeFolder === dropFolder ? groupFolder : dropFolder' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'dropHandler: drop => main.dropIntoGroup(drop)' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'KernoraSystem.AppGroups.reorder(drop.file, order);' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'concat([{ id: folder.slotId, name: "", icon: "", path: "" }])' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'const duration = Math.max(100, 500 * (1 - Math.pow(1 - f, 3)));' "$package_root/data/folderview/GroupFolder.qml" \
  && grep -Fq 'folder.takeDrop(main.mapToItem(folder, pos.x, pos.y), urls)' "$package_root/data/folderview/FolderView.qml" \
  || fail "holding an app over a group doesn't open it with a free spot like Pixel folders"
grep -Fq 'i18nd("kernora-ui", "Remove from taskbar")' "$package_root/data/taskmanager/ContextMenu.qml" \
  && grep -Fq 'i18nd("kernora-ui", "Manage Windows")' "$package_root/data/taskmanager/ContextMenu.qml" \
  && grep -Fq 'popup.openShortcuts(proxy, anchor, systemItems(), deepItems())' "$package_root/data/taskmanager/ContextMenu.qml" \
  && ! grep -Fq 'internalAction("configure")' "$package_root/data/taskmanager/ContextMenu.qml" \
  && ! grep -Fq 'Task Manager' "$package_root/data/taskmanager/ContextMenu.qml" \
  && grep -Fxq 'data/taskmanager/ContextMenu.qml usr/share/plasma/plasmoids/org.kde.plasma.taskmanager/contents/ui' "$package_root/debian/kernora-desktop.install" \
  || fail "the task icon menu is not the Android 17 taskbar menu"
grep -Fq 'Qt.createComponent("ManageWindows.qml")' "$package_root/data/taskmanager/Task.qml" \
  && grep -Fq 'readonly property real cellWidth: 204 * dp' "$package_root/data/taskmanager/ManageWindows.qml" \
  && grep -Fq 'radius: 26 * root.dp' "$package_root/data/taskmanager/ManageWindows.qml" \
  && grep -Fq 'TaskManager.ScreencastingRequest' "$package_root/data/taskmanager/ManageWindows.qml" \
  && grep -Fxq 'data/taskmanager/ManageWindows.qml usr/share/plasma/plasmoids/org.kde.plasma.taskmanager/contents/ui' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'Files: data/taskmanager/ManageWindows.qml' "$package_root/debian/copyright" \
  || fail "Manage Windows on the taskbar is not the Android 17 window card"
grep -Fq 'Qt.openUrlExternally("appstream://" + id)' "$package_root/data/shell/launcher/contents/ui/main.qml" \
  && grep -Fxq 'x-scheme-handler/appstream=org.kernora.store.desktop;' "$package_root/data/xdg-mimeapps/mimeapps.list" \
  || fail "App info can open the Store behind other windows"
grep -Fq 'delegate: WidgetCard {' "$package_root/data/explorer/WidgetExplorer.qml" \
  && grep -Fq 'sourceComponent: card.kernora ? kernoraPreview : otherPreview' "$package_root/data/explorer/WidgetCard.qml" \
  && grep -Fq 'cp data/explorer/*.qml data/explorer/*.js' "$package_root/debian/rules" \
  || fail "widgets from KDE are not shown as cards with Material previews"
grep -Fq 'i18nd("plasmashellprivateplugin", "Download New Plasma Widgets")' "$package_root/data/explorer/WidgetExplorer.qml" \
  && grep -Fq '.filter(action => !action.separator && action.text.length > 0 && action.text !== store)' "$package_root/data/explorer/WidgetExplorer.qml" \
  && grep -Fq 'readonly property real widestRow' "$package_root/data/shell/m3/MMenu.qml" \
  || fail "the widgets menu still offers the KDE store or clips its labels"
grep -Fq 'readonly property real thumbY: (1 - level) * (height - slot) + (slot - thumb) / 2' "$package_root/data/osd/KernoraOsdItem.qml" \
  && grep -Fq 'readonly property real inset: M3.classic ? 0 : slot / 2' "$package_root/data/osd/KernoraOsdItem.qml" \
  && grep -Fq 'ShadeState.requestVolume(' "$package_root/data/osd/KernoraOsdItem.qml" \
  && grep -Fq 'VolumeSheet {' "$package_root/data/shell/shade/contents/ui/PhoneWindow.qml" \
  && grep -Fq 'KCMUtils.KCMLauncher.openSystemSettings("sound");' "$package_root/data/osd/KernoraOsdItem.qml" \
  && grep -Fq 'type: PlasmaCore.Dialog.CriticalNotification' "$package_root/data/osd/Osd.qml" \
  && grep -Fq 'property bool visible: false' "$package_root/data/osd/Osd.qml" \
  || fail "the volume pop-up is not the Android 17 side panel"
grep -Fq 'readonly property bool busy: slider.dragging || (M3.classic && (hover.hovered || drawerOpen))' "$package_root/data/osd/KernoraOsdItem.qml" \
  && grep -Fq 'onPointChanged: root.poke()' "$package_root/data/osd/KernoraOsdItem.qml" \
  || fail "the volume pop-up stays open while hovered or while the ringer drawer is open, unlike Android 17"
grep -Fq 'readonly property real softRadius: 1.15 * Math.sqrt(width * width + height * height) * progress' "$package_root/data/shell/m3/MStateLayer.qml" \
  && grep -Fq 'easing.bezierCurve: M3.easingLegacy' "$package_root/data/shell/m3/MStateLayer.qml" \
  && grep -Fq 'duration: Math.max(1, Math.round(375 * M3.motionScale))' "$package_root/data/shell/m3/MStateLayer.qml" \
  && [ "$(grep -c 'pressedOpacity: 0.15' "$package_root/data/shell/m3/MTile.qml")" = 2 ] \
  && grep -Fq 'pressedOpacity: 0.15' "$package_root/data/shell/shade/contents/ui/FooterText.qml" \
  && grep -Fq 'pressedOpacity: 0.08' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  || fail "presses do not ripple like Android's RippleDrawable, or shade tiles and footer buttons do not lay onSurface over at 15%"
grep -Fq 'symbolMode: M3.classic ? (set.backend.btOn ? "on" : "off") : set.backend.btPhase' "$package_root/data/shell/shade/contents/ui/TileSet.qml" \
  && grep -Fq '"bluetooth": ("qs_bluetooth_icon_on", "qs_bluetooth_icon_off", {"disconnected": "qs_bluetooth_icon_disconnected", "search": "qs_bluetooth_icon_search"}),' "$package_root/tools/gen-qs-symbols" \
  && grep -Fq '"disconnected":{' "$package_root/data/shell/m3/QsSymbols.js" \
  && grep -Fq '"search":{' "$package_root/data/shell/m3/QsSymbols.js" \
  && grep -Fq 'mode: root.symbolMode' "$package_root/data/shell/m3/MTile.qml" \
  || fail "the Bluetooth tile shows the connected icon without a connected device, unlike Android 17"
grep -Fq 'readonly property string phase: !shownOn ? "off" : connected.length > 0 ? "on" : waiting ? "search" : "disconnected"' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq 'readonly property string device: shownOn && connected.length === 1 ? connected[0].name : ""' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq '"Turning on…"' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq '"Hearing aids"' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq 'shared.connectDevice(device);' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'checked: M3.classic ? set.backend.btOn : set.backend.btShown' "$package_root/data/shell/shade/contents/ui/TileSet.qml" \
  && grep -Fq 'msgstr "Соединение..."' "$package_root/data/shell/po/plasma_applet_org.kernora.quicksettings.ru.po" \
  && grep -Fq 'msgstr "Включение…"' "$package_root/data/shell/po/plasma_applet_org.kernora.quicksettings.ru.po" \
  || fail "the Bluetooth tile does not search, name and label like Android 17 while it turns on or connects"
grep -Fq 'readonly property bool shown: visible && Window.visibility !== Window.Hidden' "$package_root/data/shell/m3/MAnimatedSymbol.qml" \
  && grep -Fq 'still = !M3.classic && endless;' "$package_root/data/shell/m3/MAnimatedSymbol.qml" \
  && grep -Fq 'value = step.to;' "$package_root/data/shell/m3/MAnimatedSymbol.qml" \
  || fail "a looping tile icon cycles when the shade opens instead of resting at its end like Android 17"
grep -Fq 'readonly property real dim: 0.32 * sheet.progress * (1 - sheet.mirror)' "$package_root/data/shell/shade/contents/ui/PhoneWindow.qml" \
  && grep -Fq 'blur.rect = Qt.binding(() => Qt.rect(sheet.x, sheet.y - 40, sheet.width, sheet.height + 40));' "$package_root/data/shell/shade/contents/ui/PhoneWindow.qml" \
  && grep -Fq 'color: root.frosted ? MShade.overDim(M3.withAlpha(MShade.glass, MShade.glass.a * root.progress), root.dim)' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq ': M3.withAlpha(MShade.solid, root.progress)' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'const alpha = 1 - (1 - fill.a) / (1 - dim);' "$package_root/data/shell/m3/MShade.qml" \
  && grep -Fq 'over(M3.withAlpha(M3.accent1_800, 0.32), M3.withAlpha(M3.surfaceDim, 0.32))' "$package_root/data/shell/m3/MShade.qml" \
  && grep -Fxq 'blurEnabled=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fq 'blur.strength = Qt.binding(() => sheet.progress * (1 - sheet.mirror));' "$package_root/data/shell/shade/contents/ui/PhoneWindow.qml" \
  && grep -Fq 'data/kconf_update/kernora-pixel-blur.upd usr/share/kconf_update' "$package_root/debian/kernora-desktop.install" \
  || fail "the shade panel is denser or blurs differently than the Android 17 shade panel"
grep -Fq 'y: root.snap(root.progress * root.lerp(root.listTop - root.climb, root.height, root.expansion) + root.sag * (1 - root.expansion))' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'squish: root.lerp(0.37 + 0.63 * root.progress, 1, root.expansion)' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'guest.stackFraction = Qt.binding(() => 0.5 + 0.5 * root.lerp(root.progress, root.span(root.progress, 0.15, 0.45), root.expansion));' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'height: pager.tileHeight * pager.squish' "$package_root/data/shell/shade/contents/ui/TilePager.qml" \
  && grep -Fq 'property bool cramped: false' "$package_root/data/notifications/kernora/delegates/DelegateCard.qml" \
  || fail "the shade does not open and close like the Android 17 shade: panel descent, tile growth or card stack"
grep -Fq 'readonly property real flingResponse: 2 * Math.PI / Math.sqrt(99)' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'return 0.8 - 0.4 * (1 - Math.exp(-0.3 * haste));' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'return 48 * Math.tanh(raw / 230.4);' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'if (Math.abs(forward) >= 125) {' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'return moved > 0.5 || !committed && moved * length >= 56 ? 1 - from : from;' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'import org.kernora.shell\nFingerSpeed {}' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'const dt = Math.min(frameTime, 1 / 30) / Math.max(M3.motionScale, 0.05);' "$package_root/data/shell/m3/MSpring.qml" \
  && grep -Fq 'const down = centroid.position.y > centroid.pressPosition.y;' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'sourceItem: under' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  || fail "the shade does not follow the finger like Android 17: fling spring, thresholds, stretch or finger speed"
grep -Fq 'opens = speed > 125 || speed >= -125 && (grown > 56 || grown > range / 2);' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'response: 2 * Math.PI / Math.sqrt(1500)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'function beginStretch(x: real, y: real): bool {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'function mouldOf(row: Item): var {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'function beginPull(from: string): void {' "$notif_root/delegates/DelegateCard.qml" \
  && grep -Fq 'readonly property real pullIn: M3.classic ? curve([0.4, 0, 1, 1], pullShare * 2 - 1) : curve([0.4, 0, 1, 1], pullShare * 360 / 210)' "$notif_root/delegates/DelegateCard.qml" \
  && grep -Fq 'opacity: root.upShown' "$notif_root/components/ExpandButton.qml" \
  && grep -Fq 'root.controller.pullTo(guest.stretchTo(moved));' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  || fail "a finger does not stretch notification cards and groups open like Android 17"
shade_scroll="$package_root/data/shell/shade/contents/ui/ShadeScroll.qml"
grep -Fq 'readonly property real friction: 0.015 * 9.80665 * 39.37 * 160 * 0.84' "$shade_scroll" \
  && grep -Fq 'readonly property real rate: Math.log(0.78) / Math.log(0.9)' "$shade_scroll" \
  && grep -Fq 'if (tall && climb < room) {' "$shade_scroll" \
  && grep -Fq 'root.controller.overrun(-step / Math.max(0.001, passed - before));' "$shade_scroll" \
  && grep -Fq 'turn.length = Math.min(100, Math.abs(left)) / 1000;' "$shade_scroll" \
  && grep -Fq 'scroller.turnBy(-delta / 120 * 64);' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'function scrollBy(step: real): real {' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'interactive: !fullRep.inShade' "$notif_root/FullRepresentation.qml" \
  || fail "a long notification list does not scroll like the Android 17 shade: panel climb, fling, overscroll or wheel"
grep -Fq '(shelved ? 50 : 0)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'const line = fullRep.cutoff - 50;' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'x: 16.5 + (index > 0 ? 22 * (index - 1 + shelf.amount) : 0)' "$notif_root/FullRepresentation.qml" \
  && grep -Fq 'implicitWidth: 15' "$notif_root/components/ShelfIcon.qml" \
  && grep -Fq 'readonly property real squeeze: loose ? 1 : Math.min(1, full / Math.max(1, topRadius + bottomRadius))' "$notif_root/components/CardPlate.qml" \
  && grep -Fq 'opacity: !fullRep.inShade || fullRep.footerFits ? 1 : 0' "$notif_root/FullRepresentation.qml" \
  || fail "hidden notifications do not gather in the Android 17 shelf at the bottom of the shade"
grep -Fq 'duration: Math.max(1, Math.round(500 * M3.motionScale))' "$package_root/data/shell/shade/contents/ui/PhoneShade.qml" \
  && grep -Fq 'boxSpring.jumpTo(Math.min(boxHeight, boxStart));' "$package_root/data/shell/shade/contents/ui/TileGrid.qml" \
  && grep -Fq 'fresh.calm = true;' "$package_root/data/shell/shade/contents/ui/TileGrid.qml" \
  || fail "the tile editor does not open and close like Android 17"
grep -Fq 'readonly property color ripple: M3.dark ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1)' "$package_root/data/shell/m3/MShade.qml" \
  && grep -Fq 'easing.type: root.stateLinear ? Easing.Linear : Easing.Bezier' "$package_root/data/shell/m3/MStateLayer.qml" \
  && grep -Fq 'color: button.compose ? button.content : MShade.ripple' "$package_root/data/shell/shade/contents/ui/DialogButton.qml" \
  && grep -Fq 'pressedOpacity: button.compose ? 0.09 : 0.167' "$package_root/data/shell/shade/contents/ui/DialogButton.qml" \
  && [ "$(grep -c 'color: MShade.ripple' "$package_root/data/shell/shade/contents/ui/DialogRow.qml")" = 2 ] \
  && grep -Fq 'centerRadius: 37' "$package_root/data/shell/shade/contents/ui/DialogSwitch.qml" \
  && grep -Fq 'composeButtons: true' "$package_root/data/shell/shade/contents/ui/ModesDialog.qml" \
  && [ "$(grep -c 'compose: true' "$package_root/data/shell/shade/contents/ui/VolumeSheet.qml")" = 2 ] \
  || fail "shade dialog rows, buttons and switches do not press, hover and focus like the Android 17 View and Compose dialogs"
grep -Fq 'easing.overshoot: 4' "$package_root/data/shell/shade/contents/ui/DialogFocusRing.qml" \
  && grep -Fq 'border.width: 3 * ring.grow' "$package_root/data/shell/shade/contents/ui/DialogFocusRing.qml" \
  && grep -Fq 'border.width: 2 * ring.grow' "$package_root/data/shell/shade/contents/ui/DialogFocusRing.qml" \
  && grep -Fq 'shown: button.activeFocus && !button.compose' "$package_root/data/shell/shade/contents/ui/DialogButton.qml" \
  && grep -Fq 'shown: line.activeFocus' "$package_root/data/shell/shade/contents/ui/SoundDialog.qml" \
  && grep -Fq 'scope: !host.open ? null : host.shownCover !== null ? coverLoader : host' "$package_root/data/shell/shade/contents/ui/DialogHost.qml" \
  && grep -Fq 'activeFocusOnTab: host.open && host.shownCover === null && host.source !== null' "$package_root/data/shell/shade/contents/ui/DialogHost.qml" \
  && grep -Fq 'width: host.card.width + 32' "$package_root/data/shell/shade/contents/ui/DialogHost.qml" \
  && grep -Fq 'confirmFirst: true' "$package_root/data/shell/shade/contents/ui/ModesDialog.qml" \
  && grep -Fq 'bodyStop: live === 0' "$package_root/data/shell/shade/contents/ui/AppsDialog.qml" \
  && grep -Fq 'activeFocusOnTab: false' "$package_root/data/shell/shade/contents/ui/InternetDialog.qml" \
  && grep -Fq 'scope: host.open ? host : null' "$package_root/data/shell/shade/contents/ui/VolumeSheet.qml" \
  && grep -Fq 'next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason);' "$package_root/data/shell/shade/contents/ui/DialogFocusTrap.qml" \
  || fail "shade dialog buttons lack the Android 17 focus ring or Tab leaves the open dialog"
grep -Fq 'readonly property list<color> iconBacks: ["#fad2cf", "#ceead6", "#feefc3", "#fedfc8", "#fdcfe8", "#e9d2fd", "#cbf0f8"]' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'readonly property list<color> iconInks: ["#b4a50e0e", "#b40d652d", "#b4e37400", "#b4b06000", "#b49c166b", "#b4681da8", "#b4007b83"]' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'hash = (Math.imul(31, hash) + letter.charCodeAt(0)) | 0;' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'iconColor: Qt.tint(iconFill, page.list.iconInks[look.hue])' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'return list.pending[device.address] === "disconnect" ? i18n("Disconnecting…") : i18n("Connecting…");' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'color: row.waiting ? Qt.alpha(MShade.ripple, 0.2) : row.active ? M3.primaryContainer : "transparent"' "$package_root/data/shell/shade/contents/ui/DialogRow.qml" \
  && grep -Fq 'readonly property real guide: startPadding + (width - startPadding) * 0.8' "$package_root/data/shell/shade/contents/ui/DialogRow.qml" \
  && grep -Fq 'x: row.guide + 1' "$package_root/data/shell/shade/contents/ui/DialogRow.qml" \
  || fail "bluetooth device rows lack the Android 17 coloured device icon, busy fill, divider place or connecting label"
grep -Fq 'readonly property real eased: (1 - Math.cos(Math.PI * phase)) / 2' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'fade.duration = (1 - at) * 250;' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'before.frame !== page.frame' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'activeFocusOnTab: clickable && !inert' "$package_root/data/shell/shade/contents/ui/DialogRow.qml" \
  || fail "bluetooth device rows do not cross-fade for 250 ms like the Android 17 device list"
grep -Fq 'model: BluezQt.Manager.devices' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq 'root.heardConnection(modelData);' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq 'Component.onCompleted: root.claim(this)' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  || fail "a newly connected bluetooth audio device does not become the active output like on Android 17"
grep -Fq '.sort((a, b) => (rank(a) - rank(b)) || (recency(a) - recency(b)) || a.name.localeCompare(b.name))' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'store.setValue("recent", recent.join(","));' "$package_root/data/shell/shade/contents/ui/sources/BluetoothSource.qml" \
  && grep -Fq 'y: slot.shift * (1 + Math.cos(Math.PI * slot.travel)) / 2' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'grow.duration = (1 - arrival) * 120;' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  || fail "bluetooth device rows are not ordered by last connection or do not move and appear like the Android 17 device list"
grep -Fq 'readonly property color halo: checked && enabled ? M3.dark ? M3.accent1_100 : M3.accent1_600 : MShade.ripple' "$package_root/data/shell/shade/contents/ui/DialogSwitch.qml" \
  && grep -Fq 'GradientStop { position: 0; color: root.halo }' "$package_root/data/shell/shade/contents/ui/DialogSwitch.qml" \
  && grep -Fq 'x: -page.bodyMargin' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'width: parent.width + 2 * page.bodyMargin' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  || fail "dialog switches or the pair new device row do not draw the Android 17 focus highlight"
grep -Fq 'leavers = leavers.filter(leaver => now - leaver.start < 120).concat(gone);' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'opacity: (1 + Math.cos(Math.PI * gone)) / 2' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'const after = page.emptied === page.frame ? 120 : 0;' "$package_root/data/shell/shade/contents/ui/BluetoothDialog.qml" \
  && grep -Fq 'function recency(device: var): real {' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  || fail "bluetooth device rows do not fade out and hold the others back like the Android 17 device list"
grep -A6 'Behavior on shownHeight {' "$package_root/data/shell/shade/contents/ui/DialogHost.qml" | grep -Fq 'easing.bezierCurve: M3.easingStandard' \
  || fail "shade dialogs do not resize with the Android 17 dialog bounds curve"
grep -Fq 'return cls !== 0 && [0x400, 0x404, 0x410, 0x418].includes(minor) ? "kernora-platform-headset" : "kernora-platform-speakers";' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq 'if ([0x414, 0x418, 0x428].includes(minor)) {' "$package_root/data/shell/shade/contents/ui/sources/BluetoothList.qml" \
  && grep -Fq '("ic_bt_le_audio_speakers", "devices", ["kernora-platform-speakers"]),' "$package_root/tools/symbols_map.py" \
  && test -f "$package_root/data/platform-symbols/ic_bt_le_audio_speakers.svg" \
  || fail "bluetooth device icons are not chosen in the Android 17 order"
for wallpaper in shapes pastel rhythm starfall ribbon; do
  main="$package_root/data/wallpaper/org.kernora.$wallpaper/contents/ui/main.qml"
  grep -Fq 'readonly property bool lockScreen: typeof authenticator !== "undefined"' "$main" \
    && grep -Fq 'function phaseAt(time: double): real {' "$main" \
    && grep -Fq 'intro: root.switched ? 0 : 1' "$main" \
    && grep -Fq 'running: root.running && !root.lockScreen' "$main" \
    && grep -Fq '<entry name="IntroAt" type="String">' "$package_root/data/wallpaper/org.kernora.$wallpaper/contents/config/main.xml" \
    || fail "the $wallpaper wallpaper does not run on the clock or replays its intro at login"
done
for screen in lockscreen/LockScreen.qml sddm-theme/kernora/Main.qml; do
  grep -Fq 'revealSpring.jumpTo(Math.max(0, Math.min(1, ' "$package_root/data/$screen" \
    && grep -Fq 'onWheel: wheel => {' "$package_root/data/$screen" \
    && grep -Fq 'flick > 600 || (flick > -600 && ' "$package_root/data/$screen" \
    || fail "$screen has no swipe up"
done
grep -Fq '"lock_24px.svg": ("lock", "onSurface")' "$package_root/tools/gen-greeter-palette" \
  && grep -Fq 'msgid "Swipe up or start typing"' "$package_root/data/shell/po/kernora-ui.ru.po" \
  || fail "the swipe hint has no icon or translation"
greeter_qml="$package_root/data/sddm-theme/kernora/Main.qml"
grep -Fq 'readonly property bool ready: pending && bouncer.settled' "$greeter_qml" \
  && grep -Fq 'Qt.callLater(root.send);' "$greeter_qml" \
  && grep -Fq 'sddm.login(name, text, session);' "$greeter_qml" \
  && grep -Pzq 'function onLoginFailed\(\) \{\n\s*if \(!root\.busy\) \{\n\s*return;' "$greeter_qml" \
  && grep -Pzq 'function onLoginSucceeded\(\) \{\n\s*root\.exit = 1;\n\s*\}' "$greeter_qml" \
  && grep -Fq 'return (offset + Date.now() / 1000 / loop) % 1;' "$greeter_qml" \
  || fail "the login screen does not sign in from the settled password shapes"
! grep -Fq 'NumberAnimation on opacity' "$package_root/data/look-and-feel/org.kernora.desktop/contents/splash/Splash.qml" \
  && grep -Fxq 'loginEnabled=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fxq 'logoutEnabled=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  || fail "the splash after login fades in from black"
grep -Fq 'watchedService: "org.kde.KSplash"' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'value: main.homeScale * spring.pageScale * Math.min(groupFolder.workspaceScale, dropFolder.workspaceScale) * (0.88 + 0.12 * main.loginReveal)' "$package_root/data/folderview/FolderView.qml" \
  && grep -Fq 'easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]' "$package_root/data/folderview/FolderView.qml" \
  || fail "the home screen does not grow into place after signing in"
grep -Pzq 'function unlock\(\): void \{\n\s*Qt\.quit\(\);\n\s*\}' "$package_root/data/lockscreen/LockScreen.qml" \
  && ! grep -Fq 'id: leave' "$package_root/data/lockscreen/LockScreen.qml" \
  || fail "the lock screen does not leave the unlock fade to KWin"
grep -Fxq 'data/greeter/kernora-splash-wallpaper usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq '/usr/libexec/kernora-splash-wallpaper || true' "$package_root/data/greeter/kernora-greeter-background" \
  && grep -Fq '/usr/libexec/kernora-splash-wallpaper || true' "$package_root/debian/kernora-desktop.postinst" \
  && [[ -x "$package_root/data/greeter/kernora-splash-wallpaper" ]] \
  || fail "the splash does not learn which wallpaper to show"
grep -Fq 'readonly property string colour: "%s"' "$package_root/data/greeter/kernora-splash-wallpaper" \
  && grep -Fq 'item.colour = root.colour;' "$package_root/data/look-and-feel/org.kernora.desktop/contents/splash/Splash.qml" \
  || fail "the splash after login is not in the colour of the login screen"
grep -Fxq 'FloatingToolbar 1.0 FloatingToolbar.qml' "$package_root/data/ui/qmldir" \
  && grep -Fq 'checkedFill: M3.secondaryContainer' "$package_root/data/ui/IconButton.qml" \
  || fail "there is no floating toolbar"
for file in shell/shade/contents/ui/PanelRow.qml shell/shade/contents/ui/MediaCard.qml shell/launcher/contents/ui/LauncherButton.qml \
    lockscreen/KernoraMediaControls.qml \
    calamares/branding/kernora/keyboardq.qml calamares/branding/kernora/finishedq.qml; do
  ! grep -Fq 'Behavior on radius' "$package_root/data/$file" && grep -Fq 'MMorph {' "$package_root/data/$file" \
    || fail "$file still changes shape on a plain curve"
done
for script in kernora-desktop.preinst kernora-desktop.postrm; do
  for module in kcm_lookandfeel kcm_desktoptheme kcm_colors kcm_style kcm_icons kcm_cursortheme \
      kcm_kwindecoration kcm_splashscreen kcm_sddm kcm_soundtheme; do
    grep -q "^pickers=.*\b$module\b" "$package_root/debian/$script" \
      || fail "$module can still bring the KDE look back ($script)"
  done
  grep -Fq '/usr/bin/lookandfeeltool /usr/bin/plasma-apply-lookandfeel' "$package_root/debian/$script" \
    && grep -Fq '/usr/bin/kvantummanager' "$package_root/debian/$script" \
    || fail "theme reset tools are still around ($script)"
done
grep -Fxq 'Exec=/usr/lib/x86_64-linux-gnu/libexec/plasma-dbus-run-session-if-needed /usr/libexec/kernora-setup-session' \
    "$package_root/data/installer/kernora-setup.desktop" \
  && grep -Fxq 'data/installer/kernora-setup.desktop usr/share/wayland-sessions' "$package_root/debian/kernora-calamares.install" \
  && grep -Fxq 'data/installer/kernora-setup-session usr/libexec' "$package_root/debian/kernora-calamares.install" \
  && [[ -x "$package_root/data/installer/kernora-setup-session" ]] \
  && grep -Fq -- '--exit-with-session=/usr/bin/kernora-installer' "$package_root/data/installer/kernora-setup-session" \
  && grep -Fq '/usr/bin/startplasma-wayland' "$package_root/data/installer/kernora-setup-session" \
  && grep -Fq 'XDG_MENU_PREFIX=plasma-' "$package_root/data/installer/kernora-setup-session" \
  && grep -Fq 'dbus-send --session --print-reply=literal --dest=org.kde.Shutdown /Shutdown org.kde.Shutdown.logout' "$package_root/data/installer/kernora-installer" \
  && [[ ! -e "$package_root/data/installer/org.kernora.installer-autostart.desktop" ]] \
  || fail "the live image does not start in the separate setup session"
grep -Fxq 'Id=kernora_welcome_retired' "$package_root/data/kconf_update/kernora-welcome-retired.upd" \
  && grep -Fxq 'data/kconf_update/kernora-welcome-retired.sh usr/share/kconf_update' "$package_root/debian/kernora-desktop.install" \
  && [[ -x "$package_root/data/kconf_update/kernora-welcome-retired.sh" ]] \
  || fail "welcome stays in the menu after people went through it"
shade_ui="$package_root/data/shell/shade/contents/ui"
grep -Fq 'internet: internetTile' "$shade_ui/ShadeSheet.qml" && grep -Fq 'TileGrid {' "$shade_ui/ShadeSheet.qml" \
  && grep -Fq 'root.detail === "internet" ? internetPanel' "$shade_ui/ShadeSheet.qml" \
  && grep -Fq '"/kernora-quicksettingsrc"' "$shade_ui/TileGrid.qml" \
  && grep -Fq 'handler.addAndActivateConnection(row.devicePath, row.specificPath, password)' "$shade_ui/sources/NetworkList.qml" \
  && grep -Fq 'device.connectToDevice()' "$shade_ui/sources/BluetoothList.qml" \
  && grep -Fq 'readonly property bool wiredConnected' "$shade_ui/sources/NetworkSource.qml" \
  || fail "quick settings are not the android style internet, bluetooth and editable tiles"
grep -Fq 'DialogHost {' "$shade_ui/PhoneShade.qml" \
  && grep -Fq 'WifiSharePage {' "$shade_ui/InternetDialog.qml" \
  && grep -Fq 'function tapWifi(): void' "$shade_ui/sources/NetworkSource.qml" \
  && grep -Fq 'source: "kernora-bar-airplane"' "$shade_ui/StatusIcons.qml" \
  && grep -Fq '("airplanemode_active", True, "status", ["kernora-bar-airplane"])' "$package_root/tools/symbols_map.py" \
  || fail "the phone shade lost its dialogs or status icons"
grep -Fq 'readonly property real textBox: role.startsWith("plain") ? Math.ceil(label.font.pixelSize * 1.444) : label.implicitHeight' "$shade_ui/DialogButton.qml" \
  && grep -Fq 'implicitHeight: Math.max(minHeight, words.height)' "$shade_ui/DialogRow.qml" \
  && grep -Fq 'minHeight: 24' "$shade_ui/InternetDialog.qml" \
  && ! grep -Fq 'disconnect ethernet' "$shade_ui/InternetDialog.qml" \
  || fail "shade dialog buttons and the ethernet row are not sized like Android 17"
grep -Fq 'readonly property bool inputChoice: sourceRows.count > 1' "$shade_ui/SoundDialog.qml" \
  || fail "the sound window lists inputs and group titles even with nothing to choose, unlike the Pixel"
grep -Fq 'visible: compactRoot.bar && !(M3.classic ? compactRoot.inhibited : compactRoot.broken)' "$package_root/data/notifications/kernora/CompactRepresentation.qml" \
  && grep -Fq 'broken: !NotificationManager.Server.valid' "$package_root/data/notifications/main.qml" \
  || fail "do not disturb shows twice in the bar, a crossed bell next to the Pixel disc"
grep -Fq 'height: Math.max(stop.implicitHeight, words.height) + 32' "$shade_ui/AppsDialog.qml" \
  || fail "active app rows are not laid out like the Android 17 window"
grep -Fq 'buttonRole: "labelLarge"' "$shade_ui/ModesDialog.qml" \
  && grep -Fq 'titleCentred: true' "$shade_ui/ModesDialog.qml" \
  && grep -Fq 'role: page.buttonRole' "$shade_ui/DialogPage.qml" \
  || fail "the modes window does not use the Compose buttons and title of Android 17"
! grep -Eq 'T\.Popup|MouseArea|HoverHandler' "$package_root/data/shell/m3/MTip.qml" \
  || fail "the tile tooltip takes clicks meant for the tiles under it"
[[ $(grep -c '^Action=None$' "$package_root/data/xdg-networkmanagement/networkmanagement.notifyrc") -eq 3 ]] \
  && grep -Fxq 'data/xdg-networkmanagement/networkmanagement.notifyrc etc/xdg' "$package_root/debian/kernora-desktop.install" \
  || fail "joining a network still shows a pop-up"
grep -Fq 'property bool compact: false' "$package_root/data/shell/m3/MTile.qml" \
  && grep -Fq 'readonly property bool split: hasDetails && !compact && available' "$package_root/data/shell/m3/MTile.qml" \
  || fail "tiles have no small or split form"
grep -Fq 'SessionGroup {' "$package_root/data/shell/launcher/contents/ui/LauncherView.qml" \
  && grep -Fq 'MMorph { id: pressMorph; active: mouse.pressed }' "$package_root/data/shell/launcher/contents/ui/AppTile.qml" \
  || fail "the launcher is not the expressive one"
grep -Fq 'msgid "Edit tiles"' "$package_root/data/shell/po/plasma_applet_org.kernora.quicksettings.ru.po" \
  && grep -Fq 'msgid "Pair new device"' "$package_root/data/shell/po/plasma_applet_org.kernora.quicksettings.ru.po" \
  || fail "the new quick settings are not translated"
grep -Fq 'root.backend.openSettings("appearance")' "$package_root/data/shell/shade/contents/ui/ShadeSheet.qml" \
  && ! grep -Fq 'kcm_lookandfeel' "$package_root/data/shell/shade/contents/ui/ShadeSheet.qml" \
  || fail "the dark theme tile still points at the KDE global theme"
grep -Fxq 'Id=kernora_sound_theme_without_ocean' "$package_root/data/kconf_update/kernora-sound-theme.upd" \
  || fail "ocean users are not moved to the Kernora sounds"
grep -Fq 'GRUB_THEME=/boot/grub/themes/kernora/theme.txt' "$package_root/data/grub/kernora.cfg" \
  && grep -Fq '/usr/libexec/kernora-grub-theme' "$package_root/data/grub/kernora.cfg" \
  && grep -Fq '/usr/libexec/kernora-grub-theme || true' "$package_root/data/greeter/kernora-greeter-background" \
  && grep -Fq '/usr/libexec/kernora-grub-theme || true' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fq 'generated/grub-themes/$$colour-$$mode $$mode' "$package_root/debian/rules" \
  || fail "the boot menu does not follow the colour and theme"
grep -Fq '/usr/libexec/kernora-boot-theme --initramfs || true' "$package_root/data/greeter/kernora-greeter-background" \
  && grep -Fq '/usr/libexec/kernora-boot-theme || true' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fq 'gen-plymouth-theme --masks' "$package_root/debian/rules" \
  && grep -Fq 'pack-boot-masks generated/plymouth-masks generated/boot/plymouth.pack' "$package_root/debian/rules" \
  || fail "the boot splash does not follow the colour and theme"
python3 -I -m py_compile "$package_root/data/plymouth/kernora-boot-theme" 2>/dev/null \
  || fail "the boot theme tool does not compile"
find "$package_root/data/plymouth" -name __pycache__ -exec rm -rf {} +
bash -n "$package_root/data/grub/kernora-grub-theme" || fail "the grub theme helper does not parse"
bash -n "$package_root/data/grub/kernora-efi-fallback" || fail "the EFI fallback helper does not parse"
grep -Fxq '  - shellprocess@efi' "$package_root/data/calamares/settings.conf" \
  && grep -Fq 'config: shellprocess-efi.conf' "$package_root/data/calamares/settings.conf" \
  && grep -Fq '/usr/libexec/kernora-efi-fallback' "$package_root/data/calamares/modules/shellprocess-efi.conf" \
  && grep -Fxq 'data/grub/kernora-efi-fallback usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq '[ "$1" = triggered ]' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fq '/usr/libexec/kernora-efi-fallback || true' "$package_root/debian/kernora-desktop.postinst" \
  && grep -Fxq 'interest-noawait /usr/lib/grub/x86_64-efi-signed' "$package_root/debian/kernora-desktop.triggers" \
  && grep -Fxq 'interest-noawait /usr/lib/shim' "$package_root/debian/kernora-desktop.triggers" \
  || fail "the EFI fallback loader is not set up by the installer and updates"
if unshare -r true 2>/dev/null; then
  esp=$(mktemp -d)
  mkdir -p "$esp/EFI/kernora" "$esp/EFI/BOOT"
  for file in shimx64.efi grubx64.efi mmx64.efi fbx64.efi grub.cfg; do
    printf '%s\n' "$file" > "$esp/EFI/kernora/$file"
  done
  cp "$esp/EFI/kernora/grubx64.efi" "$esp/EFI/BOOT/BOOTX64.EFI"
  unshare -r "$package_root/data/grub/kernora-efi-fallback" "$esp" \
    && cmp -s "$esp/EFI/BOOT/BOOTX64.EFI" "$esp/EFI/kernora/shimx64.efi" \
    && cmp -s "$esp/EFI/BOOT/grubx64.efi" "$esp/EFI/kernora/grubx64.efi" \
    && cmp -s "$esp/EFI/BOOT/mmx64.efi" "$esp/EFI/kernora/mmx64.efi" \
    && cmp -s "$esp/EFI/BOOT/grub.cfg" "$esp/EFI/kernora/grub.cfg" \
    && [[ ! -e $esp/EFI/BOOT/fbx64.efi ]] \
    || fail "the EFI fallback helper does not install shim, GRUB and grub.cfg"
  printf 'new grub\n' > "$esp/EFI/kernora/grubx64.efi"
  unshare -r "$package_root/data/grub/kernora-efi-fallback" "$esp" \
    && cmp -s "$esp/EFI/BOOT/grubx64.efi" "$esp/EFI/kernora/grubx64.efi" \
    || fail "the EFI fallback helper does not follow a GRUB update"
  rm -rf "$esp/EFI/BOOT"
  mkdir -p "$esp/EFI/BOOT"
  printf 'other system\n' > "$esp/EFI/BOOT/BOOTX64.EFI"
  unshare -r "$package_root/data/grub/kernora-efi-fallback" "$esp" \
    && grep -Fxq 'other system' "$esp/EFI/BOOT/BOOTX64.EFI" \
    && [[ ! -e $esp/EFI/BOOT/grub.cfg ]] \
    || fail "the EFI fallback helper replaced another system's loader"
  rm -rf "$esp"
fi
! grep -qi 'ember' "$package_root/data/calamares/branding/kernora/branding.desc" \
  || fail "the installer still says Ember"
branding="$package_root/data/calamares/branding/kernora"
grep -Fxq 'windowExpanding: fullscreen' "$branding/branding.desc" \
  && grep -Fxq 'sidebar: none' "$branding/branding.desc" \
  && grep -Fxq 'navigation: none' "$branding/branding.desc" \
  && grep -Fq 'onClicked: ViewManager.quit()' "$branding/welcomeq.qml" \
  && grep -Fq 'model: config.unsatisfiedRequirements' "$branding/welcomeq.qml" \
  && grep -Fq 'onClicked: page.primaryAction ? page.primaryAction() : ViewManager.next()' "$branding/PixelPage.qml" \
  && grep -Fq 'Qt.callLater(presentation.refresh)' "$branding/show.qml" \
  && grep -Fq 'Global.insert("kernoraAvatar"' "$branding/usersq.qml" \
  && grep -Fq 'Global.insert("kernoraStyle", JSON.stringify({' "$branding/styleq.qml" \
  && grep -Fq 'handler.addAndActivateConnection(row.modelData.devicePath, row.modelData.specificPath, secret.text)' "$branding/wifiq.qml" \
  && grep -Fxq '  - notesqml@wifi' "$package_root/data/calamares/settings.conf" \
  && grep -Fxq '  - notesqml@style' "$package_root/data/calamares/settings.conf" \
  && grep -Fxq '  - kernorasetup' "$package_root/data/calamares/settings.conf" \
  && grep -Fxq 'prompt-install: false' "$package_root/data/calamares/settings.conf" \
  && grep -Fxq 'qmlFilename: wifiq' "$package_root/data/calamares/modules/notesqml-wifi.conf" \
  && grep -Fxq 'qmlFilename: styleq' "$package_root/data/calamares/modules/notesqml-style.conf" \
  && grep -Fxq 'generated/branding/symbols etc/calamares/branding/kernora' "$package_root/debian/kernora-calamares.install" \
  && grep -Fxq 'generated/branding/setupdata.js etc/calamares/branding/kernora' "$package_root/debian/kernora-calamares.install" \
  && ! grep -q 'org.kernora.system' "$branding/styleq.qml" \
  || fail "the installer is not the Pixel-style setup"
grep -Fq 'item.colour = Qt.binding(() => live.colour);' "$branding/styleq.qml" \
  && [[ $(grep -c '^                            colour: page.colour$\|^                colour: page.colour$' "$branding/styleq.qml") == 2 ]] \
  && [[ $(grep -lFx '    property string colour: M3.colour.replace(/-(spritz|vibrant|expressive)$/, "")' "$package_root"/data/wallpaper/*/contents/ui/Scene.qml | wc -l) \
    == $(ls "$package_root"/data/wallpaper/*/contents/ui/Scene.qml | wc -l) ]] \
  || fail "the style page previews do not show the chosen colour"
grep -Fq 'ConfigFile("kernora-setup-style", "Style").readEntry("wallpaper")' \
    "$package_root/data/look-and-feel/org.kernora.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" \
  && grep -Fq '"/usr/libexec/kernora-greeter-background", wallpaper, "", colour, mode' "$package_root/data/calamares/modules/kernorasetup/main.py" \
  || fail "the first desktop does not start in the style picked in setup"
grep -Fq 'if (!page.formatsChosen) {' "$branding/localeq.qml" \
  && grep -Fq 'page.formatsChosen = true;' "$branding/localeq.qml" \
  || fail "formats do not follow the chosen language"
grep -Fq 'onClicked: sheet.open()' "$branding/welcomeq.qml" \
  && grep -Fq 'AccessibilitySheet {' "$branding/welcomeq.qml" \
  && grep -Fq 'ViewManager.textScale = value / 10.5;' "$branding/AccessibilitySheet.qml" \
  && grep -Fq 'M3.motionOverride = setup.reduceMotion ? 0 : -1;' "$branding/SetupAccessibility.qml" \
  && grep -Fq 'M3.scaleOverride = setup.points / 10.5;' "$branding/SetupAccessibility.qml" \
  && grep -Fq 'SetupAccessibility {}' "$branding/PixelPage.qml" \
  && grep -Fq 'SetupAccessibility {}' "$branding/welcomeq.qml" \
  && grep -Fq 'SetupAccessibility {}' "$branding/show.qml" \
  && grep -Fq 'Global.insert("kernoraAccessibility", JSON.stringify({' "$branding/AccessibilitySheet.qml" \
  && grep -Fq 'running: !hello.still' "$branding/welcomeq.qml" \
  && grep -Fq 'ViewManager::setTextScale( qreal scale )' "$project_root/packages/derived/calamares/patches/kernora-pixel-setup.patch" \
  && grep -Fq '<name>AccessibilitySheet</name>' "$package_root/data/calamares/lang/calamares-kernora_ru.ts" \
  || fail "the Hello page has no accessibility button like on a Pixel"
splash_dir="$package_root/data/look-and-feel/org.kernora.desktop/contents/splash"
grep -Fq '"/kernora-first-login"' "$splash_dir/Splash.qml" \
  && grep -Fq 'source: "FirstLogin.qml"' "$splash_dir/Splash.qml" \
  && grep -Fq 'i18nd("kernora-ui", "Getting your desktop ready…")' "$splash_dir/FirstLogin.qml" \
  && grep -Fq 'msgid "Getting your desktop ready…"' "$package_root/data/shell/po/kernora-ui.ru.po" \
  && ! grep -q 'KSplash' "$package_root"/data/wallpaper/*/contents/ui/main.qml \
  && grep -Fxq 'data/session/kernora-first-login.service usr/lib/systemd/user' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'data/session/kernora-first-login usr/libexec' "$package_root/debian/kernora-desktop.install" \
  && grep -Fxq 'usr/lib/systemd/user/kernora-first-login.service usr/lib/systemd/user/plasma-workspace.target.wants/kernora-first-login.service' "$package_root/debian/kernora-desktop.links" \
  && grep -Fxq 'Before=plasma-plasmashell.service' "$package_root/data/session/kernora-first-login.service" \
  && grep -Fq "member='setStage'" "$package_root/data/session/kernora-first-login" \
  && grep -Fq 'ksplashqml "$theme"' "$package_root/data/session/kernora-first-login" \
  && grep -Fq 'Math.floor(Date.now() / 5000) % page.tips.length' "$splash_dir/FirstLogin.qml" \
  && [[ -x "$package_root/data/session/kernora-first-login" ]] && sh -n "$package_root/data/session/kernora-first-login" \
  && grep -Fq 'M3.scaleOverride = points > 10.5 ? points / 10.5 : 0;' "$splash_dir/Splash.qml" \
  && grep -Fq 'readonly property string mode: "%s"' "$package_root/data/greeter/kernora-splash-wallpaper" \
  || fail "the first login after setup has no loading screen until the desktop is drawn"
setup_data=$(mktemp -d)
for colour in kernora blue; do
  (cd "$package_root/tools" && KERNORA_COLOUR=$colour python3 gen-qml-tokens --palette "$setup_data/palettes/$colour.conf" >/dev/null)
done
python3 "$package_root/tools/gen-setup-data" "$setup_data/palettes" "$package_root/data/wallpaper" "$setup_data/setupdata.js" >/dev/null \
  && grep -q '"id": "blue"' "$setup_data/setupdata.js" \
  && grep -q '"id": "org.kernora.ribbon"' "$setup_data/setupdata.js" \
  && grep -q '"nameRu": "Лента"' "$setup_data/setupdata.js" \
  || fail "the setup style page gets no colours or live wallpapers"
rm -r "$setup_data"
for page in welcomeq AccessibilitySheet localeq keyboardq wifiq usersq styleq summaryq finishedq; do
  for symbol in $(grep -o 'symbol("[a-z_0-9]*")\|icon: "[a-z_0-9]*"\|symbol: "[a-z_0-9]*"' "$branding/$page.qml" | grep -o '"[a-z_0-9]*"' | tr -d '"'); do
    grep -Eq "SETUP_SYMBOLS = .*\\b$symbol\\b|^  .*\\b$symbol\\b" "$package_root/debian/rules" \
      || fail "the setup page $page uses the symbol $symbol, which the package does not install"
  done
done
python3 -I - "$package_root/data/calamares/modules/kernorasetup/main.py" <<'PY' || fail "the setup job does not write the new user's settings"
import os, sys, tempfile, types
sys.modules["libcalamares"] = types.SimpleNamespace(utils=types.SimpleNamespace(gettext_path=lambda: "", gettext_languages=lambda: []))
code = {}
exec(compile(open(sys.argv[1], encoding="utf-8").read(), sys.argv[1], "exec"), code)
with tempfile.TemporaryDirectory() as root:
    os.makedirs(os.path.join(root, "etc"))
    os.makedirs(os.path.join(root, "home/ann"))
    with open(os.path.join(root, "etc/passwd"), "w") as passwd:
        passwd.write("ann:x:%d:%d:Ann:/home/ann:/bin/bash\n" % (os.getuid(), os.getgid()))
    code["install_style"](root, "ann", {"wallpaper": "org.kernora.ribbon", "colour": "blue", "dark": False, "originalShapes": True})
    os.makedirs(os.path.join(root, "usr/share/kernora"))
    with open(os.path.join(root, "usr/share/kernora/whatsnew.json"), "w") as notes:
        notes.write('[{"id": "2026-11-19-1"}, {"id": "2026-11-16-2"}]')
    code["hide_welcome"](root, "ann")
    code["greeter_state"](root, "ann", "org.kernora.ribbon", "blue", "light")
    greeter = open(os.path.join(root, "home/ann/.local/state/kernora-update-notifierstaterc")).read()
    assert "plugin=org.kernora.ribbon" in greeter and "colour=blue" in greeter and "mode=light" in greeter and "stamp=0" in greeter, greeter
    config = os.path.join(root, "home/ann/.config")
    style = open(os.path.join(config, "kernora-setup-style")).read()
    assert "wallpaper=org.kernora.ribbon" in style and "colour=blue" in style and "dark=false" in style, style
    assert "originalShapes=true" in open(os.path.join(config, "kernorarc")).read()
    welcome = open(os.path.join(config, "kernora-welcomerc")).read()
    assert "ShowOnLogin=false" in welcome and "Seen=2026-11-19-1" in welcome, welcome
    os.remove(os.path.join(config, "kernora-setup-style"))
    code["install_style"](root, "ann", {"wallpaper": "org.kernora.shapes", "colour": "kernora", "dark": True})
    assert not os.path.exists(os.path.join(config, "kernora-setup-style"))
    code["install_accessibility"](root, "ann", {"fontSize": 13.5, "reduceMotion": True})
    globals_text = open(os.path.join(config, "kdeglobals")).read()
    assert "font=Google Sans Flex,13.5,-1,5,400," in globals_text and "toolBarFont=Google Sans Flex,12,-1,5,400," in globals_text, globals_text
    assert "activeFont=Google Sans Flex,13.5,-1,5,500," in globals_text and "AnimationDurationFactor=0" in globals_text, globals_text
    os.remove(os.path.join(config, "kdeglobals"))
    code["install_accessibility"](root, "ann", {"fontSize": 10.5, "reduceMotion": False})
    assert not os.path.exists(os.path.join(config, "kdeglobals"))
    code["mark_first_login"](root, "ann")
    assert "firstLogin=true" in open(os.path.join(config, "kernora-first-login")).read()
PY
grep -Fq 'avatar: root.user ? root.user.picture : ""' "$greeter_qml" \
  && ! grep -Fq '"file://" + root.user.picture' "$greeter_qml" \
  || fail "the login screen breaks the avatar url sddm already gives it"
tokens_out=$(mktemp)
python3 "$package_root/tools/gen-qml-tokens" "$tokens_out" >/dev/null
grep -Fq 'tokens.darkOverride !== null ? tokens.darkOverride : tokens.schemeDark' "$tokens_out" \
  && grep -Fq '"/kdeglobals"' "$tokens_out" && grep -Fq '"/kdedefaults/kdeglobals"' "$tokens_out" \
  || fail "M3 does not read light or dark from the colour scheme"
rm -f "$tokens_out"
helper="$package_root/data/greeter/kernora-greeter-background"
grep -Fq 'colour=%s' "$helper" && grep -Fq 'mode=%s' "$helper" || fail "the greeter helper does not record colour and mode"
plymouth_out=$(mktemp -d)
(cd "$package_root/tools" && python3 gen-plymouth-theme ../data/icons/kernora-logo.svg ../data/symbols "$plymouth_out") >/dev/null
[[ -s "$plymouth_out/wave-0.svg" && -s "$plymouth_out/wave-89.svg" && ! -e "$plymouth_out/bullet.svg" ]] \
  && grep -Fq 'waves[tick % wave_count]' "$plymouth_out/kernora.script" \
  || fail "the boot splash has no wavy indicator"
rm -rf "$plymouth_out"
grep -Fq 'generated/faces/*.png usr/share/kernora/faces' "$package_root/debian/kernora-desktop.install" \
  || fail "the Kernora face is not built in every colour"

grep -Fq 'data/android/pyclip.py usr/share/kernora/android/python' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq '"wl-copy", "--type", "text/plain;charset=utf-8"' "$android/pyclip.py" \
  && grep -Fq 'install --no-install-recommends waydroid wl-clipboard' "$android/kernora-android" \
  || fail "Android apps cannot share the clipboard with the desktop"
grep -Fq 'data/kwin-scripts/kernora-android-place usr/share/kwin/scripts' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq '"EnabledByDefault": true' "$package_root/data/kwin-scripts/kernora-android-place/metadata.json" \
  && grep -Fq 'window.frameGeometry = rect;' "$package_root/data/kwin-scripts/kernora-android-place/contents/code/main.js" \
  && grep -Fq 'window.output.devicePixelRatio' "$package_root/data/kwin-scripts/kernora-android-place/contents/code/main.js" \
  && ! grep -Fq 'Qt.' "$package_root/data/kwin-scripts/kernora-android-place/contents/code/main.js" \
  && grep -Fq 'window.keepAbove = true;' "$package_root/data/kwin-scripts/kernora-android-place/contents/code/main.js" \
  && grep -Fq '"org.kde.kwin.Scripting.start"' "$android/kernora-android-display" \
  || fail "Android windows that grow are not kept on the screen"
grep -Fq 'def asking_task()' "$android/kernora-android-windows" \
  && grep -Fq 'questions.ask(found[1], found[0])' "$android/kernora-android-windows" \
  && grep -Fq 'focus_task(self.task_id)' "$android/kernora-android-windows" \
  && grep -Fq 'if self.top_input_task() == task_id:' "$android/kernora-android-windows" \
  || fail "permission answers can reach the wrong Android window"
grep -Fq 'def warm_up(kind: str, stamp: str)' "$android/kernora-android-session" \
  && grep -Fq 'warm_up(done.get("kind", ""), stamp)' "$android/kernora-android-session" \
  && grep -Fq 'kernora-android-warming' "$android/kernora-android" \
  && grep -Fq 'def start_paths()' "$android/kernora-android-session" \
  || fail "Android is not warmed up after setup"
grep -Fq '(sleep 10; rm -f "$ready")' "$android/waydroid" \
  && grep -Fq 'RATE_WINDOW = 30' "$android/kernora-android-fetch" \
  && grep -Fq 'properties["persist.sys.locale"] = language' "$android/kernora-android-device" \
  && grep -Fq 'data-size' "$android/kernora-android" \
  && grep -Fq 'org.kernora.android.report' "$android/org.kernora.android.policy" \
  && grep -Fq 'data/android/kernora-android-report usr/libexec' "$package_root/debian/kernora-desktop.install" \
  || fail "an Android apps fix from 1.4.74 is missing"
grep -Fq 'loginMode=emptySession' "$package_root/data/xdg-ksmserverrc/ksmserverrc" \
  && grep -Fq 'data/xdg-ksmserverrc/ksmserverrc usr/share/kernora/xdg' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq 'touch /run/reboot-required' "$package_root/debian/kernora-desktop.postinst" \
  || fail "logging in or updating does not behave as Settings says"
PYTHONDONTWRITEBYTECODE=1 python3 -c 'import ast, sys; [ast.parse(open(path).read()) for path in sys.argv[1:]]' \
  "$android/kernora-android-session" "$android/kernora-android-windows" "$android/kernora-android-device" \
  "$android/kernora-android-display" "$android/kernora-android-fetch" "$android/pyclip.py" \
  || fail "an Android helper does not parse"

PYTHONDONTWRITEBYTECODE=1 python3 "$project_root/tests/locales/run.py" \
  || fail "locale restoration and installer preparation failed"

grep -Fxq 'PAD_SIDE = 20' "$package_root/tools/gen-aurorae-theme" \
  && grep -Fxq 'PAD_TOP = 20' "$package_root/tools/gen-aurorae-theme" \
  && grep -Fxq 'PAD_BOTTOM = 40' "$package_root/tools/gen-aurorae-theme" \
  && grep -Fxq '[Round-Corners]' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fxq 'UseNativeDecorationShadows=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fq 'Exclusions=org.kernora.appgroup,' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Eq '^Exclusions=.*,org\.kde\.polkit-kde-authentication-agent-1(,|$)' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fq 'drawing = file_tile(source, symbol, primary, folder) if tile else' "$package_root/tools/gen-icon-theme" \
  && ! grep -Fq 'False, "mimetypes"' "$package_root/tools/symbols_map.py" \
  || fail "window frame padding is not a multiple of 20 or the corner effect is not set up"

grep -Fxq 'TYPEFACES = {"md1": "Roboto", "md2": "Roboto", "md3": "Google Sans Flex"}' "$package_root/tools/kernora_design.py" \
  && grep -Fq 'readonly property string typeface: [{faces}][tokens.generationIndex]' "$package_root/tools/gen-qml-tokens" \
  && grep -Fq 'opsz\": {pick(style, 0, emphasized)}, \"ROND\": 98' "$package_root/tools/gen-qml-tokens" \
  && grep -Fq 'opsz\": {pick(style, 0)}, \"ROND\": 2 }' "$package_root/tools/gen-qml-tokens" \
  && grep -Fq 'weight = min(1000, weight + 100)' "$package_root/tools/kernora_design.py" \
  && grep -Fq 'role: "titleSmallEmphasized"' "$package_root/data/shell/m3/MTile.qml" \
  && grep -Fq 'role: modelInterface.titleRole' "$package_root/data/notifications/kernora/components/Summary.qml" \
  && grep -Fq 'M3.classic || timerState !== "" ? "bodyMedium" : "titleSmallEmphasized"' "$package_root/data/notifications/kernora/components/ModelInterface.qml" \
  && grep -Fq 'onFill ? contrastOnDark(M3.primary, modelInterface.colorizedFill, 4.5) : M3.primary' "$package_root/data/notifications/kernora/components/ActionContainer.qml" \
  && grep -Fq 'readonly property color colorizedFill: M3.classic ? M3.accent1_700 : M3.darkScheme.primaryContainer' "$package_root/data/notifications/kernora/components/ModelInterface.qml" \
  && [[ $(grep -c 'role: "labelLargeEmphasized"' "$package_root/data/shell/datetime/contents/ui/main.qml") == 2 ]] \
  && grep -Fq 'fonts-google-sans (>= 1.0)' "$package_root/debian/control" \
  && ! grep -Fq 'font.family: "Roboto"' "$package_root/data/sddm-theme/kernora/Main.qml" \
  && grep -Fq 'data/kconf_update/kernora-google-sans-flex.sh usr/share/kconf_update' "$package_root/debian/kernora-desktop.install" \
  && grep -Fq '=Google Sans Flex,' "$package_root/data/kconf_update/kernora-google-sans-flex.sh" \
  || fail "Google Sans Flex is not the Material 3 typeface everywhere"
grep -Fq 'LayerShell.Window.scope: "on-screen-display"' "$package_root/data/shell/shade/contents/ui/Glowbar.qml" \
  && grep -Fq 'Qt.WindowTransparentForInput' "$package_root/data/shell/shade/contents/ui/Glowbar.qml" \
  && grep -Fq 'glowbarComponent.createObject(null' "$package_root/data/shell/shade/contents/ui/main.qml" \
  && grep -Fq 'activeProfile === "power-saver"' "$package_root/data/shell/shade/contents/ui/sources/PowerSource.qml" \
  && grep -Fq 'powerSave: root.backend.powerSaver' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq ': !unknown && level <= Glyphs.criticalLevel ? "error"' "$package_root/data/shell/shade/contents/ui/UnifiedBattery.qml" \
  || fail "the battery has no Glowbar on plug-in or no saver and low states"
grep -Fq 'SPDX-FileCopyrightText: 2025 The Android Open Source Project' "$package_root/data/shell/shade/contents/ui/BatteryGlyphs.js" \
  && grep -Fq 'var criticalLevel = 20;' "$package_root/data/shell/shade/contents/ui/BatteryGlyphs.js" \
  && grep -Fq 'ctx.globalCompositeOperation = "destination-out";' "$package_root/data/shell/shade/contents/ui/UnifiedBattery.qml" \
  && grep -Fq 'Math.round(attributionWidth * 0.8)' "$package_root/data/shell/shade/contents/ui/UnifiedBattery.qml" \
  && grep -Fq 'color: "#162100"' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'easing.bezierCurve: [0.33, 0, 0, 1, 1, 1]' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'PauseAnimation { duration: 3000 }' "$package_root/data/shell/shade/contents/ui/StatusChip.qml" \
  && grep -Fq 'Files: data/shell/shade/contents/ui/BatteryGlyphs.js data/shell/shade/contents/ui/UnifiedBattery.qml' "$package_root/debian/copyright" \
  && [[ ! -e "$package_root/data/shell/shade/contents/ui/BatteryPill.qml" ]] \
  || fail "the status bar battery is not the Android 17 unified battery with the plug-in chip"

grep -Fq 'folder = context == "places" and fill and primary.startswith("folder")' "$package_root/tools/gen-icon-theme" \
  && grep -Fq '("folder", True, "places", ["folder", "inode-directory"]),' "$package_root/tools/symbols_map.py" \
  && grep -Fq '("download", False, "places", ["download"]),' "$package_root/tools/symbols_map.py" \
  && grep -Fq '"folder-symbolic", "folder-symbolic", "image-x-generic-symbolic"' "$package_root/data/explorer/OtherPreview.qml" \
  || fail "folder icons are not tiles or glyph users still get tiles"
grep -Fq '"translucent/dialogs/background.svg": dialog_background(DIALOG_FROSTED_OPACITY),' "$package_root/tools/gen-plasma-theme" \
  && grep -Fq 'SHARED = ("dialogs", "icons", "solid", "translucent", "widgets")' "$package_root/tools/gen-plasma-theme" \
  && grep -Fq 'frosted: root.blur !== null && root.blur.available' "$package_root/data/shell/shade/contents/ui/ShadeWindow.qml" \
  && grep -Fq 'readonly property bool frosted: blur !== null && blur.available' "$package_root/data/shell/launcher/contents/ui/DrawerScene.qml" \
  && grep -Fq 'blur: bouncer.backdropOpacity' "$package_root/data/lockscreen/LockScreen.qml" \
  && grep -Fxq 'BlurBackground=true' "$package_root/data/xdg-kwinrc/kwinrc" \
  || fail "blur is not where Android 16 has it"
grep -Fq 'blur.enabled = Qt.binding(() => root.visible && sheet.frost > 0);' "$package_root/data/shell/shade/contents/ui/ShadeWindow.qml" \
  && grep -Fq 'resting: root.controller.resting' "$package_root/data/shell/shade/contents/ui/ShadeWindow.qml" \
  && grep -Fq 'readonly property bool resting: rested && !dragActive && spring.target > 0.5' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'Math.abs(spring.value - 1) < 0.01 && Math.abs(spring.velocity) < 0.1' "$package_root/data/shell/shade/contents/ui/ShadeController.qml" \
  && grep -Fq 'property real frost: frosted && resting ? 1 : 0' "$package_root/data/shell/shade/contents/ui/ShadeSheet.qml" \
  && ! grep -Fq 'panel.sheet.stage(' "$package_root/data/shell/shade/contents/ui/QuickPanel.qml" \
  || fail "quick settings blur lags the moving sheet or its tiles drift"
grep -Fq 'return shape("panelShape", "square")' "$package_root/data/panel/kernora-panel-layout" \
  || fail "the layout migration keeps a rounded floating taskbar"
grep -Fxq 'startupfeedbackEnabled=false' "$package_root/data/xdg-kwinrc/kwinrc" \
  && grep -Fxq 'BusyCursor=false' "$package_root/data/xdg-klaunchrc/klaunchrc" \
  || fail "a starting app still puts its icon next to the pointer"
recents="$package_root/data/kwin-effects/kernorarecents/contents/ui"
grep -Fq 'return window.skipTaskbar && window.skipSwitcher && window.skipPager;' "$recents/main.qml" \
  && grep -Fq 'effect.unlisted(entry.model.window)' "$recents/main.qml" \
  && grep -Fq '!overview.recents.unlisted(item.window)' "$recents/DesktopOverview.qml" \
  || fail "Recents shows a notification that pops up as an empty window"

printf 'kernora-desktop source test: OK\n'
