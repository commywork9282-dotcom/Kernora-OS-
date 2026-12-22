# KDP on the wire

This file is the contract between the generator, the client library, KDEngine
and KDP Bridge. Change it first, then the code.

## Connection

* A stream socket, `AF_UNIX`, at `$XDG_RUNTIME_DIR/kdp-0`. `KDP_DISPLAY` names
  another one: a name inside `$XDG_RUNTIME_DIR` or an absolute path.
* A process started by the engine may get `KDP_SOCKET=<fd>` instead, an already
  connected socket. Such a connection can carry roles. The library clears the
  variable and sets `FD_CLOEXEC`.
* Both ends run on one machine, so numbers are in host byte order.

## Message

    u32 object    the object the message is for
    u16 opcode    index of the request or event in kdp.idl, from 0
    u16 fds       number of file descriptors that travel with it
    u32 size      whole message with this header, a multiple of 4

The header is 12 bytes. `size` is at most 65536. `fds` is at most 4. File
descriptors are sent with `SCM_RIGHTS` on the first byte of their message.

| type | encoding |
| --- | --- |
| u32, i32, f32 | 4 bytes |
| u64 | 8 bytes, low word first, aligned to 4 |
| string | u32 length in bytes, UTF-8 without a zero, padded with zeros to 4 |
| bytes | the same as string, any content |
| fd | nothing in the payload, the next descriptor of the message |
| new T, object T | u32 id |
| object? T | u32 id, 0 means none |

A receiver must reject: a size below 12, above 65536 or not a multiple of 4; a
payload that ends early or has bytes left over; a string longer than the rest
of the payload; a string with a zero byte or broken UTF-8; padding that is not
zero; a NaN or an infinity in an f32; more or fewer descriptors than the
signature says. Every descriptor that is not used is closed. The engine never
crashes, blocks or grows without a limit because of a client.

## Objects

* Object 1 is the `connection` and exists from the start.
* The client picks ids for `new` objects: 2 to 0x7fffffff, not in use. The
  engine answers `deleted` when an id may be used again.
* `hello` is the first request. The engine answers `welcome`, then `output`
  for every screen.
* An error is final: the engine sends `error` and closes the connection.

Error codes: 1 bad message, 2 unknown object, 3 wrong object type, 4 id in use,
5 bad value, 6 not allowed, 7 out of memory, 8 wrong order.

## Generated code

`tools/kdpgen.py protocol/kdp.idl --header OUT.h --source OUT.cpp` writes C++20
in namespace `kdp`. It uses the Python standard library only, and the same
input always gives the same bytes. For `interface window` it writes:

* `inline constexpr` opcodes `WindowRequest::set_title`, `WindowEvent::close`.
* `struct WindowRequests`, with one pure virtual function per request, and
  `bool dispatch(WindowRequests &, Reader &message)`. False means a bad message;
  then no function was called.
* `struct WindowEvents` and its `dispatch`, the same for events.
* `namespace window { void set_title(Channel &, uint32_t object, std::string_view title); }`
  for requests and `namespace window_event { void close(Channel &, uint32_t object); }`
  for events.

Arguments: `uint32_t`, `int32_t`, `float`, `uint64_t`, `std::string_view`,
`std::span<const std::byte>`, `UniqueFd` (moved, for `fd`), `uint32_t` (for ids).

## Wire library

`src/wire/wire.h`, namespace `kdp`, no dependency beyond libc and libstdc++:

* `UniqueFd` owns a descriptor.
* `Reader` reads one complete message and checks all the rules above.
* `Channel(UniqueFd socket)`:
  * `Writer begin(uint32_t object, uint16_t opcode)` and `end`, used by the
    generated code; messages are queued.
  * `bool flush()` writes without blocking; `bool pending()` says if data is
    left, so the owner can wait for `EPOLLOUT`.
  * `bool receive()` reads without blocking; false when the peer is gone or
    broke the framing.
  * `std::optional<Reader> next()` gives the next complete message.
  * At most 4 MiB and 256 descriptors are queued for sending. Above that the
    channel fails and stays failed.
