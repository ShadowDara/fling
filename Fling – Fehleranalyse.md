# Fling – Feature- und Fehleranalyse

Stand: 14. Dezember 2026 · ersetzt die Fassung vom 27. November 2026

## Kurzfazit

**Der aktuelle Quellstand kompiliert nicht.** Nach einem Minimalfix (nur in einer Testkopie) laufen die meisten Beispiele, aber drei schwere Regressionen bzw. Designfehler bleiben: `;` in `if`/`while`-Blöcken stürzt ab, `Math.trunc`/`floor`/`ceil`/`round` und die Zahlenausgabe der std sind falsch, und die std lässt sich nur in **einer** VM pro Prozess laden.

## Methode

- Gebaut mit g++ 13.3 (`-O2` und ASan/UBSan) direkt über alle Quellen, nicht über CMake.
- Ausgeführt: alle mitgelieferten Skripte, `examples/low_level_std.cpp`, gezielte Probe-Skripte.
- Testfix in der Kopie: `env.declareVar` → `env->declareVar` in `stdcpp.cpp`, `loaded` nicht mehr `static` + `extern`-Deklaration. Laufzeitbefunde gelten für diesen Stand.
- Nicht gebaut: CMake, Cargo, Emscripten, MSVC. `ffi.cpp` nur Syntaxprüfung mit Stub für `rust/cxx.h`. Solche Punkte sind mit „(Code)“ markiert.
- Am Quellcode wurde nichts geändert.

## Features

| Bereich | Vorhanden |
|---|---|
| Werte | null, bool, Zahl (32-Bit-float), String, Array, Objekt, Funktion |
| Anweisungen | `let`, `const`, `fn`, `if`/`else`, `while` |
| Operatoren | `+ - * / %`, `== != < > <= >=` (auch `=<`, `=>`), `&& \|\| !`, unär `-` |
| Zuweisung | `=`, `+= -= *= /= %=` (nur auf Namen) |
| Strings | Escapes `\" \\ \n \r \t`, `+`, `.length`, `s[i]` (byteweise) |
| Kommentare | `#`, `//` |
| Funktionen | Closures, Rekursion bis Tiefe 1000, Rückgabe = letzter Ausdruck oder `result` |
| Builtins | `print` (ohne Zeilenumbruch), `import`, `true`, `false`, `null` |
| Module | `@std` (Type, Math, Str, List, Dict, Fn), `@std_json`, `@std_color` (`Ansi`), `@base` (`println`, `fling_version`, `fling_builddate`, `view_imports`), Dateien, eigene C++/Fling-Teile |
| Einbettung | C++ (`fling_low_level.hpp`), C (`runCodeC`), Rust (cxx), WASM/npm |

Fehlt: Dezimalliterale, `return`, `break`, `continue`, `for`, `else if`, anonyme Funktionen, Zuweisung an `a[i]`/`o.x`, `push`, Blockkommentare.

## Kritische Fehler

| # | Fehler | Nachweis / Ursache |
|---|---|---|
| K1 | Build bricht ab | `stdcpp.cpp:140–145`: `.` statt `->`. `stdcpp.cpp:152`: `loaded` ist `static` in `envirments.cpp` |
| K2 | `;` in `if`/`else`/`while`-Block bricht ab | `if true { print(1); }` → Assertion `stmt != nullptr` (mit `NDEBUG` Absturz). `parse_stmt` liefert für `;` `nullptr`, `parse_stmt_block` übernimmt es |
| K3 | Solcher Block innerhalb einer Funktion → Segfault | `Program::clone()` dereferenziert `nullptr`. Trifft auch das mitgelieferte `std.fling` |
| K4 | std-Rundung und Zahlenausgabe falsch | `%` nutzt jetzt `fmod`, die std schneidet aber mit `%` ab. `Math.floor(5/2)` = 2.5, `show(3)` = `000…0003.` |
| K5 | std nur in einer VM ladbar | `loaded` ist prozessweit global. Zweite VM: `import("@std")` tut nichts, `Math` fehlt. Trifft Einbettung, wiederholtes `runCode` und WASM-Environments (Code) |

Zu K4: Mit abschneidendem `%` in der Testkopie läuft `flingstd/demo.fling` wie erwartet durch (inklusive absichtlicher Panic am Ende). Entweder `trunc` als natives Builtin bereitstellen oder die std anpassen.

## Weitere Laufzeit- und Parserfehler

- `5 % 0` ergibt `-nan`, `1/0` ergibt `0`.
- Undefinierte Variablen und `const`-Zuweisung werden nur auf `cout` gemeldet; Exit-Code bleibt 0. Eine undefinierte Variable erzeugt zwei Meldungen.
- `o["x"]` liefert `null` (Key ist die Debug-Darstellung).
- `o.x = 2` und `a[0] = 2` werden abgelehnt, Exit-Code 0.
- `&&`/`||` haben gleichen Rang und kein Short-Circuit: `1 || 0 && 0` = `false`.
- `"a" < "b"` = `false`, Arrays sind nie gleich sich selbst.
- `result` aus einem Eltern-Scope ersetzt `null`-Rückgaben.
- `if`-Blöcke haben keinen eigenen Scope.
- `print` kann keine Arrays, zeigt Objekte als `<object>`, Fling-Funktionen als `<unknown>`; große Zahlen als `1.23457e+06`.
- `else if`, `f().x`, `f()[0]`, `{ a }`, `{"x": 1}`, `3.14` sind Syntaxfehler.
- `let s = "x";` liefert in REPL/`execute` einen leeren String (Wert nach `move` zurückgegeben).
- Zeilennummern: CRLF zählt doppelt, Umbrüche in Strings zählen nicht.
- Unterminierte Strings erzeugen irreführende Folgefehler; einzelnes `&`/`|` wird nur gemeldet und übersprungen.
- `expect()` gibt Fehler doppelt aus und nennt oft `Unknown` als erwarteten Typ.
- Ein fehlgeschlagener Import gilt trotzdem als geladen (Code).

## Stabilität und Performance

- 200 000 unäre `-` → Segfault (Tiefenschutz nur in `parse_expr`).
- Parser ist quadratisch (`erase(begin())`): 20 000 Zeilen ≈ 11,7 s.
- Speicherlecks durch Zyklus Funktion ↔ Environment (schon `fn f(){1} f()`: 2,5 KB).
- 20 Mio. Schleifendurchläufe dauern über 40 s (neues Environment pro Durchlauf).

## Build, Pakete, Tests

- `std.hpp` ist veraltet: `flingstd/std.fling` nutzt inzwischen `@base`/`println`, `slicer.py` wurde nicht neu ausgeführt.
- `build.rs` nennt `cpp/stdcpp.cpp` (richtig: `cpp/std/stdcpp.cpp`), `stdmanager.cpp` fehlt (Code).
- `build.rs` und `wasm/build.mjs` setzen `FLING_PROJECT_VERSION` nicht; `build.mjs` listet die std-Quellen nicht (Code).
- `test/test.hpp` inkludiert `../src/frontend/…` und kompiliert nicht.
- `wasm/index.js`: `create(options)` ignoriert `options` (Code).
- Versionen uneinheitlich: `version` 0.2.0, npm 0.1.2, Cargo 0.1.0.
- Lizenz widersprüchlich: `LICENSE` ist Apache 2.0, `package.json` sagt MIT; `license.txt` ist nur ein Platzhalter.

## Status der Befunde vom 27. November

| Befund | Status |
|---|---|
| String-Literale als Operatoren | behoben |
| `;` nach Ausdrücken | oben-level und in Funktionen behoben, in Blöcken jetzt Absturz (K2) |
| `_` in Namen, String-Escapes, leerer Quelltext | behoben |
| Redeklaration nur Ausgabe | behoben (Fehler wird geworfen); andere Fälle offen |
| Rekursion ohne Grenze, `"abc"[1]` | behoben |
| REPL ohne EOF-Prüfung, `ffi.cpp`-Aufruf von `evaluate` | behoben |
| `o["x"]`, Short-Circuit, Vergleiche, `result`, Lecks, O(n²) | offen |

## Empfohlene Reihenfolge

1. K1 beheben (wenige Zeilen) und einen Build in CI aufnehmen.
2. K2/K3: `nullptr` in Blöcken nicht übernehmen.
3. K5: `loaded` pro globalem Environment speichern.
4. K4: `%`-Semantik festlegen, std anpassen, `slicer.py` im Build ausführen.
5. Probe-Fälle als Regressionstests ablegen, `build.rs`/`build.mjs` nachziehen.
6. Danach Fehler als Exceptions, `o["x"]`, Short-Circuit, Parser-Index.
