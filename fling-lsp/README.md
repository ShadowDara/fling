# fling-lsp

Ein Language Server (LSP) für **Fling** in Rust, gebaut mit [`tower-lsp`](https://github.com/ebkalderon/tower-lsp) und `tokio`, auf Basis von `fling-language-spec.md` (Stand 0.2.0 der Sprache).

Der Interpreter toleriert viele Fehler nur mit einer Meldung (undefinierte Variable, `const`-Zuweisung, ungültiges Zuweisungsziel → `null`). Dieser LSP macht deshalb eine **eigenständige statische Analyse**, die sie schon im Editor sichtbar macht.

## Aufbau

```
src/
  lexer.rs       Tokenizer (Spec §1): Namen `[A-Za-z_][A-Za-z0-9_]*`, Zahlen (`1`, `1.5`, `1e3`, `2f`), Strings mit Escapes
                 (\" \\ \n \r \t) und Zeilenumbrüchen, `=<`/`=>` als Aliase
  ast.rs         AST-Knoten mit sauberen Feldnamen statt der C++-Tippfehler
  parser.rs      Rekursiver Abstiegsparser (Spec §2) mit Fehlerrecovery, Tiefen-/Kettenlimit
  diagnostics.rs Gemeinsamer Diag-Typ (Severity, Code, Span)
  stdlib.rs      Beschreibung der `import("@...")`-Module und ihrer Namen/Member
  imports.rs     Auflösung von `import("datei.fling")` (Workspace-Ordner, Ordner der Datei,
                 offene Editor-Puffer; Zyklen werden erkannt)
  analysis.rs    Scope-/Symboltabelle (if/else ohne eigenen Scope, while/Funktion mit),
                 Import-Auflösung, semantische Diagnostics, Typinferenz-Heuristik, Operator-Hover
  server.rs      tower-lsp `LanguageServer` (Diagnostics, Hover, Go-to-Definition, References,
                 Completion, Document Symbols, Semantic Tokens)
  main.rs        Startet den Server über stdio (Runtime mit großem Stack)
tests/
  language.rs    Regressionstests für die Sprachregeln (`cargo test`)
examples/
  check.rs       CLI: `cargo run --example check -- datei.fling` druckt alle Diagnostics
  sample.fling   Beispieldatei mit absichtlichen Fehlern
```

## Bauen & Testen

```bash
cargo build --release     # Binary: target/release/fling-lsp
cargo test
```

Der Server spricht **stdio** (Standard-LSP) und wird vom Editor gestartet.

## Features

**Diagnostics**

- Syntax: `let`/`const` ohne `;`, `const` ohne Wert, `else if`, `foo().bar` / `foo()[0]`,
  ungültige oder zu große Zahlen, Kurzform `{ a }` ohne folgendes Komma, zu tiefe Verschachtelung,
  unbekannte Zeichen (der Interpreter bricht dort mit `SyntaxError` ab). Ein `;` ist überall erlaubt.
- Namen: undefinierte Variablen/Funktionen, Redeklaration im selben Scope (Laufzeitfehler),
  Zuweisung an `const`/eingebaute Konstanten, ungültige Zuweisungsziele (z. B. `s[0]`), Aufruf eines Nicht-Funktionswerts.
- Operatoren (nur wenn die Typen sicher bekannt sind): `+` nur Zahl+Zahl oder String+String,
  andere Arithmetik nur auf Zahlen, `<`/`>` auf Strings, `x % 0` (NaN), `x / 0` (0), `&&` und `||` gemischt ohne Klammern (gleicher Rang, links nach rechts).
- Imports: `import("@std")` & Co. bringen `Math`, `List`, `Str`, … in den Scope; unbekannte
  Module, falsche Argumente, fehlende Dateien und unbekannte Member (`Math.nope`) werden gemeldet.
  Dateien werden relativ zu den Workspace-Ordnern bzw. zur aktuellen Datei gefunden.
- Aufrufe mit falscher Argumentanzahl (Warnung).

**Hover** – Operator-Semantik (`%`=fmod, `/`, `+`, Vergleiche, `&&`/`||`), Art und inferierter Typ
von Namen, Parameter importierter Funktionen, Modul-Member, Herkunft eines Imports.

**Go to Definition / References** – inklusive Sprung in importierte `.fling`-Dateien.

**Completion** – Keywords, Symbole der Scope-Kette (auch importierte), Member nach `.`
(z. B. `Math.`), Modulnamen innerhalb von `import("`.

**Document Symbols**, **Semantic Tokens**.

## Hinweise

- `import` löst Pfade im Interpreter relativ zum **Arbeitsverzeichnis** auf. Der LSP probiert die
  Workspace-Ordner und dann den Ordner der Datei. Nach dem Speichern einer Datei werden alle
  offenen Dokumente neu analysiert.
- Konnte ein Import nicht aufgelöst werden, werden „undefiniert“-Meldungen zu Warnungen abgeschwächt.
- `@std` lädt **nicht** `@base` (`println`); `panic`/`assert` brauchen aber `println`. `@std_json` lädt `@std`.

## Nicht implementiert

- Formatter / Code Actions (z. B. `else if` → `else { if ... }` umschreiben).
- Spalten werden als Unicode-Zeichen gezählt, nicht als UTF-16 (nur bei Zeichen außerhalb der BMP relevant).
