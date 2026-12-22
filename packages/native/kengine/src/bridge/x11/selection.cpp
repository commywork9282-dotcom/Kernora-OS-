// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "selection.h"

#include "../bridge.h"
#include "../seat.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xcb/xfixes.h>

namespace bridge::x11
{
namespace
{
constexpr size_t mostTransfers = 32;
constexpr size_t chunk = 65536;
constexpr size_t largestProperty = 4 * 1024 * 1024;
constexpr auto patience = std::chrono::seconds(10);
constexpr std::string_view utf8 = "text/plain;charset=utf-8";
constexpr std::string_view plain = "text/plain";
constexpr std::string_view latin1 = "text/plain;charset=iso-8859-1";

bool nonblockingStream(int fd)
{
    struct stat info {};
    if (fstat(fd, &info) < 0 || (!S_ISFIFO(info.st_mode) && !S_ISSOCK(info.st_mode))) {
        return false;
    }
    const int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
}

Selections::Offer::Offer(Selections &service, uint32_t which, xcb_atom_t selection)
    : selections(service), kind(which), atom(selection)
{
}

void Selections::Offer::send(std::string_view type, kdp::UniqueFd to)
{
    if (source && (type == utf8 || type == plain) && to && nonblockingStream(to.get())) {
        selections.read(*this, target, std::move(to), false, time);
    }
}

void Selections::Offer::cancelled()
{
    selections.cancel(*this);
}

Selections::Selections(Manager &manager)
    : m_manager(manager)
    , m_offers{Offer(*this, 1, manager.atom(Atom::CLIPBOARD)), Offer(*this, 2, XCB_ATOM_PRIMARY), Offer(*this, 3, manager.atom(Atom::XdndSelection))}
    , m_timer(wl_event_loop_add_timer(manager.client().bridge().loop(), tick, this))
{
    auto *xcb = m_manager.connection();
    for (auto &offer : m_offers) {
        xcb_xfixes_select_selection_input(xcb, m_manager.support(), offer.atom, XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER
            | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_WINDOW_DESTROY | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_CLIENT_CLOSE);
        const auto query = xcb_get_selection_owner(xcb, offer.atom);
        m_manager.await(query.sequence, [this, &offer](const void *data) {
            if (data && !offer.generation) {
                owner(offer.atom, static_cast<const xcb_get_selection_owner_reply_t *>(data)->owner, XCB_CURRENT_TIME);
            }
        });
    }
    manager.client().seat().watchSelection();
}

Selections::~Selections()
{
    if (m_timer) {
        wl_event_source_remove(m_timer);
    }
}

void Selections::cancel(Offer &offer)
{
    if (!offer.source) {
        return;
    }
    m_manager.client().display().destroy(std::exchange(offer.source, 0));
    ++offer.settling;
    m_manager.client().after([self = std::weak_ptr(m_self), &offer] {
        if (const auto selections = self.lock(); selections && !--offer.settling && !offer.source) {
            (*selections)->take(offer);
        }
    });
}

void Selections::owner(xcb_atom_t atom, xcb_window_t xid, xcb_timestamp_t time)
{
    for (auto &offer : m_offers) {
        if (offer.atom != atom || (offer.owner == xid && offer.time == time)) {
            continue;
        }
        offer.owner = xid;
        offer.time = time;
        ++offer.generation;
        if (offer.kind == 3) {
            if (xid != m_manager.support()) {
                offer.owns = false;
                m_manager.dragOwner(xid, time);
            }
            continue;
        }
        if (xid == m_manager.support()) {
            if (!offer.owns) {
                release(offer);
            }
            continue;
        }
        offer.owns = false;
        cancel(offer);
        if (xid != XCB_WINDOW_NONE) {
            read(offer, m_manager.atom(Atom::TARGETS), {}, true, time);
        }
    }
}

void Selections::native(uint32_t kind, uint32_t number, std::string_view types)
{
    if (kind < 1 || kind > 2) {
        return;
    }
    Offer &offer = m_offers[kind - 1];
    offer.latest = {number, std::string(types)};
    if (!offer.source && !offer.settling) {
        take(offer);
    }
}

void Selections::release(Offer &offer)
{
    xcb_set_selection_owner(m_manager.connection(), XCB_WINDOW_NONE, offer.atom, offer.time);
}

void Selections::take(Offer &offer)
{
    const auto &[number, types] = offer.latest;
    if (offer.number == number) {
        return;
    }
    offer.number = number;
    offer.mime.clear();
    for (auto name : {utf8, plain, latin1}) {
        std::string_view rest = types;
        while (!rest.empty()) {
            const auto end = rest.find('\n');
            if (rest.substr(0, end) == name) {
                offer.mime = name;
                break;
            }
            if (end == rest.npos) {
                break;
            }
            rest.remove_prefix(end + 1);
        }
        if (!offer.mime.empty()) {
            break;
        }
    }
    offer.latin = offer.mime == latin1;
    if (!offer.mime.empty()) {
        offer.owns = true;
        offer.owner = m_manager.support();
        ++offer.generation;
        xcb_set_selection_owner(m_manager.connection(), m_manager.support(), offer.atom, XCB_CURRENT_TIME);
    } else if (offer.owns) {
        offer.owns = false;
        release(offer);
    }
}

void Selections::dragTargets()
{
    Offer &offer = m_offers.back();
    read(offer, m_manager.atom(Atom::TARGETS), {}, true, offer.time);
}

void Selections::dragRead(xcb_atom_t target, kdp::UniqueFd to, xcb_timestamp_t time)
{
    Offer &offer = m_offers.back();
    if (to && nonblockingStream(to.get())) {
        read(offer, target, std::move(to), false, time ? time : offer.time);
    }
}

void Selections::dragClaim(uint32_t number, const std::map<xcb_atom_t, std::string> &types)
{
    Offer &offer = m_offers.back();
    offer.owns = true;
    offer.number = number;
    offer.owner = m_manager.support();
    offer.time = m_manager.timestamp();
    m_dragTypes = types;
    xcb_set_selection_owner(m_manager.connection(), offer.owner, offer.atom, offer.time);
}

void Selections::dragClear(uint32_t number)
{
    Offer &offer = m_offers.back();
    if (offer.number == number) {
        if (offer.owns) {
            xcb_set_selection_owner(m_manager.connection(), XCB_WINDOW_NONE, offer.atom, offer.time);
        }
        offer.number = 0;
        offer.owns = false;
        m_dragTypes.clear();
    }
}

void Selections::read(Offer &offer, xcb_atom_t target, kdp::UniqueFd to, bool asking, xcb_timestamp_t time)
{
    if (!m_timer || !offer.owner || offer.owner == m_manager.support() || m_reads.size() >= mostTransfers) {
        return;
    }
    auto *xcb = m_manager.connection();
    const xcb_window_t proxy = xcb_generate_id(xcb);
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(xcb, XCB_COPY_FROM_PARENT, proxy, m_manager.support(), 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY,
                      XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
    m_reads.emplace(proxy, Read{offer.kind, offer.owner, offer.generation, target, std::move(to), std::chrono::steady_clock::now() + patience,
                               {}, 0, asking});
    xcb_convert_selection(xcb, proxy, offer.atom, target, m_manager.atom(Atom::KDP_CLIPBOARD), time);
    schedule();
}

void Selections::fetch(xcb_window_t window, bool initial)
{
    auto at = m_reads.find(window);
    if (at == m_reads.end() || at->second.fetching || !at->second.waiting) {
        return;
    }
    at->second.fetching = true;
    const size_t limit = at->second.targets ? 16384 : largestProperty;
    const auto query = xcb_get_property(m_manager.connection(), 0, window, m_manager.atom(Atom::KDP_CLIPBOARD),
                                        XCB_GET_PROPERTY_TYPE_ANY, 0, limit / 4);
    m_manager.await(query.sequence, [this, window, initial](const void *data) {
        fetched(window, initial, static_cast<const xcb_get_property_reply_t *>(data));
    });
}

void Selections::fetched(xcb_window_t window, bool initial, const xcb_get_property_reply_t *reply)
{
    auto at = m_reads.find(window);
    if (at == m_reads.end()) {
        return;
    }
    Read &read = at->second;
    read.fetching = false;
    if (!reply || reply->bytes_after || !reply->type) {
        drop(window);
        return;
    }
    const auto property = m_manager.atom(Atom::KDP_CLIPBOARD);
    if (initial && reply->type == m_manager.atom(Atom::INCR) && reply->format == 32 && reply->value_len == 1) {
        read.incr = true;
        read.timeout = std::chrono::steady_clock::now() + patience;
        xcb_delete_property(m_manager.connection(), window, property);
        return;
    }
    if (read.targets) {
        if (reply->type != XCB_ATOM_ATOM || reply->format != 32 || read.bytes.size() + reply->value_len * 4ull > 16384) {
            drop(window);
            return;
        }
        const auto *data = static_cast<const char *>(xcb_get_property_value(reply));
        read.bytes.insert(read.bytes.end(), data, data + reply->value_len * 4);
        if (!read.incr || !reply->value_len) {
            Offer &offer = m_offers[read.kind - 1];
            if (offer.generation == read.generation && offer.owner == read.owner) {
                std::vector<uint32_t> available(read.bytes.size() / 4);
                std::copy(read.bytes.begin(), read.bytes.end(), reinterpret_cast<char *>(available.data()));
                if (offer.kind == 3) {
                    m_manager.dragTypes(offer.owner, available);
                } else {
                    targets(offer, available);
                }
            }
            drop(window);
        } else {
            read.timeout = std::chrono::steady_clock::now() + patience;
            xcb_delete_property(m_manager.connection(), window, property);
        }
        return;
    }
    const bool drag = read.kind == 3;
    const bool latin = !drag && reply->type == XCB_ATOM_STRING;
    if ((!drag && (reply->format != 8 || (!latin && reply->type != m_manager.atom(Atom::UTF8_STRING))))
        || (drag && reply->format != 8 && reply->format != 16 && reply->format != 32)) {
        drop(window);
        return;
    }
    read.last = !read.incr || reply->value_len == 0;
    read.waiting = false;
    const auto *data = static_cast<const char *>(xcb_get_property_value(reply));
    read.bytes.assign(data, data + xcb_get_property_value_length(reply));
    if (latin) {
        std::vector<char> converted;
        converted.reserve(read.bytes.size() * 2);
        for (unsigned char byte : read.bytes) {
            if (byte >= 128) {
                converted.push_back(static_cast<char>(0xc0 | (byte >> 6)));
                byte = 0x80 | (byte & 63);
            }
            converted.push_back(static_cast<char>(byte));
        }
        read.bytes = std::move(converted);
    }
    read.offset = 0;
    read.timeout = std::chrono::steady_clock::now() + patience;
}

void Selections::targets(Offer &offer, std::span<const uint32_t> available)
{
    const auto unicode = m_manager.atom(Atom::UTF8_STRING);
    const auto text = m_manager.atom(Atom::TEXT);
    xcb_atom_t target = XCB_ATOM_NONE;
    for (xcb_atom_t candidate : {unicode, static_cast<xcb_atom_t>(XCB_ATOM_STRING), text}) {
        if (std::ranges::find(available, candidate) != available.end()) {
            target = candidate;
            break;
        }
    }
    cancel(offer);
    if (!target) {
        return;
    }
    offer.target = target;
    offer.source = m_manager.client().display().allocate_id(kdp::ObjectType::source);
    if (!offer.source) {
        return;
    }
    auto &client = m_manager.client();
    kdp::connection::create_source(client.channel(), Client::home, offer.source);
    client.display().listen(offer.source, static_cast<kdp::SourceEvents *>(&offer));
    for (auto type : {utf8, plain}) {
        kdp::source::add_type(client.channel(), offer.source, type);
    }
    kdp::seat::set_selection(client.channel(), client.seat().id(), offer.kind, 0, offer.source);
}

void Selections::drop(xcb_window_t window)
{
    m_reads.erase(window);
    xcb_destroy_window(m_manager.connection(), window);
}

void Selections::notify(const xcb_selection_request_event_t &request, xcb_atom_t property)
{
    xcb_selection_notify_event_t result{};
    result.response_type = XCB_SELECTION_NOTIFY;
    result.time = request.time;
    result.requestor = request.requestor;
    result.selection = request.selection;
    result.target = request.target;
    result.property = property;
    xcb_send_event(m_manager.connection(), 0, request.requestor, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&result));
}

void Selections::request(const xcb_selection_request_event_t &request)
{
    auto at = std::ranges::find(m_offers, request.selection, &Offer::atom);
    const auto property = request.property ? request.property : request.target;
    if (request.selection == m_offers.back().atom) {
        requestDrag(request, property);
        return;
    }
    const auto unicode = m_manager.atom(Atom::UTF8_STRING);
    const auto text = m_manager.atom(Atom::TEXT);
    const auto targetsAtom = m_manager.atom(Atom::TARGETS);
    const auto time = m_manager.atom(Atom::TIMESTAMP);
    auto *xcb = m_manager.connection();
    if (request.owner != m_manager.support() || at == m_offers.end() || !at->owns || !at->number || at->mime.empty() || !property
        || request.requestor == m_manager.root() || request.requestor == m_manager.support() || m_reads.contains(request.requestor)) {
        notify(request, XCB_ATOM_NONE);
    } else if (request.target == targetsAtom) {
        const std::array<xcb_atom_t, 5> names{targetsAtom, time, text, XCB_ATOM_STRING, unicode};
        xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, request.requestor, property, XCB_ATOM_ATOM, 32, at->latin ? 4 : names.size(), names.data());
        notify(request, property);
    } else if (request.target == time) {
        xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, request.requestor, property, XCB_ATOM_INTEGER, 32, 1, &at->time);
        notify(request, property);
    } else if (request.target == text || request.target == XCB_ATOM_STRING || (request.target == unicode && !at->latin)) {
        const xcb_atom_t target = request.target == XCB_ATOM_STRING || at->latin ? static_cast<xcb_atom_t>(XCB_ATOM_STRING) : unicode;
        startWrite(request, property, target, *at, at->mime, target == XCB_ATOM_STRING && !at->latin);
    } else {
        notify(request, XCB_ATOM_NONE);
    }
}

void Selections::requestDrag(const xcb_selection_request_event_t &request, xcb_atom_t property)
{
    const Offer &offer = m_offers.back();
    if (request.owner != m_manager.support() || !offer.owns || !offer.number || !property
        || request.requestor == m_manager.root() || request.requestor == m_manager.support() || m_reads.contains(request.requestor)) {
        notify(request, XCB_ATOM_NONE);
    } else if (const auto found = m_dragTypes.find(request.target); found != m_dragTypes.end()) {
        startWrite(request, property, request.target, offer, found->second, false);
    } else if (request.target == m_manager.atom(Atom::TARGETS)) {
        std::vector<xcb_atom_t> names{request.target};
        for (const auto &[atom, mime] : m_dragTypes) {
            names.push_back(atom);
        }
        xcb_change_property(m_manager.connection(), XCB_PROP_MODE_REPLACE, request.requestor, property, XCB_ATOM_ATOM, 32, names.size(), names.data());
        notify(request, property);
    } else {
        notify(request, XCB_ATOM_NONE);
    }
}

void Selections::startWrite(const xcb_selection_request_event_t &request, xcb_atom_t property, xcb_atom_t target,
                            const Offer &offer, std::string_view mime, bool latin)
{
    const auto key = std::pair(request.requestor, property);
    int pipe[2];
    if (!m_timer || m_writes.size() >= mostTransfers || m_writes.contains(key) || pipe2(pipe, O_CLOEXEC) < 0) {
        notify(request, XCB_ATOM_NONE);
        return;
    }
    kdp::UniqueFd from(pipe[0]);
    kdp::UniqueFd to(pipe[1]);
    if (!nonblockingStream(from.get())) {
        notify(request, XCB_ATOM_NONE);
        return;
    }
    auto &client = m_manager.client();
    if (offer.kind == 3) {
        client.seat().drag().receiveX11(offer.number, mime, std::move(to));
    } else {
        kdp::seat::receive(client.channel(), client.seat().id(), offer.kind, offer.number, mime, std::move(to));
    }
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
    xcb_change_window_attributes(m_manager.connection(), request.requestor, XCB_CW_EVENT_MASK, &events);
    m_writes.emplace(key, Write{request, property, target, std::move(from), std::chrono::steady_clock::now() + patience,
                               {}, false, false, false, latin});
    schedule();
}

bool Selections::extract(Write &stream)
{
    const auto readSize = std::min(chunk - stream.bytes.size(), size_t{16384});
    char part[16384];
    const ssize_t count = ::read(stream.from.get(), part, readSize);
    if (count < 0) {
        return errno == EINTR || errno == EAGAIN;
    }
    if (count == 0) {
        stream.eof = true;
        return true;
    }
    stream.timeout = std::chrono::steady_clock::now() + patience;
    if (!stream.latin) {
        stream.bytes.insert(stream.bytes.end(), part, part + count);
        return true;
    }
    for (ssize_t i = 0; i < count; ++i) {
        const uint8_t byte = part[i];
        if (stream.continuation && (byte & 0xc0) == 0x80) {
            stream.codepoint = (stream.codepoint << 6) | (byte & 63);
            if (--stream.continuation == 0) {
                stream.bytes.push_back(stream.codepoint <= 255 ? static_cast<char>(stream.codepoint) : '?');
            }
        } else if (byte < 128) {
            stream.continuation = 0;
            stream.bytes.push_back(static_cast<char>(byte));
        } else if (byte >= 0xc2 && byte < 0xf5) {
            stream.continuation = byte < 0xe0 ? 1 : (byte < 0xf0 ? 2 : 3);
            stream.codepoint = byte & (0x3f >> stream.continuation);
        } else {
            stream.continuation = 0;
            stream.bytes.push_back('?');
        }
    }
    return true;
}

bool Selections::deliver(Write &write)
{
    if (write.waiting) {
        return true;
    }
    if (!write.eof && write.bytes.size() < chunk && !extract(write)) {
        if (!write.incr) {
            notify(write.request, XCB_ATOM_NONE);
        }
        return false;
    }
    auto *xcb = m_manager.connection();
    if (!write.incr && !write.eof && write.bytes.size() >= chunk) {
        const uint32_t least = write.bytes.size();
        xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, write.request.requestor, write.property, m_manager.atom(Atom::INCR), 32, 1, &least);
        notify(write.request, write.property);
        write.incr = true;
        write.waiting = true;
    } else if (write.eof || (write.incr && write.bytes.size() >= chunk)) {
        xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, write.request.requestor, write.property, write.target, 8, write.bytes.size(), write.bytes.data());
        if (!write.incr) {
            notify(write.request, write.property);
            return false;
        }
        if (write.bytes.empty()) {
            return false;
        }
        write.bytes.clear();
        write.waiting = true;
    }
    return true;
}

void Selections::property(const xcb_property_notify_event_t &notice)
{
    if (notice.state == XCB_PROPERTY_DELETE) {
        if (auto at = m_writes.find({notice.window, notice.atom}); at != m_writes.end() && at->second.incr) {
            at->second.waiting = false;
            at->second.timeout = std::chrono::steady_clock::now() + patience;
        }
    } else if (notice.atom == m_manager.atom(Atom::KDP_CLIPBOARD)) {
        if (auto at = m_reads.find(notice.window); at != m_reads.end() && at->second.incr) {
            fetch(notice.window, false);
        }
    }
}

bool Selections::event(uint8_t type, const xcb_generic_event_t &raw, uint8_t selectionEvent)
{
    if (type == selectionEvent) {
        const auto &change = reinterpret_cast<const xcb_xfixes_selection_notify_event_t &>(raw);
        owner(change.selection, change.owner, change.selection_timestamp);
        return true;
    }
    if (type == XCB_SELECTION_REQUEST) {
        request(reinterpret_cast<const xcb_selection_request_event_t &>(raw));
        return true;
    }
    if (type == XCB_SELECTION_NOTIFY) {
        const auto &notice = reinterpret_cast<const xcb_selection_notify_event_t &>(raw);
        if (auto at = m_reads.find(notice.requestor); at != m_reads.end() && !at->second.incr
            && notice.target == at->second.target && notice.selection == m_offers[at->second.kind - 1].atom) {
            if (notice.property == m_manager.atom(Atom::KDP_CLIPBOARD)) {
                fetch(notice.requestor, true);
            } else if (notice.property == XCB_ATOM_NONE) {
                drop(notice.requestor);
            }
        }
        return true;
    }
    if (type == XCB_PROPERTY_NOTIFY) {
        property(reinterpret_cast<const xcb_property_notify_event_t &>(raw));
    }
    return false;
}

void Selections::gone(xcb_window_t xid)
{
    m_reads.erase(xid);
    for (auto at = m_reads.begin(); at != m_reads.end();) {
        const auto proxy = at->first;
        if ((at++)->second.owner == xid) {
            drop(proxy);
        }
    }
    std::erase_if(m_writes, [&](const auto &at) { return at.first.first == xid; });
}

void Selections::flush()
{
    const auto now = std::chrono::steady_clock::now();
    for (auto at = m_reads.begin(); at != m_reads.end();) {
        const auto xid = at->first;
        auto &read = (at++)->second;
        if (read.timeout <= now) {
            drop(xid);
        } else if (!read.waiting && read.to) {
            const size_t left = read.bytes.size() - read.offset;
            if (left) {
                const ssize_t sent = write(read.to.get(), read.bytes.data() + read.offset, left);
                if (sent > 0) {
                    read.offset += static_cast<size_t>(sent);
                    read.timeout = now + patience;
                } else if (sent < 0 && errno != EAGAIN && errno != EINTR) {
                    drop(xid);
                }
            } else if (read.last) {
                drop(xid);
            } else {
                read.waiting = true;
                xcb_delete_property(m_manager.connection(), xid, m_manager.atom(Atom::KDP_CLIPBOARD));
            }
        }
    }
    std::erase_if(m_writes, [&](auto &entry) {
        if (entry.second.timeout <= now) {
            if (!entry.second.incr) {
                notify(entry.second.request, XCB_ATOM_NONE);
            }
            return true;
        }
        return false;
    });
    for (auto at = m_writes.begin(); at != m_writes.end();) {
        if (!deliver(at->second)) {
            at = m_writes.erase(at);
        } else {
            ++at;
        }
    }
    schedule();
}

void Selections::schedule()
{
    if (m_timer && (!m_reads.empty() || !m_writes.empty())) {
        wl_event_source_timer_update(m_timer, 10);
    }
}

int Selections::tick(void *data)
{
    static_cast<Selections *>(data)->flush();
    return 0;
}
}
