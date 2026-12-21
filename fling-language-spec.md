# Fling – Sprachspezifikation

Stand: 21. Dezember 2026. Beschreibt das **tatsächliche** Verhalten (Grundlage für ein LSP). Fehlernummern K1–K4 siehe Fehleranalyse.

## 1. Lexik

- Whitespace: Leerzeichen, Tab, `\n`, `\r`. Keine automatische Semikolon-Einfügung.
- Kommentare: `#` und `//` bis Zeilenende.
- Keywords: `let const fn if else while for`.
- Namen: `[A-Za-z_][A-Za-z0-9_]*` (nur ASCII).
- Zahlen: nur Ziffernfolgen. Kein `3.14`, Hex oder Exponent.
- Strings: `"…"`, Escapes `\" \\ \n \r \t`; unbekannte Escapes ergeben das Zeichen selbst. Umbrüche sind erlaubt.
- Operatoren: `+ - * / % == != < > <= >= =< => ! && || = += -= *= /= %=`
- Zeichen: `( ) [ ] { } , . : ;`
- Unbekannte Zeichen: `SyntaxError`. Einzelnes `&`/`|`: Meldung, Zeichen wird übersprungen.

## 2. Grammatik

```ebnf
Program    := Statement*
Statement  := VarDecl | FnDecl | If | While | For | Expression | ";"
Block      := "{" Statement* "}"
VarDecl    := "let" Name ("=" Expression)? ";" | "const" Name "=" Expression ";"
FnDecl     := "fn" Name "(" (Name ("," Name)*)? ")" Block
If         := "if" Expression Block ("else" Block)?
While      := "while" Expression Block
For        := "for" "(" ("const")? Name ":" Expression ")" Block
Expression := Logical (("=" | "+=" | "-=" | "*=" | "/=" | "%=") Expression)?
Logical    := Comparison (("&&" | "||") Comparison)*
Comparison := Additive (("==" | "!=" | "<" | ">" | "<=" | ">=" | "=<" | "=>") Additive)*
Additive   := Multiplicative (("+" | "-") Multiplicative)*
Multiplicative := Unary (("*" | "/" | "%") Unary)*
Unary      := ("!" | "-") Unary | Call
Call       := Member ("(" Args? ")")*
Member     := Primary ("." Name | "[" Expression "]")*
Primary    := Name | Number | String | "(" Expression ")"
            | "[" (Expression ("," Expression)* ","?)? "]" | Object
```

- Objekte: `{ a: 1, b, c: 2 }`. Schlüssel sind Namen. Kurzform `b` braucht ein folgendes Komma.
- Nach einem Aufruf ist kein `.` oder `[…]` möglich.
- `;` nach Ausdrücken ist überall erlaubt (auch in `if`/`while`/`for`-Blöcken und Funktionskörpern).

## 3. Semantik

**Scopes:** lexikalisch. Neuer Scope pro Funktionsaufruf, `while`-Durchlauf und `for`-Durchlauf, nicht bei `if`/`else`.

**For-Schleifen:** `for (const item : array)` und `for (item : array)` iterieren über ein Array. Der Ausdruck nach `:` wird einmal ausgewertet. `const` macht die Schleifenvariable in jedem Durchlauf konstant; ohne `const` ist sie veränderbar. Ein nicht-array Wert ist ein Laufzeitfehler.

**Variablen:** Redeklaration im selben Scope wirft einen Fehler. Undefinierter Name und Zuweisung an `const` geben nur eine Meldung aus und liefern `null`. `true`, `false`, `null`, `print`, `import` sind vordeklarierte Konstanten.

**Funktionen:** Rückgabe ist der letzte Statement-Wert; ist er `null` und existiert `result` (auch in Eltern-Scopes), dessen Wert. Fehlende Argumente sind `null`, überzählige werden ignoriert. Maximale Tiefe 1000 (`RuntimeError`). Aufruf eines Nicht-Funktionswerts: `RuntimeError`.

**Operatoren:**
- Arithmetik nur Zahl–Zahl; `+` auch String–String; sonst `null`.
- `x / 0` = 0. `%` ist `fmod` (mit Nachkommastellen); `x % 0` = NaN.
- `==`/`!=` vergleichen null, Zahl, String, Bool; Arrays, Objekte, Funktionen sind nie gleich.
- `< > <= >=` vergleichen nur das Zahlenfeld (Strings ergeben 0).
- `&&`/`||`: gleicher Rang, beide Seiten werden ausgewertet, Ergebnis ist bool.
- Falsch sind: `null`, `false`, `0`, `""`, `[]`, `{}`.

**Zugriff:** `a[i]`, `a.length`, `s[i]`, `s.length` (Bytes), `o.name`. Außerhalb des Bereichs: `null`. `o["name"]` funktioniert nicht. Zuweisung nur an Namen.

## 4. Standardbibliothek

| Aufruf | Verhalten |
|---|---|
| `print(…)` | Argumente mit Leerzeichen getrennt, **ohne** Zeilenumbruch; Strings roh, in Arrays/Objekten in Anführungszeichen |
| `import("datei")` | führt Datei im Scope des Aufrufers aus, einmal pro Prozess; relativ zum Arbeitsverzeichnis |
| `import("@std")` | `Type`, `Math`, `Str`, `List`, `Dict`, `Fn`, `str`, `show`, `assert`, `panic`, `orElse` |
| `import("@std_json")` | `Json.parse`, `Json.parseTokens`, `Json.token` (lädt `@std`) |
| `import("@std_color")` | `Ansi` |
| `import("@base")` | `println`, `fling_version`, `fling_builddate`, `view_imports` |
| `import("@std_file")` | `File.read`, `File.readLines`, `File.write`, `File.append`, `File.exists`, `File.remove` |
| `import("@std_ini")` | `Ini.parse`, `Ini.load`, `Ini.get`, `Ini.set`, `Ini.sections`, `Ini.keys`, `Ini.remove` |
| `import("@std_plain")` | `Plain.parse`, `Plain.toJson`, `Plain.get`, `Plain.set`, `Plain.remove` |
| `import("@std_arg")` | `Arg.argc`, `Arg.argv` |

## 5. Fehlerklassen

`SyntaxError` (mit Zeile/Spalte, teils 0) und `RuntimeError` werden geworfen. Undefinierte Variable, `const`-Zuweisung und ungültiges Zuweisungsziel sind nur Meldungen – ein LSP muss sie selbst prüfen.

## 6. Beispiel

```fling
import("@base")

fn add(a, b) {
    a + b
}

let i = 0;
while i < 3 {
    println(add(i, 10))
    i += 1
}
```
