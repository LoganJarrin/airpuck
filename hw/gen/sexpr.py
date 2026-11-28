"""Minimal S-expression reader/writer for KiCad files.

Quoted strings are kept as `QStr` (raw text between the quotes, escapes intact)
so a parsed tree can be written back without changing any token.
"""
from __future__ import annotations

from pathlib import Path
from typing import Iterator, Union

Node = Union[str, list]


class QStr(str):
    """A token that was (or must be) written in double quotes; holds the raw escaped text."""


def quote(text: str) -> QStr:
    """Escape plain text for use as a quoted token."""
    return QStr(text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n"))


def unquote(token: str) -> str:
    out, i = [], 0
    while i < len(token):
        ch = token[i]
        if ch == "\\" and i + 1 < len(token):
            nxt = token[i + 1]
            out.append("\n" if nxt == "n" else nxt)
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def parse(text: str) -> list:
    """Parse KiCad S-expression text into nested lists."""
    stack: list[list] = [[]]
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch == "(":
            new: list = []
            stack[-1].append(new)
            stack.append(new)
            i += 1
        elif ch == ")":
            stack.pop()
            i += 1
        elif ch == '"':
            j = i + 1
            while text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            stack[-1].append(QStr(text[i + 1:j]))
            i = j + 1
        elif ch.isspace():
            i += 1
        else:
            j = i
            while j < n and not text[j].isspace() and text[j] not in "()":
                j += 1
            stack[-1].append(text[i:j])
            i = j
    return stack[0][0]


def _atom(token: str) -> str:
    return f'"{token}"' if isinstance(token, QStr) else token


def dump(node: Node, depth: int = 0) -> str:
    """Serialise a tree; flat lists stay on one line, nested ones are indented with tabs."""
    if not isinstance(node, list):
        return _atom(node)
    if all(not isinstance(item, list) for item in node):
        return "(" + " ".join(_atom(item) for item in node) + ")"
    pad = "\t" * (depth + 1)
    head = []
    rest = list(node)
    while rest and not isinstance(rest[0], list):
        head.append(_atom(rest.pop(0)))
    lines = ["(" + " ".join(head)]
    for item in rest:
        lines.append(pad + dump(item, depth + 1))
    lines.append("\t" * depth + ")")
    return "\n".join(lines)


def load(path: str | Path) -> list:
    return parse(Path(path).read_text())


def save(path: str | Path, node: list) -> None:
    Path(path).write_text(dump(node) + "\n")


def children(node: list, tag: str) -> Iterator[list]:
    for item in node:
        if isinstance(item, list) and item and item[0] == tag:
            yield item


def child(node: list, tag: str) -> list | None:
    return next(children(node, tag), None)


def walk(node: list, tag: str) -> Iterator[list]:
    """Yield every descendant list whose head is `tag`."""
    for item in node:
        if isinstance(item, list) and item:
            if item[0] == tag:
                yield item
            yield from walk(item, tag)
