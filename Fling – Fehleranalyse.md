# Fling – Fehleranalyse

Nov 27, 2026 · @Shadowdara

Das Fling-Projekt (C++20-Interpreter mit Rust- und WASM-Anbindung) hat 31 bestätigte Fehler: Abstürze, Parser-Lücken, Laufzeit-Fehler und Build-Probleme.

## Methode und Umfang

Alle Dateien im Archiv wurden gelesen, mit ASan/UBSan (Debug) und als Release-Build gebaut und mit rund 80 Probe-Skripten ausgeführt. Die mitgelieferten Programme `testcode.txt`, `while.test`, `prime.txt`, `test_operators.fling` und `test_array.fling` laufen durch. `std.fling` bricht schon im Lexer ab.

Nicht geprüft werden konnten der Emscripten-Build, der Rust/cxx-Build (nur `ffi.cpp` mit einem Stub von `rust/cxx.h`) und die MSVC-Flags. Betroffene Punkte sind unten als „nur aus dem Code gelesen“ markiert. Am Projekt wurde nichts geändert.

## Abstürze und Undefiniertes Verhalten

Acht Fehler beenden das Programm oder lesen ungültigen Speicher, davon crasht ein leerer Quelltext sofort.

1. **Leerer Quelltext crasht.** `lexer.cpp:160` liest `src[0]` ohne Größenprüfung für das Shebang-Skip. Betroffen sind eine leere Datei und jede leere Eingabezeile im REPL (Release SIGSEGV, Exit 139). Auch EOF im REPL crasht dadurch.
2. **Shebang- und Kommentar-Skip ist kaputt.** Es wird nur das `#` übersprungen, nicht die Zeile. `#!/usr/bin/env fling` ergibt `Unerwartetes Token "/"`. `# Comment` in Zeile 1 wird zu einem Identifier: `testcode.txt` meldet bei jedem Start `Cannot resolve 'Coment'`.
3. **`o. = 1` führt zu einer Null-Dereferenzierung** (`parser.cpp:658`). Der `Equals`-Zweig in `parse_primary_expr` gibt noch `nullptr` zurück, und `(*property).kind` wird vor dem Null-Check gelesen.
4. **`nullptr`-Statements in Blöcken** (`if true { const a; }`) crashen. Release SIGSEGV, Debug `assert` (`parser.cpp:250`, `statements.cpp:18`). Das Gleiche gilt für `fn f(1)` (`parser.cpp:202`).
5. **String-Indexierung ist UB.** `"abc"[1]` castet per `static_cast` eine `NumericLiteral` auf `Identifier`. ASan meldet einen heap-buffer-overflow (`interpreter.cpp:136`, `152`, `179`).
6. **Keine Rekursionsgrenze.** `fn f(n) { f(n+1) } f(0)` und tief verschachtelte Ausdrücke ergeben einen Stack-Overflow.
7. **Aufruf eines Nicht-Funktions-Werts** (`let a = 1; a(2)`): `assert(false)` im Debug-Build, im Release still `null` (`expressions.cpp:275`).
8. **Die Umstellung auf `SyntaxError` ist nur halb durchgezogen.** `fling::runFile`, `runCode`, `main.cpp` und `ffi.cpp` fangen nichts, ein Syntaxfehler endet in `std::terminate`. Die Rust-Bridge hat kein `Result<>`. `em.cpp:58` und `:92` fangen und werfen wieder. Emscripten kompiliert ohne `-fexceptions` keine Exceptions, `build.mjs` setzt das Flag nicht (nur aus dem Code gelesen).

## Parser und Lexer

Der Parser lehnt gültigen Code ab (String-Literale als Operatoren, `;` nach Ausdrücken) und braucht für 20 000 Zeilen 12 s.

- **String-Literale werden als Operatoren gelesen.** Die Erkennung nutzt `token.value`, ohne den Typ zu prüfen. `print("-")` und `print("!")` liefern `SyntaxError`, ebenso `"+"`, `"<"` und `"&&"` an Operator-Position (`parser.cpp:289`, `313`, `481`, `509`, `534`).
- **`;` nach Ausdrücken ist ein Fehler.** `print(1);` und `let a = 1;;` ergeben `Unerwartetes Token ";"`. `let`/`const` verlangen `;`, normale Statements vertragen es nicht.
- **Grammatik-Lücken (bestätigt).** `f().x` und `f()[0]` scheitern, weil es nach einem Call keine Member-Schleife gibt. `{ a }` als letzte Shorthand-Property scheitert (`parser.cpp:431-440`). `else if` scheitert. `3.5` scheitert mit der irreführenden Meldung `Nach '.' wird ein Identifier erwartet`. `fn f(1)` gibt `nullptr` zurück.
- **Lexer.** `_` ist nicht erlaubt (`my_var` scheitert), UTF-8-Identifier gehen nicht. Unterminierte Strings werden still akzeptiert, Escape-Sequenzen gibt es nicht. Spalten werden falsch gezählt. `tokenTypeToString` kennt nur 8 Typen, Fehler zeigen deshalb `erwartet: Unknown`.
- **Fehlerausgabe doppelt.** `expect()` schreibt erst den Debug-Block nach `cerr` und wirft dann zusätzlich (`parser.cpp:49-73`). `parse_primary_expr` druckt auf `cout`, danach folgt der Throw.
- **Parser ist O(n²).** `eat()` löscht per `erase(begin())`. Ein Positionsindex löst das.

## Laufzeit und Semantik

Der Interpreter leakt Speicher und meldet Fehler als Text statt als Exception; mehrere Operatoren verhalten sich still falsch.

- **Speicherleck.** Jede Funktion hält per `declaration = env->shared_from_this()` das Environment, in dem sie selbst liegt (Zyklus, `statements.cpp:59`). `testcode.txt` leakt 10 KB (LSan).
- **Fehler werden gedruckt, nicht geworfen.** Undefinierte Variable, Redeklaration und `const`-Zuweisung schreiben auf `cout` und liefern `null`. Für `nope` kommen zwei Meldungen. `fn f(a, a)` meldet Redeklaration, zu wenige Argumente werden still `null`.
- **`result`-Hack greift auch in Eltern-Scopes.** `let result = 99; fn f() { print(1) } print(f())` gibt 99 aus (`expressions.cpp:265`).
- **`o["x"]` liefert `null`.** Der Key ist `propVal.toString()`, also `{ type: "string", ...}` statt `x` (`interpreter.cpp:175`).
- **`declareVar` gibt das verschobene `value` zurück.** In der REPL zeigt `let s = "x";` daher `value: ""`.
- **`&&` und `||` werten immer beide Seiten aus** und liefern immer `bool` (bestätigt mit einer Funktion, die `evaluated` druckt).
- **Vergleiche.** `"a" < "b"` ist `false`, weil `.number` verglichen wird (`expressions.cpp:125-141`). `a == a` ist bei Arrays, Objekten und Funktionen immer `false`.
- **`if`-Blöcke haben keinen eigenen Scope.** `if true { let inner = 1; } print(inner)` gibt 1 aus, `while` legt dagegen pro Iteration einen neuen Scope an.
- **Zahlen.** `print(1234567)` ergibt `1.23457e+06`. Zahlen sind 32-Bit-`float`. `1/0` und `5 % 0` ergeben still `0`. Ein zu großes Literal ergibt `0`, weil `parse_float` die Exception schluckt. `%` schneidet Nachkommastellen ab und ist bei Überlauf UB.
- **Sonstiges.** `"héllo".length` ist 6 (Bytes statt Zeichen). `-"a"` ist still `null`. `print` auf Arrays gibt `Can not print <array>` aus. Zuweisung an `a[0]` und `o.x` wird mit einer Meldung abgelehnt. `a[-1]` ist `null`.

## Build, FFI und Tests

Der Rust-Build und die Testdateien kompilieren nicht, und mehrere Dateien sind in CMake nicht eingebunden.

- **`ffi.cpp:31` und `:55` kompilieren nicht.** `evaluate(program, *env)` übergibt ein `Environment&` statt eines `shared_ptr`, dadurch scheitert `build.rs`. `src/main.rs` hat hartcodierte Dateinamen und läuft danach in die endlose REPL.
- **REPL ohne EOF-Check.** Weder `fling.cpp` noch `ffi.cpp` prüfen den Rückgabewert von `getline`. Aktuell crasht das durch den Leer-Quelltext-Fehler, vorher war es eine Endlosschleife.
- **`test/test_parser.cpp` und `test.hpp` kompilieren nicht.** Sie inkludieren `../src/frontend/...`, das es nicht gibt, und der benutzte `Parser`-Konstruktor existiert nicht. Es gibt kein CMake-Target dafür.
- **`wasm/fling-wasm.cpp:18`** inkludiert `"em.cpp"`, die Datei liegt aber in `cpp/wasm/` (nur aus dem Code gelesen).
- **`CMakeLists.txt:10`.** `if (MSVC)` steht vor `project()`, dort ist `MSVC` wohl noch nicht gesetzt. `fling_c.cpp`, `rustffi/`, `cpp/wasm/` und `test/` sind nicht in den Targets (nicht mit MSVC geprüft).
- **`main.cpp`.** Relative Pfade (`../../../testcode.txt`), kein `try/catch`, die REPL blockiert am Ende.
- **Totcode und Kleinigkeiten.** Der `dllloader`-Block in `envirments.cpp` ist durch `FLING_NOSTD` tot und falsch (`toString()` als Pfad). `ast::toString` (`ast.cpp:27`) addiert einen `int` auf ein Stringliteral, also Zeigerarithmetik. `ERROR` in `util.hpp` nutzt `std::format` ohne Include. `-Wreorder` in `FunctionDeclaration` und `CallExpr`. `std.fling` nutzt `function`, `return` und `_` und ist kein gültiges Fling. `README.md` und `Features.md` sind fast leer.

## Empfohlene Reihenfolge zum Beheben

Zuerst Lexer und Parser stabilisieren, dann Fehler an allen Einstiegspunkten fangen, zuletzt Speicher und Build.

1. **Lexer und Parser.** Leeren Quelltext und das Shebang-Skip beheben, jede `nullptr`-Rückgabe durch `throw SyntaxError` ersetzen, Operatoren nur nach Token-Typ erkennen, optionales `;` zulassen, Positionsindex statt `erase`.
2. **Fehlerbehandlung an den Einstiegspunkten.** `catch` in `runFile`, `runCode`, `main.cpp`, `ffi.cpp` und `em.cpp`. Für WASM `-fexceptions` setzen, sonst bleibt das wirkungslos. Die Rust-Bridge auf `Result<>` umstellen.
3. **Laufzeit.** String-Indexierung absichern, Rekursionsgrenze einführen, Laufzeitfehler als `RuntimeError` werfen, Referenzzyklus der Funktions-Environments auflösen.
4. **Build und Tests.** `ffi.cpp` korrigieren, CMake-Targets für Tests, FFI und WASM ergänzen, die Probe-Skripte als Regressionstests ins Projekt legen.
