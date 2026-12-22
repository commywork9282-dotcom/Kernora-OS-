# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
from dataclasses import dataclass
from pathlib import Path
import re
import sys


TYPES = {
    "u32": "uint32_t",
    "i32": "int32_t",
    "f32": "float",
    "u64": "uint64_t",
    "string": "std::string_view",
    "bytes": "std::span<const std::byte>",
    "fd": "UniqueFd",
    "new": "uint32_t",
    "object": "uint32_t",
    "object?": "uint32_t",
}
KEYWORDS = set("""
alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t
char16_t char32_t class compl concept const consteval constexpr constinit const_cast
continue co_await co_return co_yield decltype default delete do double dynamic_cast
else enum explicit export extern false float for friend goto if inline int long
mutable namespace new noexcept not not_eq nullptr operator or or_eq private
protected public register reinterpret_cast requires return short signed sizeof
static static_assert static_cast struct switch template this thread_local throw
true try typedef typeid typename union unsigned using virtual void volatile
wchar_t while xor xor_eq
""".split())
IDENTIFIER = re.compile(r"[A-Za-z][A-Za-z0-9_]*")
TOKEN = re.compile(r"#[^\n]*|\s+|[A-Za-z][A-Za-z0-9_]*|[0-9]+|[{}():;,?]|.")
LICENSE = """// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
"""


class InvalidIdl(Exception):
    pass


@dataclass(frozen=True)
class Token:
    text: str
    line: int

    def fail(self, message):
        raise InvalidIdl(f"{self.line}: {message}")


@dataclass
class Argument:
    name: str
    kind: str
    target: Token | None = None

    @property
    def cpp_type(self):
        return TYPES[self.kind]


@dataclass
class Message:
    name: str
    arguments: list[Argument]


@dataclass
class Interface:
    name: str
    requests: list[Message]
    events: list[Message]

    def directions(self):
        prefix = "".join(word.capitalize() for word in self.name.split("_"))
        yield prefix + "Request", self.name, self.requests
        yield prefix + "Event", self.name + "_event", self.events


def tokenize(source):
    line = 1
    for match in TOKEN.finditer(source):
        value = match[0]
        if not value.isspace() and not value.startswith("#"):
            yield Token(value, line)
        line += value.count("\n")
    yield Token("", line)


class Parser:
    def __init__(self, source):
        self.tokens = iter(tokenize(source))
        self.current = next(self.tokens)

    def accept(self, expected):
        if self.current.text != expected:
            return False
        self.current = next(self.tokens)
        return True

    def expect(self, expected):
        if not self.accept(expected):
            self.current.fail(f"expected {expected!r}, got {self.current.text!r}")

    def name(self, role):
        token = self.current
        if (not IDENTIFIER.fullmatch(token.text) or "__" in token.text
                or token.text in KEYWORDS):
            token.fail(f"expected {role}, got {token.text!r}")
        self.current = next(self.tokens)
        return token

    def message(self):
        token = self.name("message name")
        self.expect("(")
        arguments = []
        names = set()
        fds = 0
        if self.current.text != ")":
            while True:
                arg = self.name("argument name")
                if arg.text in names:
                    arg.fail(f"duplicate argument {arg.text!r}")
                names.add(arg.text)
                self.expect(":")
                kind_token = self.current
                kind = kind_token.text
                if kind not in TYPES or kind == "object?":
                    kind_token.fail(f"unknown argument type {kind!r}")
                self.expect(kind)
                if kind == "object" and self.accept("?"):
                    kind = "object?"
                target = self.name("interface name") if kind in ("new", "object", "object?") else None
                arguments.append(Argument(arg.text, kind, target))
                if kind == "fd":
                    fds += 1
                    if fds > 4:
                        kind_token.fail("a message can carry at most four descriptors")
                if not self.accept(","):
                    break
        self.expect(")")
        self.expect(";")
        return token, Message(token.text, arguments)

    def parse(self):
        self.expect("protocol")
        protocol = self.name("protocol name")
        version = self.current
        if (not version.text.isascii() or not version.text.isdecimal()
                or len(version.text) > 10 or not 0 < int(version.text) <= 0xffffffff):
            version.fail("expected a positive u32 protocol version")
        self.expect(version.text)
        self.expect(";")

        interfaces = []
        names = set()
        symbols = {"std", "dispatch", "Channel", "Reader", "Writer", "UniqueFd", protocol.text + "_version"}
        while self.current.text:
            self.expect("interface")
            token = self.name("interface name")
            interface = Interface(token.text, [], [])
            if token.text in names:
                token.fail(f"duplicate interface {token.text!r}")
            names.add(token.text)
            for opcode_namespace, send_namespace, _ in interface.directions():
                for symbol in (opcode_namespace, opcode_namespace + "s", send_namespace):
                    if symbol in symbols:
                        token.fail(f"generated name {symbol!r} is already in use")
                    symbols.add(symbol)

            self.expect("{")
            requests = set()
            events = set()
            while not self.accept("}"):
                if self.accept("request"):
                    messages, used = interface.requests, requests
                elif self.accept("event"):
                    messages, used = interface.events, events
                else:
                    self.current.fail("expected 'request', 'event' or '}'")
                message_token, message = self.message()
                if message.name in used:
                    message_token.fail(f"duplicate message {message.name!r}")
                for opcodes, _, direction in interface.directions():
                    if direction is messages and message.name == opcodes + "s":
                        message_token.fail(f"message name {message.name!r} conflicts with its listener type")
                if len(messages) == 65536:
                    message_token.fail("too many opcodes")
                used.add(message.name)
                messages.append(message)
            interfaces.append(interface)

        for interface in interfaces:
            for _, _, messages in interface.directions():
                for message in messages:
                    for arg in message.arguments:
                        if arg.target and arg.target.text not in names:
                            arg.target.fail(f"unknown interface {arg.target.text!r}")
        return protocol.text, int(version.text), interfaces


def local_name(preferred, used):
    while preferred in used:
        preferred += "_local"
    used.add(preferred)
    return preferred


def parameters(arguments):
    return [f"{arg.cpp_type} {arg.name}" for arg in arguments]


def send_signature(namespace, message, qualified=False):
    used = {arg.name for arg in message.arguments}
    channel = local_name("channel", used)
    object_id = local_name("object", used)
    writer = local_name("writer", used)
    args = [f"Channel &{channel}", f"uint32_t {object_id}"] + parameters(message.arguments)
    name = f"{namespace}::{message.name}" if qualified else message.name
    return f"void {name}({', '.join(args)})", channel, object_id, writer


def declare(opcodes, namespace, messages):
    handler = opcodes + "s"
    lines = [f"namespace {opcodes} {{"]
    for opcode, message in enumerate(messages):
        lines.append(f"inline constexpr uint16_t {message.name} = {opcode};")
    lines.extend(["}", "", f"struct {handler} {{", f"    virtual ~{handler}() = default;"])
    for message in messages:
        args = ", ".join(parameters(message.arguments))
        lines.append(f"    virtual void {message.name}({args}) = 0;")
    lines.extend(["};", f"bool dispatch({handler} &listener, Reader &message);",
                  f"bool dispatch({handler} *listener, Reader &message);", "",
                  f"namespace {namespace} {{"])
    for message in messages:
        signature, _, _, _ = send_signature(namespace, message)
        lines.append(signature + ";")
    return lines + ["}", ""]


def move_argument(name, argument):
    return f"std::move({name})" if argument.kind == "fd" else name


def define(opcodes, namespace, messages):
    handler = opcodes + "s"
    lines = [f"bool dispatch({handler} &listener, Reader &message)", "{",
             "    return dispatch(&listener, message);", "}", ""]
    if not messages:
        return lines + [f"bool dispatch({handler} *, Reader &message)", "{",
                        "    return message.reject();", "}", ""]

    lines.extend([f"bool dispatch({handler} *listener, Reader &message)", "{",
                  "    if (!message.valid())", "        return false;",
                  "    switch (message.opcode()) {"])
    for message in messages:
        lines.append(f"    case {opcodes}::{message.name}: {{")
        variables = [f"arg_{index}" for index in range(len(message.arguments))]
        for arg, variable in zip(message.arguments, variables):
            lines.append(f"        {arg.cpp_type} {variable}{{}};")
            lines.extend([f"        if (!message.read({variable}))", "            return false;"])
        args = ", ".join(move_argument(var, arg) for var, arg in zip(variables, message.arguments))
        lines.extend(["        if (!message.done())", "            return message.reject();",
                      "        if (listener)", f"            listener->{message.name}({args});",
                      "        return true;", "    }"])
    lines.extend(["    default:", "        return message.reject();", "    }", "}", ""])

    for message in messages:
        signature, channel, object_id, writer = send_signature(namespace, message, qualified=True)
        lines.extend([signature, "{",
                      f"    auto {writer} = {channel}.begin({object_id}, {opcodes}::{message.name});"])
        for arg in message.arguments:
            lines.append(f"    {writer}.write({move_argument(arg.name, arg)});")
        lines.extend([f"    {channel}.end(std::move({writer}));", "}", ""])
    return lines


def generate(path, header_path, source_path):
    raw = path.read_bytes()
    try:
        idl = raw.decode("utf-8")
    except UnicodeDecodeError as error:
        line = raw[:error.start].count(b"\n") + 1
        raise InvalidIdl(f"{line}: invalid UTF-8") from error
    protocol, version, interfaces = Parser(idl).parse()
    declarations = [f"inline constexpr uint32_t {protocol}_version = {version};", ""]
    definitions = []
    for interface in interfaces:
        for direction in interface.directions():
            declarations.extend(declare(*direction))
            definitions.extend(define(*direction))
    header = [LICENSE.rstrip(), "#pragma once", "", '#include "wire.h"', "",
              "namespace kdp {", "", *declarations]
    source = [LICENSE.rstrip(), '#include "wire.h"', "", "#include <utility>", "",
              "namespace kdp {", "", *declarations, *definitions]
    for output, lines in ((header_path, header), (source_path, source)):
        output.write_bytes("\n".join(lines + ["}", ""]).encode("utf-8"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("idl", type=Path)
    parser.add_argument("--header", required=True, type=Path)
    parser.add_argument("--source", required=True, type=Path)
    args = parser.parse_args()
    try:
        generate(args.idl, args.header, args.source)
    except (InvalidIdl, OSError) as error:
        print(f"{args.idl}:{error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
