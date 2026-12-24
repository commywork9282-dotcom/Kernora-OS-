// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "edid.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace kengine;

static std::vector<std::uint8_t> fromHex(const std::string &text)
{
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

static const std::string realHex =
    "00ffffffffffff004914341200000000"
    "2a180104a5301b7806ee91a3544c9926"
    "0f5054210800e1c0d1c0d100a940b300"
    "950081808140d25480a072382540e039"
    "5540e71211000018000000f7000a0040"
    "82002820000000000000000000fd0032"
    "7d1ea0ff010a202020202020000000fc"
    "0051454d55204d6f6e69746f720a01b0"
    "02030b00467d6560591f610000001000"
    "00000000000000000000000000000000"
    "10000000000000000000000000000000"
    "00001000000000000000000000000000"
    "00000000100000000000000000000000"
    "00000000000010000000000000000000"
    "00000000000000001000000000000000"
    "0000000000000000000000000000002f";

CASE("md5 of known blocks")
{
    const std::vector<std::uint8_t> nothing;
    CHECK(md5(nothing) == "d41d8cd98f00b204e9800998ecf8427e");
    const std::string abc = "abc";
    CHECK(md5(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(abc.data()), abc.size())) == "900150983cd24fb0d6963f7d28e17f72");
    const struct {
        std::string text;
        std::string sum;
    } known[] = {
        {std::string(55, 'a'), "ef1772b6dff9a122358552954ad0df65"},
        {std::string(56, 'a'), "3b0c8ac703f828b04c6c197006d17218"},
        {std::string(63, 'a'), "b06521f39153d618550606be297466d5"},
        {std::string(64, 'a'), "014842d480b571495a4a0363793f7367"},
        {std::string(65, 'a'), "c743a45e0d2e6a95cb859adae0248435"},
        {std::string(1000, 'a'), "cabe45dcc9ae5b66ba86600cca6b8ba8"},
    };
    for (const auto &entry : known) {
        CHECK(md5(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(entry.text.data()), entry.text.size())) == entry.sum);
    }
}

CASE("the real QEMU monitor")
{
    const std::vector<std::uint8_t> bytes = fromHex(realHex);
    CHECK(bytes.size() >= 128);
    CHECK(md5(bytes) == "8c6ca83f950ea28c799205ea5c534cfd");
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->maker == "RHT");
        CHECK(edid->identifier() == "RHT 4660 0 42 2014 0");
        CHECK(edid->model == "QEMU Monitor");

        CHECK(edid->serial == "");
        CHECK(edid->note == "RHT");

        CHECK(edid->millimetresWide == 487);
        CHECK(edid->millimetresHigh == 274);
        CHECK(edid->product == 4660);
        CHECK(edid->number == 0);
        CHECK(edid->week == 42);
        CHECK(edid->year == 2014);
        CHECK(edid->modelYear == 0);
    }
}


CASE("sha1 of known blocks")
{
    const struct {
        std::string text;
        std::string sum;
    } known[] = {
        {std::string(0, 'a'), "da39a3ee5e6b4b0d3255bfef95601890afd80709"},
        {std::string(1, 'a'), "86f7e437faa5a7fce15d1ddcb9eaeaea377667b8"},
        {std::string(55, 'a'), "c1c8bbdc22796e28c0e15163d20899b65621d65a"},
        {std::string(56, 'a'), "c2db330f6083854c99d4b5bfb6e8f29f201be699"},
        {std::string(63, 'a'), "03f09f5b158a7a8cdad920bddc29b81c18a551f5"},
        {std::string(64, 'a'), "0098ba824b5c16427bd7a1122a5a442a25ec644d"},
        {std::string(65, 'a'), "11655326c708d70319be2610e8a57d9a5b959d3b"},
        {std::string(1000, 'a'), "291e9a6c66994949b57ba5e650361e98fc36b1ba"},
    };
    for (const auto &entry : known) {
        const auto sum = sha1(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(entry.text.data()), entry.text.size()));
        CHECK(std::ranges::equal(sum, fromHex(entry.sum)));
    }
}

CASE("a screen has the code under which the settings know it")
{
    CHECK(screenCode("Virtual-1", "Virtual-1-QEMU Monitor", Edid::read(fromHex(realHex))) == "c59323a7-6c7c-5999-ba78-4b8c03a908f2");
    Edid edid;
    edid.maker = "GSM";
    edid.note = "LG-X";
    edid.serial = "0x0000002A";
    CHECK(screenCode("DP-2", "\u00c9cran 27", edid) == "16b79741-8a96-5f89-ad52-42f8d4c78716");
    CHECK(screenCode("HDMI-A-1", "HDMI-A-1-", std::nullopt) == "49354dfb-fd47-5e39-aa67-d616e3480634");
}

CASE("a screen without a name has another one")
{
    Edid edid;
    CHECK(modelOf("DP-2", std::nullopt, "unknown") == "DP-2-unknown");
    CHECK(modelOf("DP-2", edid, "unknown") == "DP-2-unknown");
    edid.serial = "S5";
    CHECK(modelOf("DP-2", edid, "unknown") == "S5");
    edid.model = "Panel";
    CHECK(modelOf("DP-2", edid, "unknown") == "Panel");
    edid.serial.clear();
    CHECK(modelOf("DP-2", edid, "unknown") == "DP-2-Panel");
}

CASE("header and length")
{
    const std::vector<std::uint8_t> bytes = fromHex(realHex);
    CHECK(!Edid::read(std::span<const std::uint8_t>(bytes.data(), 127)).has_value());
    std::vector<std::uint8_t> changed = bytes;
    changed[0] = 0x01;
    CHECK(!Edid::read(changed).has_value());
    changed = bytes;
    changed[7] = 0x01;
    CHECK(!Edid::read(changed).has_value());
}

CASE("maker is five bits per letter")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    const std::uint32_t code = (1u << 10) | (2u << 5) | 3u;
    bytes[8] = static_cast<std::uint8_t>(code >> 8);
    bytes[9] = static_cast<std::uint8_t>(code & 0xFF);
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->maker == "ABC");
    }
}

CASE("product and number are little endian")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[10] = 0x34;
    bytes[11] = 0x12;
    bytes[12] = 0x78;
    bytes[13] = 0x56;
    bytes[14] = 0x34;
    bytes[15] = 0x12;
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->product == 0x1234);
        CHECK(edid->number == 0x12345678);
    }
}

CASE("week, year and model year")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[16] = 0xFF;
    bytes[17] = 30;
    std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->week == 0);
        CHECK(edid->year == 0);
        CHECK(edid->modelYear == 2020);
    }
    bytes[16] = 55;
    bytes[17] = 20;
    edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->week == 0);
        CHECK(edid->year == 2010);
        CHECK(edid->modelYear == 0);
    }
    bytes[16] = 54;
    edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->week == 54);
        CHECK(edid->year == 2010);
    }
}

CASE("size from bytes when no timing fits")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    for (std::size_t at : {std::size_t{54}, std::size_t{72}, std::size_t{90}, std::size_t{108}}) {
        bytes[at] = 0;
        bytes[at + 1] = 0;
        bytes[at + 3] = 0x10;
    }
    bytes[21] = 53;
    bytes[22] = 30;
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->millimetresWide == 530);
        CHECK(edid->millimetresHigh == 300);
        CHECK(edid->model == "0x1234");
        CHECK(edid->serial == "");
        CHECK(edid->note == "RHT");
    }
}

CASE("size from the first matching timing")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[21] = 53;
    bytes[22] = 30;
    for (std::size_t i = 54; i < 72; ++i) {
        bytes[i] = 0;
    }
    bytes[57] = 0x10;
    const std::size_t at = 72;
    bytes[at] = 1;
    bytes[at + 1] = 0;
    bytes[at + 2] = 0x80;
    bytes[at + 4] = 0x70;
    bytes[at + 5] = 0x38;
    bytes[at + 7] = 0x40;
    bytes[at + 12] = 0xA0;
    bytes[at + 13] = 0x5A;
    bytes[at + 14] = 0x00;
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->millimetresWide == 160);
        CHECK(edid->millimetresHigh == 90);
    }
}

CASE("timing with wrong ratio is skipped")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[21] = 48;
    bytes[22] = 27;
    for (std::size_t i = 54; i < 72; ++i) {
        bytes[i] = 0;
    }
    bytes[57] = 0x10;
    bytes[72] = 1;
    bytes[73] = 0;
    bytes[74] = 0x80;
    bytes[76] = 0x70;
    bytes[77] = 0x38;
    bytes[79] = 0x40;
    bytes[84] = 0xA0;
    bytes[85] = 0x2D;
    bytes[86] = 0x00;
    std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->millimetresWide == 480);
        CHECK(edid->millimetresHigh == 270);
    }
    bytes[85] = 0x5A;
    edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->millimetresWide == 160);
        CHECK(edid->millimetresHigh == 90);
    }
}

CASE("descriptor text rules")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[72] = 0;
    bytes[73] = 0;
    bytes[74] = 0;
    bytes[75] = 0xFF;
    const std::string text = "  AB\x01" "CD\t\n";
    for (std::size_t i = 0; i < 13; ++i) {
        bytes[77 + i] = i < text.size() ? static_cast<std::uint8_t>(text[i]) : 0x20;
    }
    bytes[77 + 12] = 0x20;
    const std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->serial == "ABCD");
        CHECK(edid->model == "QEMU Monitor");
        CHECK(edid->note == "RHT");
    }
    bytes[77 + 4] = 0x0A;
    const std::optional<Edid> early = Edid::read(bytes);
    CHECK(early.has_value());
    if (early.has_value()) {
        CHECK(early->serial == "AB");
    }
    bytes[77] = 0x0A;
    const std::optional<Edid> blank = Edid::read(bytes);
    CHECK(blank.has_value());
    if (blank.has_value()) {
        CHECK(blank->serial == "");
    }
}

CASE("product and number text fallbacks")
{
    std::vector<std::uint8_t> bytes = fromHex(realHex);
    bytes[108] = 0;
    bytes[109] = 0;
    bytes[110] = 0;
    bytes[111] = 0x10;
    bytes[10] = 0x78;
    bytes[11] = 0x56;
    bytes[12] = 0x78;
    bytes[13] = 0x56;
    bytes[14] = 0x34;
    bytes[15] = 0x12;
    std::optional<Edid> edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->model == "0x5678");
        CHECK(edid->serial == "0x12345678");
    }
    bytes[10] = 0;
    bytes[11] = 0;
    bytes[12] = 0;
    bytes[13] = 0;
    bytes[14] = 0;
    bytes[15] = 0;
    edid = Edid::read(bytes);
    CHECK(edid.has_value());
    if (edid.has_value()) {
        CHECK(edid->model == "");
        CHECK(edid->serial == "");
    }
}

CASE("vendor reads the PNP id list")
{
    const std::optional<Edid> edid = Edid::read(fromHex(realHex));
    CHECK(edid.has_value());
    if (!edid.has_value()) {
        return;
    }
    std::istringstream list("AAA\tFirst\nRHT\t  Red Hat, Inc.  \nBBB\tOther\n");
    CHECK(edid->vendor(list) == "Red Hat, Inc.");
    std::istringstream empty("AAA\tFirst\n");
    CHECK(edid->vendor(empty) == "RHT");
    std::istringstream wrong("RHT Red Hat\n");
    CHECK(edid->vendor(wrong) == "RHT");
}

CASE("20000 random blocks never crash")
{
    std::mt19937 rng(0xed1d2026u);
    const std::array<std::uint8_t, 8> header{0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    auto printable = [](const std::string &text) {
        for (const unsigned char c : text) {
            if (c < 0x20 || c > 0x7E) {
                return false;
            }
        }
        return true;
    };
    for (int block = 0; block < 20000; ++block) {
        const std::size_t length = rng() % 301;
        std::vector<std::uint8_t> bytes(length);
        for (std::uint8_t &byte : bytes) {
            byte = static_cast<std::uint8_t>(rng() & 0xFF);
        }
        if ((block % 2) == 0) {
            for (std::size_t i = 0; i < header.size() && i < length; ++i) {
                bytes[i] = header[i];
            }
        }
        const std::optional<Edid> edid = Edid::read(bytes);
        if (edid.has_value()) {
            CHECK(printable(edid->maker));
            CHECK(printable(edid->note));
            CHECK(printable(edid->model));
            CHECK(printable(edid->serial));
            CHECK(edid->millimetresWide >= 0);
            CHECK(edid->millimetresHigh >= 0);
            CHECK(edid->maker.size() == 3);
            CHECK(printable(edid->identifier()));
            std::istringstream list("RHT\tRed Hat, Inc.\n");
            CHECK(printable(edid->vendor(list)));
        }
        CHECK(md5(bytes).size() == 32);
    }
}

CHECK_MAIN
