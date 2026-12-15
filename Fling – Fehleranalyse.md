# Fling – Feature- und Fehleranalyse

Stand: 15. Dezember 2026 · ersetzt die Fassung vom 14. Dezember 2026

## Kurzfazit

Der **CMake-Debug-Build funktioniert** mit dem aktuellen GCC-Toolchain-Stand. Der vorherige kritische Buildfehler in `stdcpp.cpp` ist behoben.

Die Korrektur für `;` in `if`/`else`/`while`-Blöcken ist ebenfalls wirksam: Sowohl ein Semikolon in einem Block als auch in einem Funktionsblock führt nicht mehr zum Absturz.

Die größte verbleibende Architektur-/Semantikgruppe betrifft weiterhin Laufzeitfehler, Objektzugriff, Parserprioritäten, Parsergrenzen und Speicher-/Performance-Verhalten. Mehrere ältere Befunde sind inzwischen bestätigt behoben oder teilweise widerlegt.

## Verifikation

- Verifiziert mit CMake und GCC 16.2.1 in einem temporären Build-Verzeichnis.
- `fling-lang`, `low-level-std-example` und `macro-tets` wurden erfolgreich gebaut.
- Die reguläre Probe-Suite unter `probes/` wurde mit einem normal kompilierten Treiber ausgeführt.
- Die Sanitizer-Suite konnte wegen einer fehlenden lokalen ASan-Bibliothek (`libasan.so.8.0.0`) nicht gestartet werden.
- Der Demo-Skriptlauf `flingstd/test/demo.fling` erreichte die vorhandene absichtliche Assertion am Ende (`eins ist nicht zwei`) und lief bis dorthin durch.
- Temporäre Probe-Skripte und generierte Dateien wurden nicht im Repository belassen.

## Bestandene bzw. behobene Punkte

| Befund | Aktueller Status |
|---|---|
| CMake-Build bricht wegen `.` statt `->` ab | Behoben: `stdcpp.cpp` verwendet `env->...`. |
| `loaded` sperrt mehrere VMs | Behoben: Import-Historie liegt pro Environment. |
| `stdcpp.cpp` wird nicht in CMake gebaut | Nicht zutreffend: CMake enthält `cpp/std/stdcpp.cpp` und `cpp/std/stdmanager.cpp`. |
| `;` in Blocks ist ein Absturzrisiko | Behoben: `parse_stmt_block()` überspringt Semikolon-Knoten und nimmt keine `nullptr`-Knoten in den AST auf. |
| `;` in Funktionsblock führt zu null-clone-Absturz | Behoben: Semikolon wird geparst und ohne AST-Knoten übersprungen. |
| `native_trunc` fehlt für die std | Vorhanden: In `stdcpp.cpp` als natives Builtin registriert und in der eingebetteten std verwendet. |
| Arrays werden in `print` nicht ausgegeben | Behoben: Die normale Ausgabe zeigt Arrays kompakt als `[1, 2]`. |
| `o["x"]` liefert einen falschen Key-String | Offen: Liefert weiterhin `null` in der Probe. |
| Short-Circuit fehlt | Behoben: `&&` wertet die rechte Seite nur bei true-Links aus; `||` nur bei false-Links. |
| Kein DLL-Standardmodul | Behoben: `import("@std_dll")` stellt `Dll.open`, `Dll.close`, `Dll.hasSymbol` und `Dll.call` bereit. |

## Kritische und offene Laufzeitfehler

| Nr. | Befund | Nachweis / Auswirkung |
|---|---|---|
| O5 | Arrays sind unter Vergleich nicht reflexiv | `[] == []` und vermutlich gleichartige Arraywerte sind nicht gegenseitig gleich. |
| O6 | String-Vergleich ist falsch | `"a" < "b"` ergibt `false`; Vergleich verwendet aktuell nicht die String-Reihenfolge. |
| O7 | Fehler werden teils nur ausgegeben und setzen keinen Fehlerstatus | Undefinierte Namen, konstante Zuweisungen und mehrere Laufzeitsituationen enden mit Exit-Code `0`. |
| O8 | Objektzugriff per Bracket-Syntax funktioniert nicht | `{x:1}` mit `o["x"]` liefert `null`. |
| O9 | Zuweisungen in Objekte und Arrays fehlen | `o.x = 2` und `a[0] = 2` sind keine unterstützten linken Seiten. |
| O10 | `result` hängt vom umgebenden Scope ab | Ein Eltern-`result` kann den Rückgabewert einer Funktion beeinflussen. |
| O11 | `if`/`else` haben keinen eigenen Scope | Eine Deklaration in `if true { let inner = 1; }` bleibt außerhalb sichtbar. |

## Weitere Parser- und Sprachgrenzen

- Kein Dezimalliteral: `3.14` ist ein Syntaxfehler.
- Keine `else if`-Syntax.
- Keine anonyme Funktionen/Lambda-Syntax.
- Keine `return`, `break`, `continue` oder `for`.
- Aufrufsausdrücke können nicht als Member- oder Index-Basis verwendet werden (`f().x`, `f()[0]`).
- Objektliterale benötigen den in der Sprache unterstützten Syntaxpfad; geklammerte Einzelausdrücke und Mehrschritt-Objektliterale sind teilweise nicht geparst.
- Unterminierte Strings und unbekannte Einzelzeichen erzeugen uneinheitliche Folge-/Syntaxfehler.
- Zeilen- und Spaltenangaben sind bei CRLF, Zeichenketten-Umbrüchen oder komplexen Folgefehlern teilweise falsch.
- Der Parser verwendet weiterhin teure lineare Lösch-/Indexoperationen und kann bei sehr vielen Zeilen deutlich quadratisch werden.

## stdlib und Ausgabe

- Die eingebettete `@std` wird mit dem eingebauten `native_trunc` erfolgreich geladen.
- `import("@std_dll")` stellt `Dll.open`, `Dll.close`, `Dll.hasSymbol` und `Dll.call` bereit.
- `Dll.call` ruft ein geladenes Symbol mit der C-Signatur `void ()` auf. `Dll.open` gibt `0` zurück, wenn die Bibliothek nicht geladen werden kann.
- `flingstd/test/demo.fling` läuft durch den normalen Standardlib-Bereich mit mathematischen, String-, Listen-, Dict- und Fn-Funktionen.
- Das Skript endet absichtlich mit `assert(1 == 2, "eins ist nicht zwei")`.
- Zahlenausgabe kann weiterhin wissenschaftliche Notation und größere Zahlen rundungs- bzw. formatierungsabhängig darstellen.
- `print` unterstützt Arrays inzwischen. Objekte werden weiterhin als `<object>`/Objekt-Darstellung behandelt, Fling-Funktionen sind nicht als JavaScript- oder Rust-artige Wertform vollständig ausgegeben.

## Stabilität und Performance

| Bereich | Status |
|---|---|
| Rekursion | Maximale Rekursionstiefe von 1000 wird geprüft; zu tiefe Rekursion endet kontrolliert mit `RuntimeError`. |
| Funktion/Environment-Zyklen | Speicherlecks sind weiterhin möglich, weil Funktionen ihre Capturing-Environment-Referenz halten können. |
| Große Schleifen | Neue Environments pro Schleifendurchlauf können Laufzeiten stark erhöhen. |
| Parser bei 20 000 Zeilen | Quadratische Kosten bleiben ein mögliches Risiko; die Probe-Suite enthält dafür einen Generator. |

## Build- und Paketstatus

- CMake baut die C++-Quellen korrekt einschließlich `stdmanager.cpp`.
- CMake baut auch `cpp/runtime/cxxstd/dllloader.cpp` und verbindet auf Unix-Systemen `${CMAKE_DL_LIBS}`.
- `build.rs` enthält die C++-Standardlib-Quellen und `stdmanager.cpp` vollständig.
- `cpp/std/std.hpp` wird weiterhin durch `slicer.py` aus den Fling-std-Quellen generiert; `Makefile` führt die Generierung vor dem Build aus.
- `build.rs` setzt keine eigene Standardlib-Version, verwendet CMake-/Compiler-Makros stattdessen im Quellpfad.
- `wasm/build.mjs` fehlt `cpp/std/stdcpp.cpp` und `cpp/std/stdmanager.cpp`; dadurch ist die WebAssembly-Version von stdlib-/Standardumgebungsfunktionen unvollständig.
- `wasm/build.mjs` setzt außerdem kein `FLING_PROJECT_VERSION` beziehungsweise `FLING_BUILD_DATE`.
- `wasm/index.js` übernimmt `options` in `Fling.create(options)` nicht an `createFling(options)`.
- `test/test.hpp` enthält veraltete Includes auf `../src/frontend/...`; die korrekten Pfade liegen unter `cpp/frontend/...`.
- Die CLI- und Paketversionen sind uneinheitlich: Core `0.2.0`, Cargo `0.1.0`, npm/WASM `0.1.2`, VS-Code-Erweiterung `0.1.0`.
- Die Lizenzangaben sind uneinheitlich: `LICENSE` ist Apache-2.0, das npm-Paket nennt MIT und `license.txt` enthält nur einen Platzhaltertext.

## Probeergebnisse

Die bereits vorhandenen Proben bestätigten unter anderem:

- `p_semi`, `p_semilet` und gezielte if-/Funktionskörper mit Semikolon laufen.
- `p_recurse` endet kontrolliert bei Überschreitung der Rekursionstiefe.
- `p_cmpstr` zeigt weiterhin falsche String-Vergleiche.
- `p_objkey` liefert `null`.
- `p_scope` bestätigt, dass `let` innerhalb eines `if` weiterhin im äußeren Scope sichtbar ist.
- `p_shortcirc` bestätigt die korrigierte Short-Circuit-Auswertung von `&&`/`||`.
- Das DLL-Probeprogramm lädt eine `.so`, prüft ein Symbol, ruft `void ()` auf und schließt die Bibliothek.
- `p_printarr` gibt `[1, 2]` korrekt aus.
- `p_constassign`, `p_redecl` und `p_undef` geben Fehler aus, lassen den CLI-Prozess aber mit Exit-Code `0` zurücklaufen.

## Empfohlene Reihenfolge

1. Laufzeitfehler als echte Exceptions mit non-zero Exit-Code behandeln.
2. `&&`/`||` mit üblicher Rangfolge implementieren.
3. Division/Modulo mit deterministischen Fehlern statt `0`/`-nan` behandeln.
4. Bracket-Zugriff und Zuweisungen für Arrays/Objekte ergänzen.
5. Scope- und `result`-Semantik festlegen und dokumentieren.
6. `o["x"]`, Array-Vergleiche und String-Vergleiche korrigieren.
7. WASM-Standardlib und Moduloptionen reparieren.
8. CI-Build, Probe-Suite und ASan/UBSan in einer Umgebung mit verfügbaren Sanitizer-Laufzeiten einrichten.
9. Versions- und Lizenzmetadaten auf einen gemeinsamen Stand bringen.
