// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "habits.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <unistd.h>
#include <vector>

using namespace kengine;

namespace
{
std::string writeTemp(const std::string &name, const std::string &content)
{
    const auto file = std::filesystem::temp_directory_path() / ("kengine-habits-" + std::to_string(getpid()) + "-" + name);
    std::ofstream(file, std::ios::binary) << content;
    return file.string();
}

Settings readFile(const std::string &content)
{
    const std::string file = writeTemp("a", content);
    const Settings settings = Settings::read({file});
    std::filesystem::remove(file);
    return settings;
}

const std::vector<std::string> flagKeys{"Enabled", "LeftHanded", "NaturalScroll", "TapToClick", "TapAndDrag", "TapDragLock",
                                         "MiddleButtonEmulation", "LmrTapButtonMap", "DisableWhileTyping", "DisableEventsOnExternalMouse"};
const std::vector<std::string> numberKeys{"PointerAcceleration", "PointerAccelerationProfile", "ScrollMethod", "ScrollButton",
                                          "ClickMethod", "ScrollFactor", "MapToWorkspace", "Orientation", "TabletToolPressureRangeMin",
                                       "TabletToolPressureRangeMax", "OutputName", "OutputArea", "InputArea", "CalibrationMatrix",
                                       "TabletToolPressureCurve"};
const std::vector<std::string> allKeys{"Enabled", "LeftHanded", "NaturalScroll", "TapToClick", "TapAndDrag", "TapDragLock",
                                       "MiddleButtonEmulation", "LmrTapButtonMap", "DisableWhileTyping", "DisableEventsOnExternalMouse",
                                       "PointerAcceleration", "PointerAccelerationProfile", "ScrollMethod", "ScrollButton",
                                       "ClickMethod", "ScrollFactor"};

void checkInRange(const DeviceHabits &device)
{
    if (device.acceleration) {
        CHECK(*device.acceleration >= -1 && *device.acceleration <= 1);
    }
    if (device.accelerationProfile) {
        CHECK(*device.accelerationProfile >= 1 && *device.accelerationProfile <= 2);
    }
    if (device.scrollMethod) {
        const uint32_t method = *device.scrollMethod;
        CHECK(method == 0 || method == 1 || method == 2 || method == 4);
    }
    if (device.scrollButton) {
        CHECK(*device.scrollButton >= 1 && *device.scrollButton <= 0xffff);
    }
    if (device.clickMethod) {
        CHECK(*device.clickMethod <= 2);
    }
    CHECK(device.scrollFactor > 0 && device.scrollFactor <= 100);
    CHECK(!device.orientation || *device.orientation <= 2 || *device.orientation == 4 || *device.orientation == 8);
    CHECK(!device.pressureMin || (*device.pressureMin >= 0 && *device.pressureMin <= 1));
    CHECK(!device.pressureMax || (*device.pressureMax >= 0 && *device.pressureMax <= 1));
    for (size_t index = 0; index < device.texts.size(); ++index) {
        CHECK(!device.texts[index] || validDeviceText(static_cast<DeviceText>(index), *device.texts[index]));
    }
}

std::string randomValue(std::mt19937 &generator)
{
    static const std::vector<std::string> pool{"true", "false", "1", "0", "yes", "no", "on", "off", "TRUE", "Off", "-1", "0.5",
                                               "2", "4", "100", "101", "0.001", "abc", "1e400", "nan", "inf", "-0", "3.5",
                                               " 1", "1 ", "", "65535", "65536", "\x01", "~", "1e2", "0,0,1,1", "0,0;1,1;", "0,0,0.5,nan",
                                               "1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1", "8", "eDP-1"};
    std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
    return pool[pick(generator)];
}
}

CASE("keyboard layout reads the usual model, layouts and variants")
{
    const Settings layout = readFile("[Layout]\nModel=pc105\nLayoutList=de,us\nVariantList=nodeadkeys,\n");
    const KeyboardHabits habits = KeyboardHabits::read(layout, Settings{});
    CHECK(habits.model == "pc105");
    CHECK(habits.layouts == "de,us");
    CHECK(habits.variants == "nodeadkeys,");
    CHECK(!habits.options);
    CHECK(habits.delay == 600);
    CHECK(habits.rate == 25);
    CHECK(!habits.numLock);
}

CASE("keyboard defaults come from empty settings")
{
    const KeyboardHabits habits = KeyboardHabits::read(Settings{}, Settings{});
    CHECK(habits.model == "pc104");
    CHECK(habits.layouts.empty());
    CHECK(habits.variants.empty());
    CHECK(!habits.options);
    CHECK(habits.delay == 600);
    CHECK(habits.rate == 25);
    CHECK(!habits.numLock);
}

CASE("keyboard options need the reset flag")
{
    const Settings without = readFile("[Layout]\nOptions=ctrl:swapcaps\n");
    CHECK(!KeyboardHabits::read(without, Settings{}).options);
    const Settings reset = readFile("[Layout]\nResetOldOptions=true\nOptions=ctrl:swapcaps\n");
    CHECK(KeyboardHabits::read(reset, Settings{}).options == "ctrl:swapcaps");
    const Settings empty = readFile("[Layout]\nResetOldOptions=true\nOptions=\n");
    CHECK(KeyboardHabits::read(empty, Settings{}).options == "");
}

CASE("keyboard repeat delay and rate are read from the keyboard group")
{
    const Settings input = readFile("[Keyboard]\nRepeatDelay=300\nRepeatRate=12.2\n");
    KeyboardHabits habits = KeyboardHabits::read(Settings{}, input);
    CHECK(habits.delay == 300);
    CHECK(habits.rate == 13);
    const Settings low = readFile("[Keyboard]\nRepeatDelay=0\nRepeatRate=-1\n");
    habits = KeyboardHabits::read(Settings{}, low);
    CHECK(habits.delay == 600);
    CHECK(habits.rate == 25);
    const Settings high = readFile("[Keyboard]\nRepeatDelay=10001\nRepeatRate=1000.1\n");
    habits = KeyboardHabits::read(Settings{}, high);
    CHECK(habits.delay == 600);
    CHECK(habits.rate == 25);
    const Settings max = readFile("[Keyboard]\nRepeatDelay=10000\nRepeatRate=1000\n");
    habits = KeyboardHabits::read(Settings{}, max);
    CHECK(habits.delay == 10000);
    CHECK(habits.rate == 1000);
    const Settings zero = readFile("[Keyboard]\nRepeatDelay=1\nRepeatRate=0\n");
    habits = KeyboardHabits::read(Settings{}, zero);
    CHECK(habits.delay == 1);
    CHECK(habits.rate == 0);
    const Settings nonsense = readFile("[Keyboard]\nRepeatDelay=ten\nRepeatRate=fast\n");
    habits = KeyboardHabits::read(Settings{}, nonsense);
    CHECK(habits.delay == 600);
    CHECK(habits.rate == 25);
}

CASE("key repeat type sets rate zero when it is neither repeat nor accent")
{
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nKeyRepeat=accent\n")).rate == 25);
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nKeyRepeat=repeat\n")).rate == 25);
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nKeyRepeat=none\n")).rate == 0);
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nKeyRepeat=\n")).rate == 0);
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nKeyRepeat=REPEAT\n")).rate == 0);
}

CASE("num lock uses 0 for on and 1 for off")
{
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nNumLock=0\n")).numLock == true);
    CHECK(KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nNumLock=1\n")).numLock == false);
    CHECK(!KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nNumLock=2\n")).numLock);
    CHECK(!KeyboardHabits::read(Settings{}, readFile("[Keyboard]\nNumLock=yes\n")).numLock);
}

CASE("nothing set for a device leaves every value unset")
{
    const DeviceHabits device = DeviceHabits::read(Settings{}, uint32_t{DevicePointer | DeviceTouchpad}, 1739, 52619, "SYNA8004:00 06CB:CD8B Touchpad");
    CHECK(!device.enabled && !device.leftHanded && !device.naturalScroll && !device.tapToClick && !device.tapAndDrag);
    CHECK(!device.tapDragLock && !device.middleEmulation && !device.leftMiddleRightTap && !device.disableWhileTyping);
    CHECK(!device.disableWithMouse && !device.acceleration && !device.accelerationProfile && !device.scrollMethod);
    CHECK(!device.scrollButton && !device.clickMethod);
    CHECK(device.scrollFactor == 1);
}

CASE("the own group of a device is found by numbers and name")
{
    const std::string content = "[Libinput][1739][52619][Logitech G502 / HERO]\nEnabled=false\nNaturalScroll=yes\nPointerAcceleration=0.25\n";
    const Settings input = readFile(content);
    const DeviceHabits mouse = DeviceHabits::read(input, DevicePointer, 1739, 52619, "Logitech G502 / HERO");
    CHECK(mouse.enabled == false);
    CHECK(mouse.naturalScroll == true);
    CHECK(mouse.acceleration && *mouse.acceleration == 0.25);
    CHECK(!mouse.tapToClick);
    const DeviceHabits other = DeviceHabits::read(input, DeviceTouch, 1739, 52619, "Logitech G502 / HERO");
    CHECK(other.enabled == false);
}

CASE("a device wins over the usual values key by key")
{
    const std::string content = "[Libinput][Defaults][Touchpad]\nEnabled=false\nNaturalScroll=false\nTapToClick=true\n"
                                "PointerAccelerationProfile=1\nScrollMethod=2\nScrollFactor=2\n"
                                "[Libinput][100][200][Touchpad]\nTapToClick=false\nPointerAccelerationProfile=2\nScrollFactor=4\n";
    const Settings input = readFile(content);
    const DeviceHabits device = DeviceHabits::read(input, uint32_t{DevicePointer | DeviceTouchpad}, 100, 200, "Touchpad");
    CHECK(device.enabled == false);
    CHECK(device.naturalScroll == false);
    CHECK(device.tapToClick == false);
    CHECK(device.accelerationProfile == 2);
    CHECK(device.scrollMethod == 2);
    CHECK(device.scrollFactor == 4);
}

CASE("defaults depend on the kind of device and do not mix")
{
    const std::string content = "[Libinput][Defaults][Keyboard]\nEnabled=false\nDisableWhileTyping=yes\n"
                                "[Libinput][Defaults][Touchpad]\nTapToClick=true\n"
                                "[Libinput][Defaults][Pointer]\nScrollButton=2\n"
                                "[Libinput][Defaults]\nMiddleButtonEmulation=true\n";
    const Settings input = readFile(content);
    const DeviceHabits keyboard = DeviceHabits::read(input, uint32_t{DeviceKeyboard | DeviceAlphaKeyboard}, 1, 2, "kbd");
    CHECK(keyboard.enabled == false);
    CHECK(keyboard.disableWhileTyping == true);
    CHECK(!keyboard.tapToClick);
    CHECK(!keyboard.scrollButton);
    CHECK(!keyboard.middleEmulation);
    const DeviceHabits touchpad = DeviceHabits::read(input, uint32_t{DevicePointer | DeviceTouchpad}, 1, 2, "tp");
    CHECK(touchpad.tapToClick == true);
    CHECK(!touchpad.enabled);
    CHECK(!touchpad.scrollButton);
    CHECK(!touchpad.middleEmulation);
    const DeviceHabits pointer = DeviceHabits::read(input, DevicePointer, 1, 2, "ptr");
    CHECK(pointer.scrollButton == 2);
    CHECK(!pointer.tapToClick);
    CHECK(!pointer.enabled);
    const DeviceHabits other = DeviceHabits::read(input, DeviceTouch, 1, 2, "oth");
    CHECK(other.middleEmulation == true);
    CHECK(!other.enabled);
    CHECK(!other.tapToClick);
    CHECK(!other.scrollButton);
}

CASE("a kind group that is there keeps the plain defaults out, whatever it holds")
{
    const std::string plain = "[Libinput][Defaults]\nEnabled=true\nTapToClick=false\n";
    const uint32_t touchpad = DevicePointer | DeviceTouchpad;
    CHECK(DeviceHabits::read(readFile(plain), touchpad, 1, 2, "tp").tapToClick == false);
    const DeviceHabits device = DeviceHabits::read(readFile("[Libinput][Defaults][Touchpad]\nNotAKey=1\n" + plain), touchpad, 1, 2, "tp");
    CHECK(!device.enabled && !device.tapToClick);
}

CASE("a keyboard with a pointer takes the defaults of keyboards, and those of pointers if there are none")
{
    const uint32_t both = DeviceKeyboard | DeviceAlphaKeyboard | DevicePointer;
    const std::string pointer = "[Libinput][Defaults][Pointer]\nLeftHanded=true\n";
    CHECK(DeviceHabits::read(readFile(pointer), both, 1, 2, "both").leftHanded == true);
    CHECK(DeviceHabits::read(readFile(pointer + "[Libinput][Defaults][Keyboard]\nLeftHanded=false\n"), both, 1, 2, "both").leftHanded == false);
    CHECK(DeviceHabits::usual(readFile(pointer), both).leftHanded == true);
}

CASE("the usual values leave out what the device has of its own")
{
    const Settings input = readFile("[Libinput][Defaults]\nOrientation=2\nMapToWorkspace=true\nOutputName=DP-1\nTabletToolPressureRangeMin=0.5\n"
                                    "[Libinput][1][2][Pen]\nOrientation=8\nOutputArea=0,0,0.5,1\n");
    const DeviceHabits own = DeviceHabits::read(input, DeviceTabletTool, 1, 2, "Pen");
    CHECK(own.orientation == 8u && own.mapToWorkspace == true);
    CHECK(own.texts[static_cast<size_t>(DeviceText::OutputArea)] == "0,0,0.5,1");
    CHECK(!own.texts[static_cast<size_t>(DeviceText::OutputName)] && !own.pressureMin);
    const DeviceHabits usual = DeviceHabits::usual(input, DeviceTabletTool);
    CHECK(usual.orientation == 2u && usual.mapToWorkspace == true);
    CHECK(!usual.texts[static_cast<size_t>(DeviceText::OutputArea)] && !usual.texts[static_cast<size_t>(DeviceText::OutputName)] && !usual.pressureMin);
}

CASE("areas, matrices and curves are read whole or not at all")
{
    CHECK((deviceArea("0.25,0,0.5,1") == Rect{0.25f, 0, 0.5f, 1}));
    for (const char *text : {"", "0,0,1", "0,0,1,1,1", "0,0,1,", "0,0,-1,1", "0,0,nan,1", "0,0,inf,1", "a,b,c,d", "0,0,1,2000", " 0,0,1,1"}) {
        CHECK(!deviceArea(text) && !validDeviceText(DeviceText::OutputArea, text));
    }
    const auto matrix = Calibration::from("0.5,0.1,0.25,9,0,2,-0.25,9,9,9,9,9,9,9,9,9");
    CHECK((matrix && matrix->cells == std::array<float, 6>{0.5f, 0.1f, 0.25f, 0, 2, -0.25f}));
    CHECK(matrix->text() == "0.5,0.1,0.25,0,0,2,-0.25,0,0,0,1,0,0,0,0,1");
    CHECK(Calibration::from(matrix->text()) == matrix);
    CHECK(!Calibration::from("1,0,0,0,1,0") && !Calibration::from("1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,x"));
    CHECK((PressureCurve::from("0.5,0;1,0.5;") == PressureCurve{0.5, 0, 1, 0.5}));
    CHECK((PressureCurve::from("0,0.5;0.5,1;0.9,0.9;") == PressureCurve{0, 0.5, 0.5, 1}));
    CHECK((PressureCurve::from("-3,0;1,7") == PressureCurve{0, 0, 1, 1}));
    for (const char *text : {"", "junk", "0,0", "0,0;", "0,0;1", "0,0;1,b;"}) {
        CHECK(!PressureCurve::from(text) && !validDeviceText(DeviceText::PressureCurve, text));
    }
    CHECK(validDeviceText(DeviceText::OutputName, "") && validDeviceText(DeviceText::OutputName, "HDMI-A-1"));
    CHECK(!validDeviceText(DeviceText::OutputName, "a\nb") && !validDeviceText(DeviceText::OutputName, std::string(257, 'a')));
    CHECK(!validDeviceText(DeviceText::Count, ""));
}

CASE("a turned device turns before its matrix")
{
    const auto put = [](const Calibration &by, Point at) { return Point{by.cells[0] * at.x + by.cells[1] * at.y + by.cells[2], by.cells[3] * at.x + by.cells[4] * at.y + by.cells[5]}; };
    const auto near = [](Point one, Point two) { return std::abs(one.x - two.x) < 1e-6f && std::abs(one.y - two.y) < 1e-6f; };
    const Calibration plain;
    CHECK(plain.turned(0) == plain && plain.turned(2) == plain);
    CHECK(near(put(plain.turned(1), {0.25f, 0.1f}), {0.9f, 0.25f}));
    CHECK(near(put(plain.turned(4), {0.25f, 0.1f}), {0.1f, 0.75f}));
    CHECK(near(put(plain.turned(8), {0.25f, 0.1f}), {0.75f, 0.9f}));
    const Calibration half{{0.5f, 0, 0, 0, 1, 0}};
    CHECK(near(put(half.turned(8), {0.25f, 0.1f}), {0.375f, 0.9f}));
    CHECK(near(put(half.turned(1), {0.25f, 0.1f}), {0.45f, 0.25f}));
}

CASE("the pressure of a pen follows the curve KWin draws")
{
    const auto near = [](double one, double two) { return std::abs(one - two) < 0.0006; };
    CHECK(near(PressureCurve{}.at(0.495), 0.495) && near(PressureCurve{}.at(0), 0) && near(PressureCurve{}.at(1), 1));
    const PressureCurve soft{0.5, 0, 1, 0.5};
    CHECK(near(soft.at(0.2425), 0.0376) && near(soft.at(0.4949), 0.1566) && near(soft.at(0.7475), 0.3772));
    CHECK(near(PressureCurve{0, 0.5, 0.5, 1}.at(0.4949), 0.8368));
    CHECK((PressureCurve{0, 1, 0, 1}.at(5) == 1));
}

CASE("a number told as a float comes back as it was written")
{
    for (const double value : {0.2, 0.35, -0.1, 1.0, 0.0, 66.6667}) {
        CHECK(decimal(static_cast<float>(value)) == value);
    }
}

CASE("the settings of a device take only what they can hold")
{
    const DeviceProperty property{0, 0, 1};
    for (const float value : {0.0f, 1.0f, 2.0f, 4.0f, 8.0f}) {
        CHECK(property.accepts(DeviceSetting::Orientation, value));
    }
    for (const float value : {-1.0f, 3.0f, 5.0f, 16.0f, 1.5f, 1e20f}) {
        CHECK(!property.accepts(DeviceSetting::Orientation, value));
    }
    CHECK(property.accepts(DeviceSetting::PressureMin, 0.3f) && !property.accepts(DeviceSetting::PressureMin, 1.1f) && !property.accepts(DeviceSetting::PressureMax, -0.1f));
    CHECK(property.accepts(DeviceSetting::MapToWorkspace, 1) && !property.accepts(DeviceSetting::MapToWorkspace, 2));
}

CASE("flags accept eight words in any case and reject the rest")
{
    for (const char *word : {"true", "TRUE", "1", "yes", "Yes", "on", "ON", "false", "FALSE", "0", "no", "No", "off", "OFF"}) {
        const Settings input = readFile(std::string("[Libinput][Defaults]\nEnabled=") + word + "\n");
        const DeviceHabits device = DeviceHabits::read(input, DeviceTouch, 0, 0, "");
        const std::string text = word;
        const bool wanted = text == "true" || text == "TRUE" || text == "1" || text == "yes" || text == "Yes" || text == "on" || text == "ON";
        CHECK(device.enabled == wanted);
    }
    for (const char *word : {"maybe", "2", "y", "n"}) {
        const Settings input = readFile(std::string("[Libinput][Defaults]\nEnabled=") + word + "\n");
        const DeviceHabits device = DeviceHabits::read(input, DeviceTouch, 0, 0, "");
        CHECK(!device.enabled);
    }
}

CASE("flags map to the fields in struct order")
{
    const std::string content = "[Libinput][Defaults]\nEnabled=true\nLeftHanded=yes\nNaturalScroll=on\nTapToClick=1\nTapAndDrag=true\n"
                                "TapDragLock=yes\nMiddleButtonEmulation=on\nLmrTapButtonMap=true\nDisableWhileTyping=yes\n"
                                "DisableEventsOnExternalMouse=on\n";
    const DeviceHabits device = DeviceHabits::read(readFile(content), DeviceTouch, 0, 0, "");
    CHECK(device.enabled == true);
    CHECK(device.leftHanded == true);
    CHECK(device.naturalScroll == true);
    CHECK(device.tapToClick == true);
    CHECK(device.tapAndDrag == true);
    CHECK(device.tapDragLock == true);
    CHECK(device.middleEmulation == true);
    CHECK(device.leftMiddleRightTap == true);
    CHECK(device.disableWhileTyping == true);
    CHECK(device.disableWithMouse == true);
}

CASE("numbers count only in their range")
{
    struct Value {
        const char *text;
        bool valid;
    };
    struct Range {
        const char *key;
        const std::vector<Value> values;
    };
    const std::vector<Range> ranges{
        {"PointerAcceleration", {{"-1", true}, {"0", true}, {"1", true}, {"0.5", true}, {"2", false}, {"1.1", false}, {"nan", false}, {"inf", false}, {"0.5x", false}}},
        {"PointerAccelerationProfile", {{"1", true}, {"2", true}, {"0", false}, {"3", false}, {"1.5", false}}},
        {"ScrollMethod", {{"0", true}, {"1", true}, {"2", true}, {"4", true}, {"3", false}, {"5", false}, {"6", false}}},
        {"ScrollButton", {{"1", true}, {"65535", true}, {"0", false}, {"65536", false}, {"70000", false}}},
        {"ClickMethod", {{"0", true}, {"1", true}, {"2", true}, {"3", false}, {"4", false}}},
        {"ScrollFactor", {{"0.01", true}, {"100", true}, {"0", false}, {"-1", false}, {"100.1", false}, {"nan", false}, {"inf", false}, {"", false}}},
    };
    for (const Range &range : ranges) {
        for (const auto &[text, valid] : range.values) {
            const Settings input = readFile(std::string("[Libinput][Defaults]\n") + range.key + "=" + text + "\n");
            const DeviceHabits device = DeviceHabits::read(input, DeviceTouch, 0, 0, "");
            const std::string key = range.key;
            const bool has = key == "PointerAcceleration"       ? device.acceleration.has_value()
                             : key == "PointerAccelerationProfile" ? device.accelerationProfile.has_value()
                             : key == "ScrollMethod"             ? device.scrollMethod.has_value()
                             : key == "ScrollButton"             ? device.scrollButton.has_value()
                             : key == "ClickMethod"              ? device.clickMethod.has_value()
                                                                 : (device.scrollFactor != 1);
            CHECK(has == valid);
            checkInRange(device);
        }
    }
}

CASE("nonsense in every key leaves the usual values")
{
    const std::string content = "[Libinput][Defaults]\nEnabled=maybe\nLeftHanded=2\nNaturalScroll=nope\nTapToClick=x\nTapAndDrag=\n"
                                "TapDragLock=-1\nMiddleButtonEmulation=si\nLmrTapButtonMap=oui\nDisableWhileTyping=all\n"
                                "DisableEventsOnExternalMouse=none\nPointerAcceleration=fast\nPointerAccelerationProfile=9\n"
                                "ScrollMethod=3\nScrollButton=0\nClickMethod=7\nScrollFactor=0\n";
    const DeviceHabits device = DeviceHabits::read(readFile(content), uint32_t{DevicePointer | DeviceTouchpad}, 0, 0, "x");
    CHECK(!device.enabled && !device.leftHanded && !device.naturalScroll && !device.tapToClick && !device.tapAndDrag);
    CHECK(!device.tapDragLock && !device.middleEmulation && !device.leftMiddleRightTap && !device.disableWhileTyping);
    CHECK(!device.disableWithMouse && !device.acceleration && !device.accelerationProfile && !device.scrollMethod);
    CHECK(!device.scrollButton && !device.clickMethod);
    CHECK(device.scrollFactor == 1);
}

CASE("nonsense in the own group counts as missing")
{
    const std::string content = "[Libinput][10][20][Mouse]\nLeftHanded=garbage\nScrollFactor=0\n";
    const Settings input = readFile(content);
    const DeviceHabits device = DeviceHabits::read(input, DeviceTouch, 10, 20, "Mouse");
    CHECK(!device.leftHanded);
    CHECK(device.scrollFactor == 1);
}

CASE("a real touchpad file is read")
{
    const std::string content =
        "[Libinput][1739][52619][SYNA8004:00 06CB:CD8B Touchpad]\nEnabled=1\nTapToClick=1\nNaturalScroll=0\n"
        "PointerAcceleration=0.3\nPointerAccelerationProfile=2\nScrollMethod=1\nScrollFactor=1.5\nClickMethod=2\n"
        "DisableWhileTyping=yes\n[Libinput][Defaults][Touchpad]\nTapToClick=false\nMiddleButtonEmulation=true\n";
    const Settings input = readFile(content);
    const DeviceHabits device = DeviceHabits::read(input, uint32_t{DevicePointer | DeviceTouchpad}, 1739, 52619, "SYNA8004:00 06CB:CD8B Touchpad");
    CHECK(device.enabled == true);
    CHECK(device.tapToClick == true);
    CHECK(device.naturalScroll == false);
    CHECK(device.acceleration && *device.acceleration == 0.3);
    CHECK(device.accelerationProfile == 2);
    CHECK(device.scrollMethod == 1);
    CHECK(device.scrollFactor == 1.5);
    CHECK(device.clickMethod == 2);
    CHECK(device.disableWhileTyping == true);
    CHECK(device.middleEmulation == true);
}

CASE("five thousand random files keep every value in range")
{
    std::mt19937 generator(0x5eed1234);
    std::uniform_int_distribution<uint32_t> u32(0, 0xffff);
    std::uniform_int_distribution<int> kindPick(0, 3);
    std::uniform_int_distribution<int> lineCount(0, 24);
    std::uniform_int_distribution<std::size_t> keyPick(0, allKeys.size() - 1);
    std::uniform_int_distribution<int> groupPick(0, 4);
    for (int file = 0; file < 5000; ++file) {
        const uint32_t kind = std::array<uint32_t, 4>{DeviceAlphaKeyboard, DeviceTouchpad | DevicePointer, DevicePointer, DeviceTouch}[kindPick(generator)];
        const uint32_t vendor = u32(generator);
        const uint32_t product = u32(generator);
        const std::string name = "Device " + std::to_string(vendor);
        const std::vector<std::string> groups{"Libinput][" + std::to_string(vendor) + "][" + std::to_string(product) + "][" + name,
                                              "Libinput][Defaults][Keyboard", "Libinput][Defaults][Touchpad",
                                              "Libinput][Defaults][Pointer", "Libinput][Defaults"};
        std::string content;
        int current = -1;
        const int lines = lineCount(generator);
        for (int i = 0; i < lines; ++i) {
            if (groupPick(generator) == 0 || current < 0) {
                current = groupPick(generator);
                content += "[" + groups[current] + "]\n";
            }
            content += allKeys[keyPick(generator)] + "=" + randomValue(generator) + "\n";
        }
        const Settings input = readFile(content);
        const DeviceHabits device = DeviceHabits::read(input, kind, vendor, product, name);
        checkInRange(device);
    }
}

CHECK_MAIN
