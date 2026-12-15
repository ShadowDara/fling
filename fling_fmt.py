#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
fling_fmt – Code-Formatter für die Programmiersprache Fling.

Benutzung (Kommandozeile)
-------------------------
    python fling_fmt.py datei.fling              # formatierte Ausgabe auf stdout
    python fling_fmt.py -w datei.fling ordner/   # Dateien direkt überschreiben
    python fling_fmt.py --check src/             # nur prüfen (Exit-Code 1 = nicht formatiert)
    python fling_fmt.py --diff datei.fling       # Unterschiede als unified diff zeigen
    cat datei.fling | python fling_fmt.py -      # stdin -> stdout

Benutzung (als Bibliothek)
--------------------------
    from fling_fmt import format_source
    print(format_source('let x=1+2;'))

Wie es arbeitet
---------------
1. Ein *verlustfreier* Lexer (Kommentare und Leerzeilen bleiben erhalten) – er
   folgt dem Lexer des Referenzinterpreters (cpp/frontend/lexer.cpp).
2. Ein rekursiver Abstiegsparser, der die Grammatik des Referenzparsers
   (cpp/frontend/parser.cpp) 1:1 nachbaut, inklusive aller Eigenheiten
   (gleiche Präzedenz für && und ||, Shorthand-Properties brauchen ein Komma,
   kein Member-Zugriff nach einem Aufruf, kein Semikolon nach Ausdrücken, ...).
3. Ein Pretty-Printer im Stil von Wadler/Prettier (Gruppen, Einrückung,
   weiche Zeilenumbrüche), der den Code auf die gewünschte Zeilenbreite umbricht.
4. Eine Selbstprüfung: Vor dem Ausgeben wird der Code erneut geparst. Weicht der
   Syntaxbaum vom Original ab oder ging ein Kommentar verloren, wird NICHTS
   geschrieben, sondern ein Fehler gemeldet.

Der Formatter ändert nur Leerraum, Zeilenumbrüche und optionale Trailing-Kommas
in Arrays/Objekten. Die Reihenfolge der Tokens und alle Klammern bleiben wie sie
sind – das ist in Fling wichtig, weil && und || gleichen Rang haben.
"""

from __future__ import annotations

import argparse
import difflib
import os
import sys
import threading
from types import SimpleNamespace as NS
from typing import Iterable, List, Optional, Tuple

__version__ = "1.0.0"


# ===========================================================================
#  Fehler
# ===========================================================================
class FlingSyntaxError(Exception):
    """Syntaxfehler im Fling-Quelltext (mit Position)."""

    def __init__(self, message: str, line: int = 0, col: int = 0):
        super().__init__(message)
        self.message = message
        self.line = line
        self.col = col


class FormatterInternalError(Exception):
    """Die Selbstprüfung ist fehlgeschlagen – es wird nichts geschrieben."""


# ===========================================================================
#  Lexer (verlustfrei: Kommentare + Leerzeilen werden an Tokens gehängt)
# ===========================================================================
KEYWORDS = {"let", "const", "fn", "if", "else", "while"}
SINGLE_PUNCT = set(",.:;()[]{}")


class Comment:
    __slots__ = ("text", "blank")

    def __init__(self, text: str, blank: bool):
        self.text = text      # inkl. '#' bzw. '//'
        self.blank = blank    # steht eine Leerzeile davor?


class Token:
    """
    kind:  'num' 'str' 'id' 'eof'  |  Keyword-Text ('let', 'fn', ...)
           'op'  (alle Binär-/Unäroperatoren: + - * / % < > <= >= == != =< => ! && ||)
           '='   'ceq' (+= -= *= /= %=)   |  Satzzeichen-Text ( ) [ ] { } , . : ;
    lead:  Kommentare, die in eigenen Zeilen VOR dem Token stehen
    trail: Kommentar, der in derselben Zeile NACH dem Token steht
    gap:   Leerzeile zwischen dem Vorgänger (Token/Kommentar) und diesem Token?
    pre_blank: Leerzeile vor dem ersten Element (erster Kommentar oder Token)?
    """

    __slots__ = ("kind", "text", "line", "end_line", "col", "lead", "trail", "gap", "pre_blank")

    def __init__(self, kind: str, text: str, line: int, end_line: int, col: int):
        self.kind = kind
        self.text = text
        self.line = line
        self.end_line = end_line
        self.col = col
        self.lead: List[Comment] = []
        self.trail: List[Comment] = []
        self.gap = False
        self.pre_blank = False

    def __repr__(self) -> str:  # pragma: no cover - Debug
        return f"Token({self.kind!r}, {self.text!r}, {self.line})"


def _is_alpha(c: str) -> bool:
    return c.isascii() and c.isalpha()


def _is_digit(c: str) -> bool:
    return "0" <= c <= "9"


def tokenize(src: str) -> List[Token]:
    """Zerlegt den Quelltext in Tokens. Erwartet '\\n' als Zeilenende."""
    toks: List[Token] = []
    pending: List[Comment] = []
    n = len(src)
    i = 0
    line = 1
    line_start = 0
    prev_end_line: Optional[int] = None  # Zeile des zuletzt gesehenen Tokens/Kommentars
    last: Optional[Token] = None

    def add(kind: str, text: str, tline: int, end_line: int, col: int) -> Token:
        nonlocal pending, prev_end_line, last
        tok = Token(kind, text, tline, end_line, col)
        tok.lead = pending
        pending = []
        tok.gap = prev_end_line is not None and (tline - prev_end_line) >= 2
        tok.pre_blank = tok.lead[0].blank if tok.lead else tok.gap
        prev_end_line = end_line
        last = tok
        toks.append(tok)
        return tok

    while i < n:
        ch = src[i]
        if ch == "\n":
            line += 1
            i += 1
            line_start = i
            continue
        if ch == " " or ch == "\t":
            i += 1
            continue

        col = i - line_start + 1

        # ---- Kommentare: '#' und '//' bis Zeilenende --------------------
        if ch == "#" or (ch == "/" and src.startswith("//", i)):
            j = src.find("\n", i)
            if j < 0:
                j = n
            text = src[i:j].rstrip()
            if last is not None and last.end_line == line:
                last.trail.append(Comment(text, False))
            else:
                blank = prev_end_line is not None and (line - prev_end_line) >= 2
                pending.append(Comment(text, blank))
            prev_end_line = line
            i = j
            continue

        # ---- Strings (mit Escapes, können über Zeilen gehen) -------------
        if ch == '"':
            j = i + 1
            while j < n and src[j] != '"':
                if src[j] == "\\" and j + 1 < n:
                    j += 2
                else:
                    j += 1
            if j >= n:
                raise FlingSyntaxError("String nicht geschlossen", line, col)
            text = src[i : j + 1]
            nl = text.count("\n")
            end_line = line + nl
            add("str", text, line, end_line, col)
            if nl:
                line_start = i + text.rfind("\n") + 1
                line = end_line
            i = j + 1
            continue

        # ---- Zahlen: nur Ziffernfolgen (wie im Referenzlexer) ------------
        if _is_digit(ch):
            j = i
            while j < n and _is_digit(src[j]):
                j += 1
            add("num", src[i:j], line, line, col)
            i = j
            continue

        # ---- Identifier / Keywords ---------------------------------------
        if _is_alpha(ch) or ch == "_":
            j = i + 1
            while j < n and (_is_alpha(src[j]) or _is_digit(src[j]) or src[j] == "_"):
                j += 1
            word = src[i:j]
            add(word if word in KEYWORDS else "id", word, line, line, col)
            i = j
            continue

        nxt = src[i + 1] if i + 1 < n else ""

        # ---- Operatoren --------------------------------------------------
        if ch in "+-*/%" and nxt == "=":
            add("ceq", ch + "=", line, line, col)
            i += 2
            continue
        if ch in "+-*/%":
            add("op", ch, line, line, col)
            i += 1
            continue
        if ch in "<>":
            if nxt == "=":
                add("op", ch + "=", line, line, col)
                i += 2
            else:
                add("op", ch, line, line, col)
                i += 1
            continue
        if ch == "=":
            if nxt in ("=", "<", ">"):
                add("op", "=" + nxt, line, line, col)
                i += 2
            else:
                add("=", "=", line, line, col)
                i += 1
            continue
        if ch == "!":
            if nxt == "=":
                add("op", "!=", line, line, col)
                i += 2
            else:
                add("op", "!", line, line, col)
                i += 1
            continue
        if ch == "&" or ch == "|":
            if nxt == ch:
                add("op", ch + ch, line, line, col)
                i += 2
                continue
            raise FlingSyntaxError(f"Unerwartetes Zeichen '{ch}' (meinst du '{ch}{ch}'?)", line, col)
        if ch in SINGLE_PUNCT:
            add(ch, ch, line, line, col)
            i += 1
            continue

        raise FlingSyntaxError(f"Unbekanntes Zeichen {ch!r}", line, col)

    # EOF-Token sammelt abschließende Kommentare
    eof = Token("eof", "", line, line, i - line_start + 1)
    eof.lead = pending
    eof.gap = prev_end_line is not None and (line - prev_end_line) >= 2
    eof.pre_blank = eof.lead[0].blank if eof.lead else eof.gap
    toks.append(eof)
    return toks


# ===========================================================================
#  Parser (spiegelt cpp/frontend/parser.cpp)
# ===========================================================================
# Binäre Präzedenzstufen, von niedrig nach hoch. Beachte: && und || teilen sich
# eine Stufe (wie im Referenzparser!).
BINARY_LEVELS = [
    ("&&", "||"),
    ("==", "!=", "<", ">", "<=", ">=", "=<", "=>"),
    ("+", "-"),
    ("/", "*", "%"),
]
MAX_EXPR_DEPTH = 256  # wie kMaxDepth im Referenzparser


class Parser:
    def __init__(self, toks: List[Token]):
        self.t = toks
        self.i = 0
        self.depth = 0

    # -- Hilfsfunktionen ----------------------------------------------------
    def at(self) -> Token:
        return self.t[self.i]

    def eat(self) -> Token:
        tok = self.t[self.i]
        if tok.kind != "eof":
            self.i += 1
        return tok

    def error(self, msg: str, tok: Optional[Token] = None) -> FlingSyntaxError:
        tok = tok or self.at()
        return FlingSyntaxError(msg, tok.line, tok.col)

    def expect(self, kind: str, ctx: str) -> Token:
        tok = self.at()
        if tok.kind != kind:
            found = "Dateiende" if tok.kind == "eof" else f'"{tok.text}"'
            raise self.error(f"{ctx} (gefunden: {found})", tok)
        return self.eat()

    # -- Programm / Anweisungen --------------------------------------------
    def parse_program(self) -> NS:
        stmts = []
        while self.at().kind != "eof":
            stmts.append(self.parse_stmt())
        return NS(kind="program", stmts=stmts, eof=self.at())

    def parse_stmt(self) -> NS:
        k = self.at().kind
        if k in ("let", "const"):
            return self.parse_var()
        if k == "if":
            return self.parse_if()
        if k == "while":
            return self.parse_while()
        if k == "fn":
            return self.parse_fn()
        e = self.parse_expr()
        return NS(kind="expr_stmt", expr=e, first=e.first)

    def parse_block(self, ctx: str) -> NS:
        lo = self.i
        lb = self.expect("{", ctx)
        stmts = []
        while self.at().kind not in ("}", "eof"):
            stmts.append(self.parse_stmt())
        rb = self.expect("}", "Block muss mit '}' geschlossen werden")
        return NS(kind="block", lb=lb, stmts=stmts, rb=rb, lo=lo, hi=self.i - 1)

    def parse_if(self) -> NS:
        kw = self.eat()
        cond = self.parse_expr()
        then = self.parse_block("Erwarte '{' nach der if-Bedingung")
        else_kw = els = None
        if self.at().kind == "else":
            else_kw = self.eat()
            els = self.parse_block("Erwarte '{' nach else (\"else if\" gibt es in Fling nicht)")
        return NS(kind="if", kw=kw, cond=cond, then=then, else_kw=else_kw, els=els, first=kw)

    def parse_while(self) -> NS:
        kw = self.eat()
        cond = self.parse_expr()
        body = self.parse_block("Erwarte '{' nach der while-Bedingung")
        return NS(kind="while", kw=kw, cond=cond, body=body, first=kw)

    def parse_fn(self) -> NS:
        kw = self.eat()
        name = self.expect("id", "Funktionsname nach 'fn' erwartet")
        lp, items, rp = self.parse_args()
        for expr, _comma in items:
            if expr.kind != "id":
                raise self.error("Funktionsparameter müssen einfache Namen sein", expr.first)
        body = self.parse_block("Erwarte '{' für den Funktionskörper")
        return NS(kind="fn", kw=kw, name=name, lp=lp, params=items, rp=rp, body=body, first=kw)

    def parse_var(self) -> NS:
        kw = self.eat()
        name = self.expect("id", "Name nach let/const erwartet")
        if self.at().kind == ";":
            semi = self.eat()
            if kw.kind == "const":
                raise self.error("const braucht einen Initialisierer", kw)
            return NS(kind="var", kw=kw, name=name, eq=None, value=None, semi=semi, first=kw)
        eq = self.expect("=", "'=' nach dem Namen erwartet")
        value = self.parse_expr()
        semi = self.expect(";", "Variablendeklaration muss mit ';' enden")
        return NS(kind="var", kw=kw, name=name, eq=eq, value=value, semi=semi, first=kw)

    # -- Ausdrücke ------------------------------------------------------------
    def parse_expr(self) -> NS:
        self.depth += 1
        try:
            if self.depth > MAX_EXPR_DEPTH:
                raise self.error("Ausdruck zu tief verschachtelt")
            return self.parse_assignment()
        finally:
            self.depth -= 1

    def parse_assignment(self) -> NS:
        left = self.parse_binary(0)
        if self.at().kind in ("=", "ceq"):
            op = self.eat()
            right = self.parse_assignment()
            return NS(kind="assign", target=left, op=op, value=right, first=left.first)
        return left

    def parse_binary(self, level: int) -> NS:
        if level == len(BINARY_LEVELS):
            return self.parse_unary()
        left = self.parse_binary(level + 1)
        ops = BINARY_LEVELS[level]
        while self.at().kind == "op" and self.at().text in ops:
            op = self.eat()
            right = self.parse_binary(level + 1)
            left = NS(kind="bin", left=left, op=op, right=right, level=level, first=left.first)
        return left

    def parse_unary(self) -> NS:
        t = self.at()
        if t.kind == "op" and t.text in ("!", "-"):
            op = self.eat()
            operand = self.parse_unary()
            return NS(kind="unary", op=op, operand=operand, first=op)
        return self.parse_call()

    def parse_call(self) -> NS:
        e = self.parse_member()
        while self.at().kind == "(":
            lp, items, rp = self.parse_args()
            e = NS(kind="call", callee=e, lp=lp, args=items, rp=rp, first=e.first)
        return e

    def parse_args(self) -> Tuple[Token, list, Token]:
        lp = self.expect("(", "'(' erwartet")
        items = []
        if self.at().kind != ")":
            while True:
                e = self.parse_assignment()
                if self.at().kind == ",":
                    items.append([e, self.eat()])
                    continue
                items.append([e, None])
                break
        rp = self.expect(")", "')' nach den Argumenten erwartet")
        return lp, items, rp

    def parse_member(self) -> NS:
        obj = self.parse_primary()
        # Objektliterale (auch geklammerte) werden im Referenzparser nicht
        # weiter mit '.' oder '[' verkettet.
        inner = obj
        while inner.kind == "paren":
            inner = inner.expr
        if inner.kind == "object":
            return obj
        while self.at().kind in (".", "["):
            op = self.eat()
            if op.kind == ".":
                prop = self.at()
                if prop.kind != "id":
                    hint = ""
                    if prop.kind == "num":
                        hint = " (Fließkommazahlen gibt es in Fling nicht)"
                    raise self.error("Nach '.' wird ein Name erwartet" + hint, op)
                self.eat()
                obj = NS(kind="member", obj=obj, dot=op, prop=prop, first=obj.first)
            else:
                idx = self.parse_expr()
                rb = self.expect("]", "']' erwartet")
                obj = NS(kind="index", obj=obj, lb=op, idx=idx, rb=rb, first=obj.first)
        return obj

    def parse_primary(self) -> NS:
        t = self.at()
        k = t.kind
        if k in ("id", "num", "str"):
            self.eat()
            return NS(kind=k, tok=t, first=t)
        if k == "[":
            lb = self.eat()
            items = []
            while self.at().kind != "]":
                e = self.parse_expr()
                if self.at().kind == ",":
                    items.append([e, self.eat()])
                    continue
                items.append([e, None])
                break
            rb = self.expect("]", "']' nach dem Array erwartet")
            return NS(kind="array", lb=lb, items=items, rb=rb, first=lb)
        if k == "(":
            lp = self.eat()
            e = self.parse_expr()
            rp = self.expect(")", "')' erwartet")
            return NS(kind="paren", lp=lp, expr=e, rp=rp, first=lp)
        if k == "{":
            return self.parse_object()
        found = "Dateiende" if k == "eof" else f'"{t.text}"'
        raise self.error(f"Unerwartetes Token {found}")

    def parse_object(self) -> NS:
        lb = self.eat()
        props = []
        while self.at().kind not in ("}", "eof"):
            key = self.expect("id", "Name als Schlüssel im Objektliteral erwartet")
            if self.at().kind == ":":
                colon = self.eat()
                value = self.parse_expr()
                p = NS(key=key, colon=colon, value=value, comma=None)
            elif self.at().kind == ",":
                # Shorthand { key, } – im Referenzparser nur mit folgendem Komma gültig
                p = NS(key=key, colon=None, value=None, comma=None)
            else:
                raise self.error("':' nach dem Schlüssel erwartet (Shorthand-Properties brauchen ein Komma)")
            if self.at().kind == ",":
                p.comma = self.eat()
            props.append(p)
        rb = self.expect("}", "'}' nach dem Objektliteral erwartet")
        expanded = bool(props) and props[0].key.line > lb.end_line
        return NS(kind="object", lb=lb, props=props, rb=rb, expanded=expanded, first=lb)


def parse(src: str) -> Tuple[NS, List[Token]]:
    toks = tokenize(src)
    prog = Parser(toks).parse_program()
    return prog, toks


# ===========================================================================
#  Doc-Modell + Pretty-Printer (Wadler/Prettier-Stil)
# ===========================================================================
class _Line:
    __slots__ = ("soft", "hard")

    def __init__(self, soft: bool, hard: bool):
        self.soft = soft
        self.hard = hard


LINE = _Line(False, False)       # Leerzeichen oder Zeilenumbruch
SOFTLINE = _Line(True, False)    # nichts oder Zeilenumbruch
HARDLINE = _Line(False, True)    # immer Zeilenumbruch


class _BreakParent:
    pass


BREAK_PARENT = _BreakParent()


class Group:
    __slots__ = ("doc", "brk")

    def __init__(self, doc, brk: bool = False):
        self.doc = doc
        self.brk = brk


class Indent:
    __slots__ = ("doc",)

    def __init__(self, doc):
        self.doc = doc


class IfBreak:
    __slots__ = ("broken", "flat")

    def __init__(self, broken, flat=""):
        self.broken = broken
        self.flat = flat


class TrailComment:
    """Kommentar hinter einem Token; danach folgt zwingend ein Zeilenumbruch."""

    __slots__ = ("text",)

    def __init__(self, text: str):
        self.text = text


class OwnLine:
    """Kommentar, der immer am Anfang einer Zeile stehen muss (bricht um, falls nötig)."""

    __slots__ = ("text",)

    def __init__(self, text: str):
        self.text = text


MODE_BREAK, MODE_FLAT = 0, 1


def _propagate_breaks(doc) -> bool:
    """Markiert Gruppen, die einen erzwungenen Umbruch enthalten, als 'brk'."""
    if isinstance(doc, str):
        return False
    if isinstance(doc, list):
        r = False
        for d in doc:
            if _propagate_breaks(d):
                r = True
        return r
    if isinstance(doc, Indent):
        return _propagate_breaks(doc.doc)
    if isinstance(doc, Group):
        if _propagate_breaks(doc.doc):
            doc.brk = True
        return doc.brk
    if isinstance(doc, IfBreak):
        a = _propagate_breaks(doc.broken)
        b = _propagate_breaks(doc.flat)
        return a or b
    if isinstance(doc, _Line):
        return doc.hard
    return isinstance(doc, (_BreakParent, OwnLine, TrailComment))


def _extract_tail(doc) -> list:
    """
    Entfernt Kommentare (TrailComment) vom Ende von `doc` und gibt sie zurück.
    So erzwingt ein Kommentar hinter dem LETZTEN Token einer Gruppe keinen
    Umbruch dieser Gruppe.
    """
    if isinstance(doc, (Indent, Group)):
        return _extract_tail(doc.doc)
    if not isinstance(doc, list):
        return []
    got: list = []
    while doc:
        last = doc[-1]
        if (isinstance(last, str) and last == "") or (isinstance(last, list) and not last):
            doc.pop()
            continue
        if isinstance(last, TrailComment):
            got.insert(0, doc.pop())
            continue
        sub = _extract_tail(last)
        if not sub:
            break
        got = sub + got
    return got


def _fits(nxt, rest, width: int) -> bool:
    cmds = [nxt]
    ri = len(rest)
    while width >= 0:
        if not cmds:
            if ri == 0:
                return True
            ri -= 1
            cmds.append(rest[ri])
            continue
        ind, mode, d = cmds.pop()
        if isinstance(d, str):
            nl = d.find("\n")
            if nl >= 0:
                return width - nl >= 0
            width -= len(d)
        elif isinstance(d, list):
            for x in reversed(d):
                cmds.append((ind, mode, x))
        elif isinstance(d, Indent):
            cmds.append((ind, mode, d.doc))
        elif isinstance(d, Group):
            cmds.append((ind, MODE_BREAK if d.brk else mode, d.doc))
        elif isinstance(d, IfBreak):
            cmds.append((ind, mode, d.broken if mode == MODE_BREAK else d.flat))
        elif isinstance(d, _Line):
            if mode == MODE_BREAK or d.hard:
                return True
            if not d.soft:
                width -= 1
        elif isinstance(d, (OwnLine, TrailComment)):
            return True
        # BreakParent: keine Breite
    return False


def print_doc(doc, width: int, indent_str: str, indent_width: int) -> str:
    _propagate_breaks(doc)
    out: List[str] = []
    pos = 0
    has_content = False  # steht in der aktuellen Zeile schon etwas (außer Einrückung)?
    pending_nl = False   # nach einem Kommentar muss ein Umbruch folgen
    cmds = [(0, MODE_BREAK, doc)]

    def newline(ind: int) -> None:
        nonlocal pos, has_content, pending_nl
        # Leerraum am Zeilenende entfernen
        while out:
            last = out[-1]
            stripped = last.rstrip(" \t")
            if stripped == last:
                break
            if stripped:
                out[-1] = stripped
                break
            out.pop()
        out.append("\n" + indent_str * ind)
        pos = ind * indent_width
        has_content = False
        pending_nl = False

    while cmds:
        ind, mode, d = cmds.pop()
        if isinstance(d, str):
            if d:
                if pending_nl:
                    if d.isspace():
                        continue  # Leerraum nach einem Kommentar entfällt
                    newline(ind)
                out.append(d)
                has_content = True
                nl = d.rfind("\n")
                pos = len(d) - nl - 1 if nl >= 0 else pos + len(d)
        elif isinstance(d, list):
            for x in reversed(d):
                cmds.append((ind, mode, x))
        elif isinstance(d, Indent):
            cmds.append((ind + 1, mode, d.doc))
        elif isinstance(d, Group):
            if mode == MODE_FLAT:
                cmds.append((ind, MODE_FLAT, d.doc))
            elif d.brk:
                cmds.append((ind, MODE_BREAK, d.doc))
            else:
                flat = (ind, MODE_FLAT, d.doc)
                if _fits(flat, cmds, width - pos):
                    cmds.append(flat)
                else:
                    cmds.append((ind, MODE_BREAK, d.doc))
        elif isinstance(d, IfBreak):
            cmds.append((ind, mode, d.broken if mode == MODE_BREAK else d.flat))
        elif isinstance(d, TrailComment):
            if pending_nl:
                newline(ind)
            out.append(" " + d.text)
            has_content = True
            pending_nl = True
        elif isinstance(d, OwnLine):
            if has_content or pending_nl:
                newline(ind)
            out.append(d.text)
            has_content = True
            pos += len(d.text)
        elif isinstance(d, _Line):
            if mode == MODE_FLAT and not d.hard:
                if not d.soft:
                    if pending_nl:
                        newline(ind)
                    else:
                        out.append(" ")
                        pos += 1
                elif pending_nl:
                    newline(ind)
                continue
            newline(ind)
        # BreakParent: nichts zu tun
    return "".join(out)


# ===========================================================================
#  Doc-Builder: Syntaxbaum -> Doc
# ===========================================================================
class Options(NS):
    pass


def default_options(**kw) -> Options:
    o = Options(
        indent_width=4,       # Leerzeichen pro Ebene (bei use_tabs: Tab-Breite für die Messung)
        use_tabs=False,
        line_width=100,
        blocks="preserve",    # 'preserve': { ausdruck } bleibt einzeilig, wenn er es war und passt; 'expand': immer mehrzeilig
        else_chain="nested",  # 'nested': else { if ... } eingerückt; 'flat': Kette wie in flingstd (} } })
        eol="auto",           # 'auto' | 'lf' | 'crlf'
        verify=True,
    )
    for k, v in kw.items():
        if not hasattr(o, k):
            raise TypeError(f"Unbekannte Option: {k}")
        setattr(o, k, v)
    return o


class DocBuilder:
    def __init__(self, toks: List[Token], opts: Options):
        self.toks = toks
        self.o = opts
        self.comments_printed = 0

    # -- Kommentare ------------------------------------------------------------
    @staticmethod
    def has_comments(tok: Optional[Token]) -> bool:
        return tok is not None and bool(tok.lead or tok.trail)

    @staticmethod
    def grp(doc: list, brk: bool = False):
        """Group, deren Schluss-Kommentare (Zeilenende) hinter die Gruppe gehoben werden."""
        tail = _extract_tail(doc)
        g = Group(doc, brk)
        return [g] + tail if tail else g

    def range_has_comments(self, lo: int, hi: int) -> bool:
        return any(self.has_comments(t) for t in self.toks[lo : hi + 1])

    def T(self, tok: Token):
        """Token als Doc – inkl. noch nicht ausgegebener Kommentare."""
        if not tok.lead and not tok.trail:
            return tok.text
        parts: list = []
        for c in tok.lead:
            parts += [OwnLine(c.text), HARDLINE]
            self.comments_printed += 1
        tok.lead = []
        parts.append(tok.text)
        for c in tok.trail:
            parts.append(TrailComment(c.text))
            self.comments_printed += 1
        tok.trail = []
        return parts

    def take_lead(self, tok: Token, dangling: bool = False) -> list:
        """Eigenständige Kommentarzeilen vor `tok` (für Anweisungen/Blockenden)."""
        parts: list = []
        for i, c in enumerate(tok.lead):
            if i > 0 and c.blank:
                parts.append(HARDLINE)
            parts.append(OwnLine(c.text))
            self.comments_printed += 1
            if not (dangling and i == len(tok.lead) - 1):
                parts.append(HARDLINE)
        if tok.lead and tok.gap and not dangling:
            parts.append(HARDLINE)
        tok.lead = []
        return parts

    def dangling(self, close: Token) -> list:
        """Kommentare direkt vor einer schließenden Klammer – eingerückt im Inhalt."""
        parts: list = []
        for c in close.lead:
            parts += [HARDLINE, OwnLine(c.text)]
            self.comments_printed += 1
        close.lead = []
        return parts

    # -- Programm / Blöcke --------------------------------------------------------
    def program(self, prog: NS):
        body = self.stmts(prog.stmts, prog.eof)
        if not body:
            return ""
        return [body, HARDLINE]

    def stmts(self, stmts: list, close: Token) -> list:
        parts: list = []
        for i, s in enumerate(stmts):
            first = s.first
            blank = first.pre_blank
            lead = self.take_lead(first)
            if i > 0:
                parts.append(HARDLINE)
                if blank:
                    parts.append(HARDLINE)
            parts += lead
            parts.append(self.stmt(s))
        if close.lead:
            blank = close.pre_blank
            lead = self.take_lead(close, dangling=True)
            if parts:
                parts.append(HARDLINE)
                if blank:
                    parts.append(HARDLINE)
            parts += lead
        return parts

    def block(self, b: NS):
        lb, rb = b.lb, b.rb
        if not b.stmts and not rb.lead:
            return [self.T(lb), self.T(rb)]
        # Ein Kommentar HINTER der schließenden Klammer verhindert die einzeilige Form nicht.
        compact = (
            self.o.blocks == "preserve"
            and len(b.stmts) == 1
            and b.stmts[0].kind in ("expr_stmt", "var")
            and lb.line == rb.end_line
            and not rb.lead
            and not self.range_has_comments(b.lo, b.hi - 1)
        )
        if compact:
            lbd = self.T(lb)
            sd = self.stmt(b.stmts[0])
            return self.grp([lbd, Indent([LINE, sd]), LINE, self.T(rb)])
        lbd = self.T(lb)
        inner = self.stmts(b.stmts, rb)
        return [lbd, Indent([HARDLINE, inner]), HARDLINE, self.T(rb)]

    # -- Anweisungen -----------------------------------------------------------------
    def stmt(self, s: NS):
        k = s.kind
        if k == "expr_stmt":
            return self.expr(s.expr)
        if k == "var":
            parts = [self.T(s.kw), " ", self.T(s.name)]
            if s.value is not None:
                parts += [" ", self.T(s.eq), " ", self.expr(s.value)]
            parts.append(self.T(s.semi))
            return parts
        if k == "fn":
            items = [(self.T(p.tok), c) for p, c in s.params]
            return [self.T(s.kw), " ", self.T(s.name), self.seq(s.lp, s.rp, items, SOFTLINE), " ", self.block(s.body)]
        if k == "while":
            return [self.T(s.kw), " ", self.cond(s.cond), " ", self.block(s.body)]
        if k == "if":
            return self.if_stmt(s)
        raise AssertionError(k)

    def cond(self, e: NS):
        """Bedingung von if/while: Folgezeilen doppelt einrücken (abgesetzt vom Block-Inhalt)."""
        if e.kind == "bin":
            return self.binary(e, extra_indent=True)
        return self.expr(e)

    def if_head(self, s: NS) -> list:
        return [self.T(s.kw), " ", self.cond(s.cond), " ", self.block(s.then)]

    def if_stmt(self, s: NS):
        if self.o.else_chain == "flat" and self.chain_next(s) is not None:
            return self.if_chain_flat(s)
        return self.if_stmt_plain(s)

    def chain_next(self, s: NS) -> Optional[NS]:
        """Der innere if, wenn `else { if ... }` genau einen if ohne Kommentare enthält."""
        b = s.els
        if b is None or len(b.stmts) != 1 or b.stmts[0].kind != "if":
            return None
        if self.range_has_comments(b.lo, b.hi):
            return None
        return b.stmts[0]

    def if_chain_flat(self, s: NS):
        lines = []
        closers = 0
        cur = s
        while True:
            nxt = self.chain_next(cur)
            if nxt is None:
                lines.append(self.if_stmt_plain(cur))
                break
            # `else {` des Zwischengliedes: Klammern tragen keine Kommentare (geprüft)
            lines.append(self.if_head(cur) + [" ", self.T(cur.else_kw), " ", self.T(cur.els.lb)])
            self.T(cur.els.rb)  # Kommentare gibt es hier nicht; markiert den Token als verbraucht
            closers += 1
            cur = nxt
        parts: list = []
        for i, ln in enumerate(lines):
            if i:
                parts.append(HARDLINE)
            parts.append(ln)
        parts += [HARDLINE, " ".join("}" * closers)]
        return parts

    def if_stmt_plain(self, s: NS):
        parts = self.if_head(s)
        if s.els is not None:
            parts += [" ", self.T(s.else_kw), " ", self.block(s.els)]
        return parts

    # -- Ausdrücke ---------------------------------------------------------------------
    def seq(self, lb: Token, rb: Token, items: list, edge, trailing=None, brk: bool = False):
        """Klammerpaar mit kommagetrennten Elementen; `items` = [(doc, komma_token|None)]."""
        parts: list = []
        n = len(items)
        for i, (d, c) in enumerate(items):
            parts.append(d)
            if i < n - 1:
                parts += [self.T(c) if c is not None else ",", LINE]
        if trailing is not None:
            parts.append(trailing)
        dang = self.dangling(rb)
        lbd = self.T(lb)
        return self.grp([lbd, Indent([edge, parts, dang]), edge, self.T(rb)], brk)

    def empty_pair(self, lb: Token, rb: Token):
        if rb.lead:
            lbd = self.T(lb)
            dang = self.dangling(rb)
            return self.grp([lbd, Indent(dang), HARDLINE, self.T(rb)])
        return [self.T(lb), self.T(rb)]

    def expr(self, n: NS):
        k = n.kind
        if k in ("id", "num", "str"):
            return self.T(n.tok)
        if k == "paren":
            lpd = self.T(n.lp)
            inner = self.expr(n.expr)
            dang = self.dangling(n.rp)
            return self.grp([lpd, Indent([SOFTLINE, inner, dang]), SOFTLINE, self.T(n.rp)])
        if k == "unary":
            return [self.T(n.op), self.expr(n.operand)]
        if k == "bin":
            return self.binary(n)
        if k == "assign":
            return [self.expr(n.target), " ", self.T(n.op), " ", self.expr(n.value)]
        if k == "member":
            return [self.expr(n.obj), self.T(n.dot), self.T(n.prop)]
        if k == "index":
            return [self.expr(n.obj), self.T(n.lb), self.expr(n.idx), self.T(n.rb)]
        if k == "call":
            return self.call(n)
        if k == "array":
            return self.array(n)
        if k == "object":
            return self.object(n)
        raise AssertionError(k)

    def binary(self, n: NS, extra_indent: bool = False):
        ops, operands = [], []
        cur = n
        while cur.kind == "bin" and cur.level == n.level:
            ops.append(cur.op)
            operands.append(cur.right)
            cur = cur.left
        operands.append(cur)
        ops.reverse()
        operands.reverse()
        head = self.expr(operands[0])
        rest: list = []
        for op, operand in zip(ops, operands[1:]):
            rest += [" ", self.T(op), LINE, self.expr(operand)]
        return self.grp([head, Indent(Indent(rest)) if extra_indent else Indent(rest)])

    def call(self, n: NS):
        callee = self.expr(n.callee)
        if not n.args:
            return [callee, self.empty_pair(n.lp, n.rp)] if n.rp.lead else [callee, self.T(n.lp), self.T(n.rp)]
        # Einzelnes Array-/Objekt-Argument "kleben": f([ ... ]) bzw. f({ ... })
        only = n.args[0][0]
        if len(n.args) == 1 and only.kind in ("array", "object") and not n.rp.lead and not self.has_comments(n.lp):
            return [callee, self.T(n.lp), self.expr(only), self.T(n.rp)]
        items = [(self.expr(a), c) for a, c in n.args]
        return [callee, self.seq(n.lp, n.rp, items, SOFTLINE)]

    def array(self, n: NS):
        if not n.items:
            return self.empty_pair(n.lb, n.rb)
        items = [(self.expr(e), c) for e, c in n.items]
        last_comma = n.items[-1][1]
        if last_comma is not None and self.has_comments(last_comma):
            trailing = self.T(last_comma)
        else:
            trailing = IfBreak(",", "")
        return self.seq(n.lb, n.rb, items, SOFTLINE, trailing)

    def object(self, n: NS):
        if not n.props:
            return self.empty_pair(n.lb, n.rb)
        items = []
        for p in n.props:
            d: list = [self.T(p.key)]
            if p.value is not None:
                d += [self.T(p.colon), " ", self.expr(p.value)]
            items.append((d, p.comma))
        last = n.props[-1]
        if last.comma is not None and self.has_comments(last.comma):
            trailing = self.T(last.comma)
        elif last.value is None:
            trailing = ","  # Shorthand ganz am Ende braucht in Fling zwingend ein Komma
        else:
            trailing = IfBreak(",", "")
        return self.seq(n.lb, n.rb, items, LINE, trailing, brk=n.expanded)


# ===========================================================================
#  Selbstprüfung
# ===========================================================================
def _dump(n):
    """Struktureller Fingerabdruck des Syntaxbaums (ohne Formatierung/Klammern)."""
    if n is None:
        return None
    k = n.kind
    if k == "program":
        return ("program", [_dump(s) for s in n.stmts])
    if k == "block":
        return ("block", [_dump(s) for s in n.stmts])
    if k == "expr_stmt":
        return _dump(n.expr)
    if k == "var":
        return ("var", n.kw.text, n.name.text, _dump(n.value))
    if k == "fn":
        return ("fn", n.name.text, [p.tok.text for p, _ in n.params], _dump(n.body))
    if k == "if":
        return ("if", _dump(n.cond), _dump(n.then), _dump(n.els))
    if k == "while":
        return ("while", _dump(n.cond), _dump(n.body))
    if k in ("id", "num", "str"):
        return (k, n.tok.text)
    if k == "paren":
        return ("paren", _dump(n.expr))
    if k == "unary":
        return ("unary", n.op.text, _dump(n.operand))
    if k == "bin":
        return ("bin", n.op.text, _dump(n.left), _dump(n.right))
    if k == "assign":
        return ("assign", n.op.text, _dump(n.target), _dump(n.value))
    if k == "member":
        return ("member", _dump(n.obj), n.prop.text)
    if k == "index":
        return ("index", _dump(n.obj), _dump(n.idx))
    if k == "call":
        return ("call", _dump(n.callee), [_dump(a) for a, _ in n.args])
    if k == "array":
        return ("array", [_dump(e) for e, _ in n.items])
    if k == "object":
        return ("object", [(p.key.text, _dump(p.value)) for p in n.props])
    raise AssertionError(k)


def _all_comments(toks: Iterable[Token]) -> List[str]:
    out: List[str] = []
    for t in toks:
        out += [c.text for c in t.lead]
        out += [c.text for c in t.trail]
    return sorted(out)


# ===========================================================================
#  Öffentliche API
# ===========================================================================
def _normalize_eol(text: str) -> Tuple[str, str]:
    crlf = text.count("\r\n")
    lf = text.count("\n") - crlf
    style = "crlf" if crlf > lf else "lf"
    return text.replace("\r\n", "\n").replace("\r", "\n"), style


def format_source(source: str, **options) -> str:
    """Formatiert Fling-Quelltext. Wirft FlingSyntaxError bei ungültigem Code."""
    o = default_options(**options)
    if o.line_width < 20 or o.indent_width < 1:
        raise ValueError("line_width muss >= 20 und indent_width >= 1 sein")
    bom = source.startswith("\ufeff")
    if bom:
        source = source[1:]
    src, detected = _normalize_eol(source)
    eol = detected if o.eol == "auto" else o.eol

    prog, toks = parse(src)
    expected_tree = _dump(prog)
    expected_comments = _all_comments(toks)

    builder = DocBuilder(toks, o)
    doc = builder.program(prog)
    indent_str = "\t" if o.use_tabs else " " * o.indent_width
    out = print_doc(doc, o.line_width, indent_str, o.indent_width)

    if builder.comments_printed != len(expected_comments):
        raise FormatterInternalError("Interner Fehler: Kommentare wurden nicht korrekt ausgegeben.")

    if o.verify:
        try:
            prog2, toks2 = parse(out)
        except FlingSyntaxError as e:
            raise FormatterInternalError(
                f"Interner Fehler: formatierter Code ist nicht mehr gültig ({e.message}, Zeile {e.line})."
            )
        if _dump(prog2) != expected_tree:
            raise FormatterInternalError("Interner Fehler: der Syntaxbaum hat sich durch das Formatieren geändert.")
        if _all_comments(toks2) != expected_comments:
            raise FormatterInternalError("Interner Fehler: Kommentare gingen beim Formatieren verloren.")

    if eol == "crlf":
        out = out.replace("\n", "\r\n")
    return ("\ufeff" if bom else "") + out


# ===========================================================================
#  Kommandozeile
# ===========================================================================
def _collect_files(paths: List[str]) -> List[str]:
    files: List[str] = []
    for p in paths:
        if os.path.isdir(p):
            for root, dirs, names in os.walk(p):
                dirs[:] = sorted(d for d in dirs if not d.startswith(".") and d not in ("node_modules", "target"))
                for name in sorted(names):
                    if name.endswith(".fling"):
                        files.append(os.path.join(root, name))
        else:
            files.append(p)
    return files


def _read(path: str) -> str:
    with open(path, "rb") as f:
        data = f.read()
    return data.decode("utf-8")


def _build_arg_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        prog="fling_fmt",
        description="Formatter für die Programmiersprache Fling.",
    )
    ap.add_argument("files", nargs="*", help="Dateien oder Ordner (.fling); '-' oder nichts = stdin")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("-w", "--write", action="store_true", help="Dateien direkt überschreiben")
    mode.add_argument("--check", action="store_true", help="nur prüfen; Exit-Code 1, wenn etwas umformatiert würde")
    mode.add_argument("--diff", action="store_true", help="Änderungen als unified diff ausgeben")
    ap.add_argument("--indent", type=int, default=4, metavar="N", help="Leerzeichen pro Ebene (Standard: 4)")
    ap.add_argument("--tabs", action="store_true", help="mit Tabs statt Leerzeichen einrücken")
    ap.add_argument("--line-width", type=int, default=100, metavar="N", help="maximale Zeilenbreite (Standard: 100)")
    ap.add_argument(
        "--blocks",
        choices=("preserve", "expand"),
        default="preserve",
        help="preserve: einzeilige Blöcke { x } bleiben einzeilig, wenn sie passen (Standard); expand: immer mehrzeilig",
    )
    ap.add_argument(
        "--else-chain",
        choices=("nested", "flat"),
        default="nested",
        help="nested: else { if ... } eingerückt (Standard); flat: Kette ohne Einrückung wie in flingstd ('} } }')",
    )
    ap.add_argument("--eol", choices=("auto", "lf", "crlf"), default="auto", help="Zeilenenden (Standard: wie die Datei)")
    ap.add_argument("--no-verify", action="store_true", help="Selbstprüfung abschalten (nicht empfohlen)")
    ap.add_argument("--stdin-filename", default="<stdin>", metavar="NAME", help="Dateiname für Fehlermeldungen bei stdin")
    ap.add_argument("--version", action="version", version=f"fling_fmt {__version__}")
    return ap


def main(argv: Optional[List[str]] = None) -> int:
    args = _build_arg_parser().parse_args(argv)
    opts = dict(
        indent_width=args.indent,
        use_tabs=args.tabs,
        line_width=args.line_width,
        blocks=args.blocks,
        else_chain=args.else_chain,
        eol=args.eol,
        verify=not args.no_verify,
    )

    use_stdin = not args.files or args.files == ["-"]
    files = [] if use_stdin else _collect_files(args.files)
    if not use_stdin and not files:
        print("fling_fmt: keine .fling-Dateien gefunden", file=sys.stderr)
        return 2
    if not use_stdin and len(files) > 1 and not (args.write or args.check or args.diff):
        print("fling_fmt: bei mehreren Dateien bitte -w, --check oder --diff angeben", file=sys.stderr)
        return 2
    if use_stdin and args.write:
        print("fling_fmt: -w funktioniert nicht mit stdin", file=sys.stderr)
        return 2

    status = 0
    sources = [("<stdin>", None)] if use_stdin else [(f, None) for f in files]
    for name, _ in sources:
        display = args.stdin_filename if use_stdin else name
        try:
            if use_stdin:
                original = sys.stdin.buffer.read().decode("utf-8")
            else:
                original = _read(name)
            formatted = format_source(original, **opts)
        except FlingSyntaxError as e:
            print(f"{display}:{e.line}:{e.col}: Syntaxfehler: {e.message}", file=sys.stderr)
            status = max(status, 2)
            continue
        except FormatterInternalError as e:
            print(f"{display}: {e}", file=sys.stderr)
            print("  Die Datei wurde nicht verändert. Bitte als Fehler melden.", file=sys.stderr)
            status = max(status, 3)
            continue
        except UnicodeDecodeError:
            print(f"{display}: keine gültige UTF-8-Datei", file=sys.stderr)
            status = max(status, 2)
            continue
        except OSError as e:
            print(f"{display}: {e.strerror or e}", file=sys.stderr)
            status = max(status, 2)
            continue

        changed = formatted != original
        if args.check:
            if changed:
                print(f"würde umformatieren: {display}")
                status = max(status, 1)
        elif args.diff:
            if changed:
                diff = difflib.unified_diff(
                    original.splitlines(keepends=True),
                    formatted.splitlines(keepends=True),
                    fromfile=display,
                    tofile=display + " (formatiert)",
                )
                sys.stdout.writelines(diff)
        elif args.write:
            if changed:
                with open(name, "w", encoding="utf-8", newline="") as f:
                    f.write(formatted)
                print(f"formatiert: {display}")
        else:
            sys.stdout.buffer.write(formatted.encode("utf-8"))
            sys.stdout.flush()
    return status


def _run_main() -> int:
    result = {"code": 0}

    def target():
        try:
            result["code"] = main()
        except RecursionError:
            print("fling_fmt: Code ist zu tief verschachtelt", file=sys.stderr)
            result["code"] = 2
        except BrokenPipeError:
            result["code"] = 0

    # Tief verschachtelter Code braucht viel Rekursion -> großer Stack in eigenem Thread
    sys.setrecursionlimit(100000)
    threading.stack_size(256 * 1024 * 1024)
    t = threading.Thread(target=target)
    t.start()
    t.join()
    return result["code"]


if __name__ == "__main__":
    sys.exit(_run_main())
