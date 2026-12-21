# Fling Language Support

Unterstützung für die Skriptsprache Fling (`.fling`) und für `%%section FLING`-Blöcke in Samfiles.

## Syntax-Highlighting

- Keywords `let const fn if else while`, Konstanten `true false null`, `print`/`import`
- Namen mit Unterstrich, Strings mit Escapes (`\" \\ \n \r \t`), Kommentare mit `#` und `//`
- Operatoren inklusive `+= -= *= /= %=` sowie `=<` und `=>` (Aliase von `<=` und `>=`)
- Dezimalliterale wie `3.14` werden als ungültig markiert (Fling kennt nur ganze Zahlen im Quelltext)

## Language Server

Die Extension startet `fling-lsp` (aus `fling-lsp/` im Repo) und bietet:
Diagnostics, Hover, Go to Definition (auch in importierte Dateien), References,
Completion (inkl. Module von `import("@std")` und Member wie `Math.`), Document Symbols und
Semantic Tokens.

Der Server wird in dieser Reihenfolge gesucht:

1. Einstellung `fling.serverPath`
2. Mitgeliefertes Binary in `server/fling-lsp` (`fling-lsp.exe` unter Windows)
3. `fling-lsp` im `PATH`

Befehl **Fling: Restart Language Server** (Befehlspalette) startet den Server neu; das passiert
auch automatisch, wenn `fling.serverPath` geändert wird.

`import("datei.fling")` wird relativ zum Workspace-Ordner und zum Ordner der aktuellen Datei
aufgelöst. Ändert sich eine importierte Datei, werden offene Dokumente neu analysiert.

## Entwicklung

```bash
npm install
# F5 in VS Code startet einen Extension Development Host
```
