# Plain

**Plain** ist eine einfache Konfigurationssprache im Stil von JSON, YAML und TOML, mit drei Zielen:

1. **Verlustfreies Editieren:** Ein Programm kann Werte ändern, hinzufügen und löschen, ohne dass Kommentare oder Formatierung der restlichen Datei verloren gehen.
2. **Alles, was JSON kann:** Jede gültige JSON-Datei ist auch gültiges Plain (Superset).
3. **Weniger Anführungszeichen:** Strings brauchen normalerweise keine Quotes, ohne die Fallen von YAML.

Dieses Dokument beschreibt die Sprache und die C++-Referenzimplementierung (`plain.hpp`).

---

## Inhaltsverzeichnis

1. [Schnellstart](#1-schnellstart)
2. [Die Sprache](#2-die-sprache)
3. [Typ-Erkennung](#3-typ-erkennung)
4. [Formale Grammatik](#4-formale-grammatik)
5. [JSON-Kompatibilität](#5-json-kompatibilität)
6. [Fehlermeldungen](#6-fehlermeldungen)
7. [C++-API](#7-c-api)
8. [Edit-Verhalten im Detail](#8-edit-verhalten-im-detail)
9. [Wie die Kommentar-Erhaltung funktioniert](#9-wie-die-kommentar-erhaltung-funktioniert)
10. [Bauen und Testen](#10-bauen-und-testen)
11. [Grenzen und Designentscheidungen](#11-grenzen-und-designentscheidungen)
12. [FAQ](#12-faq)

---

## 1. Schnellstart

### Beispieldatei

```plain
# Projekt-Config
name: Mein Projekt
version: 1.2.3          # kein Zahlenformat -> String
debug: true
port: 8080
timeout: 2.5
proxy: null

tags: [web, api, "mit, komma"]

server: {
  host: localhost
  ports: [80, 443]
  url: https://example.com/path?x=1
}

description: """
  Mehrzeiliger Text
  ohne Escape-Chaos
"""
```

### C++

```cpp
#include "plain.hpp"

auto doc = plain::Document::parse(text);   // wirft plain::ParseError

auto name = doc.get_string("name");        // std::optional<std::string>
auto port = doc.get_int("port");           // std::optional<int64_t>

doc.set("port", 9090);                     // Kommentar neben dem Wert bleibt
doc.set("server.tls", true);               // neuer Key, Einrückung wird übernommen
doc.remove("proxy");

std::string out = doc.to_string();         // verlustfrei zurückschreiben
```

---

## 2. Die Sprache

### 2.1 Dateiaufbau

Eine Datei ist eine der folgenden Formen:

| Form | Beispiel |
|---|---|
| Objekt **ohne** Klammern (üblich für Config-Dateien) | `name: x` |
| Objekt mit Klammern | `{ "name": "x" }` |
| Array | `[1, 2, 3]` |
| einzelner Skalar | `42`, `"text"`, `true` |
| leere Datei oder nur Kommentare | |

Zeilenenden dürfen `\n` oder `\r\n` sein, ein UTF-8-BOM am Dateianfang wird akzeptiert und beim Schreiben wieder ausgegeben.

Erkennung der Form: Beginnt der erste Inhalt mit `{` oder `[`, ist es ein Wert mit Klammern. Sieht der Anfang wie `key:` aus, ist es ein Objekt ohne Klammern. Alles andere ist ein einzelner Skalar.

### 2.2 Kommentare

Ein Kommentar beginnt mit `#` und läuft bis zum Zeilenende.

```plain
# eigene Zeile
port: 8080   # am Zeilenende
```

Regeln:

- `#` beginnt einen Kommentar, wenn es am **Anfang eines Tokens** steht oder in einem unquoted Wert **nach einem Leerzeichen oder Tab** kommt.
- `#` ohne vorangehendes Leerzeichen gehört zum Wert: `url: http://x.y/#frag` ist ein gültiger String.
- In Strings in Anführungszeichen ist `#` immer normaler Text.
- Es gibt keine Blockkommentare.

### 2.3 Objekte

Ein Objekt ist eine Folge von `key: value`-Paaren.

```plain
server: {
  host: localhost
  port: 8080
}
```

- Mit `{ }` umschlossen, außer auf oberster Ebene (siehe 2.1).
- Doppelte Keys sind erlaubt, die API arbeitet auf dem **ersten**.
- Die Reihenfolge bleibt erhalten.

### 2.4 Arrays

```plain
ports: [80, 443]
tags: [
  web
  api
]
```

Elemente können beliebige Werte sein, auch gemischte Typen und verschachtelte Container.

### 2.5 Trennzeichen

Einträge werden durch **Zeilenumbruch oder Komma** getrennt. Beides gleichzeitig ist erlaubt.

```plain
{ a: 1, b: 2 }        # Komma
{
  a: 1
  b: 2                # Zeilenumbruch
}
{
  "a": 1,
  "b": 2,             # haengendes Komma ist erlaubt
}
```

Stehen zwei Einträge auf derselben Zeile ohne Komma, ist das ein Fehler (`expected a newline or ',' between entries`).

> Auf der obersten Ebene eines Objekts **ohne** Klammern ist ein Komma am Ende eines unquoted Werts Teil des Strings (`a: 1,` ergibt den String `1,`). Nach Strings in Anführungszeichen und nach Containern wird ein Komma immer als Trennzeichen gelesen.

### 2.6 Keys

| Schreibweise | Regeln |
|---|---|
| unquoted | beliebiger Text ohne `: , { } [ ] # " '` und ohne Zeilenumbruch. Leerzeichen innerhalb sind erlaubt (`my key: 1`). Führende/nachfolgende Leerzeichen werden abgeschnitten. |
| `"..."` | wie ein JSON-String inkl. Escapes |
| `'...'` | ohne Escapes |

Ein leerer Key muss gequotet werden: `"": 1`. Mehrzeilige Strings (`"""`) sind als Key nicht erlaubt.

Der Key endet am **ersten** Doppelpunkt: `a:b: c` ergibt den Key `a` mit dem Wert `b: c`.

### 2.7 Werte

Es gibt sechs Werttypen: Object, Array, String, Number, Bool, Null.

#### Unquoted Strings

Der Normalfall. Alles, was kein Container, kein Quote-String und kein exakter Treffer für Zahl, `true`, `false` oder `null` ist, ist ein String.

```plain
name: Mein Projekt
version: 1.2.3
url: https://example.com/path?x=1
answer: no
```

Ein unquoted String:

- läuft bis zum **Zeilenende** oder bis zu ` #` (Leerzeichen + Kommentar),
- endet innerhalb von `[ ]` und `{ }` zusätzlich bei `,` `]` `}`,
- wird an beiden Enden **getrimmt**,
- darf nicht mit `"`, `'`, `[`, `{` oder `#` beginnen (innerhalb von Containern auch nicht mit `,`, `]`, `}`),
- darf nicht leer sein: `key:` ohne Wert ist ein Fehler. Für leere Strings `""` verwenden, für "kein Wert" `null`.

Fallen vermeiden: `[1 2]` ergibt **ein** Element, den String `1 2`, weil Leerzeichen kein Trennzeichen sind.

#### Strings in doppelten Anführungszeichen

Wie in JSON, mit allen Escapes:

| Escape | Bedeutung |
|---|---|
| `\"` `\\` `\/` | `"` `\` `/` |
| `\b` `\f` `\n` `\r` `\t` | Steuerzeichen |
| `\uXXXX` | Unicode-Zeichen; Surrogatpaare (`\ud83d\ude00`) werden zu einem Zeichen zusammengesetzt |

Ein rohes Zeilenende im String ist ein Fehler. Für mehrzeilige Texte `"""` verwenden. Ein ungültiger Escape oder ein einzelnes Surrogat ist ebenfalls ein Fehler.

#### Strings in einfachen Anführungszeichen

Alles bis zum nächsten `'` ist wörtlich, es gibt **keine** Escapes. Praktisch für Windows-Pfade und reguläre Ausdrücke:

```plain
path: 'C:\Users\max\data'
regex: '^\d+\.\d+$'
```

Ein `'` kann im String nicht vorkommen. Dafür `"..."` benutzen.

#### Mehrzeilige Strings (`"""`)

```plain
description: """
  Mehrzeiliger Text
  ohne Escape-Chaos
"""
```

Regeln:

- Es gibt **keine** Escapes, alles ist wörtlich. Der Text darf kein `"""` enthalten.
- Folgt auf das öffnende `"""` direkt ein Zeilenumbruch, wird dieser verworfen.
- Steht das schließende `"""` allein in einer Zeile, werden diese Zeile und der Umbruch davor verworfen.
- Von allen nicht-leeren Zeilen wird die **gemeinsame Einrückung** entfernt. Das Beispiel oben ergibt `"Mehrzeiliger Text\nohne Escape-Chaos"`.
- Zeilenenden im Ergebnis sind immer `\n`.
- Einzeilige Form: `"""text"""` ergibt `text` unverändert.

#### Zahlen

Genau die JSON-Grammatik: `-? (0 | [1-9][0-9]*) (. [0-9]+)? ([eE] [+-]? [0-9]+)?`

`42`, `-7`, `0`, `2.5`, `-0.5e3`, `1E+10` sind Zahlen. Alles andere ist ein String (siehe nächster Abschnitt).

#### Bool und Null

Nur exakt `true`, `false` und `null` in Kleinbuchstaben.

### 2.8 Wert in der nächsten Zeile

JSON-Dateien dürfen nach dem Doppelpunkt umbrechen. Plain erlaubt das, aber nur, wenn danach ein eindeutiger Wertanfang kommt: `{`, `[`, `"`, `'`, `-` oder eine Ziffer.

```plain
config:
  {
    a: 1
  }
```

Ein unquoted String muss auf der **gleichen Zeile** wie der Doppelpunkt beginnen. Sonst gäbe `key:` gefolgt von der nächsten Zeile stille Fehlinterpretationen. Das ist ein Fehler.

> **`color: #fff` ist ein Fehler**, weil `#` einen Kommentar beginnt und der Wert dann fehlt. Richtig: `color: "#fff"`.

---

## 3. Typ-Erkennung

Typen werden nur bei **unquoted** Werten erkannt, und nur bei exakten Treffern. Alles in Anführungszeichen ist immer ein String.

| Eingabe | Typ | Bemerkung |
|---|---|---|
| `true` / `false` | Bool | nur kleingeschrieben |
| `True`, `TRUE`, `yes`, `no`, `on`, `off` | String | **kein** "Norway-Problem" wie in YAML |
| `null` | Null | |
| `Null`, `~`, `nil` | String | |
| `42`, `-7`, `0` | Number | |
| `2.5`, `-0.5e3`, `1E+10` | Number | |
| `1.2.3` | String | Versionsnummer |
| `007` | String | führende Null |
| `+1`, `.5`, `1.`, `0x1F` | String | kein JSON-Zahlenformat |
| `NaN`, `Infinity` | String | |
| `"42"`, `"true"`, `"null"` | String | Quotes erzwingen einen String |
| `2024-01-15` | String | keine Datums-Typen |

Möchte man einen Wert, der wie eine Zahl oder ein Bool aussieht, als String, schreibt man Quotes: `zip: "01234"`.

---

## 4. Formale Grammatik

Notation: `|` Alternative, `*` null-mal oder öfter, `?` optional, `'x'` Literal.

```
document   = trivia ( container | members | scalar )? trivia

value      = container | triple | dquoted | squoted | unquoted
container  = object | array
object     = '{' members '}'
array      = '[' elements ']'

members    = ( trivia member post )* trivia
elements   = ( trivia value  post )* trivia
member     = key between value
between    = hws? ':' ( hws | trivia-then-start-of-value )

key        = dquoted | squoted | unquoted-key
post       = ( hws ',' ( hws? comment )? ) | ( hws? comment ) | ''

triple     = '"""' ... '"""'
dquoted    = '"' ( char | escape )* '"'
squoted    = "'" char* "'"
unquoted   = bis Zeilenende, ' #', oder (in Containern) ',' ']' '}' , getrimmt

trivia     = ( ' ' | TAB | CR | LF | comment )*
comment    = '#' bis Zeilenende (ohne LF)
hws        = ( ' ' | TAB )*
```

Zusätzliche Regeln, die sich nicht gut in Grammatik ausdrücken lassen:

- Zwei Einträge brauchen ein Komma **oder** mindestens einen Zeilenumbruch dazwischen.
- Auf oberster Ebene ohne Klammern gilt `in_container = false`: Kommas beenden unquoted Werte dort nicht.
- Nach `key:` ist ein Zeilenumbruch nur vor `{ [ " ' - 0-9` erlaubt.

---

## 5. JSON-Kompatibilität

Jede gültige JSON-Datei ist auch eine gültige Plain-Datei und bedeutet dasselbe. Das ist durch Tests abgesichert (Roundtrip und `to_json()`).

Plain **erweitert** JSON um:

| Erweiterung | Beispiel |
|---|---|
| Kommentare | `# ...` |
| Keys ohne Quotes | `name: x` |
| Strings ohne Quotes | `name: Max` |
| einfache Anführungszeichen | `'raw\text'` |
| mehrzeilige Strings | `"""..."""` |
| optionale Kommas | Zeilenumbruch reicht |
| haengendes Komma | `[1, 2, ]` |
| Objekt ohne Klammern auf oberster Ebene | `a: 1` |

Plain **verbietet** nichts, was JSON erlaubt.

---

## 6. Fehlermeldungen

`plain::ParseError` (erbt von `std::runtime_error`) hat die Felder `line` und `column` (1-basiert). `what()` liefert `line N, column M: <Meldung>`.

| Meldung | Ursache |
|---|---|
| `unclosed '['` / `unclosed '{'` | Container nicht geschlossen (Position zeigt auf die Öffnung) |
| `unterminated string` | `"` oder `'` nicht geschlossen |
| `unterminated """ string` | `"""` nicht geschlossen |
| `newline in string (use """ for multi-line text)` | Zeilenumbruch in `"..."` oder `'...'` |
| `invalid escape sequence` / `invalid \u escape` / `invalid surrogate pair` | fehlerhafter Escape in `"..."` |
| `expected ':' after key` | Key ohne Doppelpunkt |
| `empty key` | leerer Key ohne Quotes |
| `a key cannot be a multi-line string` | `"""` als Key |
| `expected a value after ':'` | `key:` ohne Wert, oder Wert beginnt mit `#`, oder unquoted Wert erst in der nächsten Zeile |
| `expected a value` | leerer Wert, z. B. `[1,,2]` |
| `unexpected ','` / `unexpected ']'` / `unexpected '}'` | Trennzeichen oder Klammer an falscher Stelle |
| `expected a newline or ',' between entries` | zwei Einträge auf einer Zeile ohne Komma |
| `unexpected content after the top-level value` | Text nach einem Top-Level-Wert, oft ein Tippfehler in der ersten Zeile (Meldung nennt dann `missing ':'`) |

---

## 7. C++-API

Alles liegt in `plain.hpp` im Namespace `plain`. Benötigt C++17.

### 7.1 Überblick

```cpp
namespace plain {
  struct ParseError;   // Parse-Fehler mit line/column
  struct Node;         // ein Wert im Baum
  struct Entry;        // ein Eintrag in einem Container (Key + Wert + Trivia)
  class  Document;     // Wurzel: parse, lesen, ändern, zurückschreiben
  class  Parser;       // intern, wird von Document::parse benutzt
}
```

### 7.2 `Document`

```cpp
static Document parse(std::string_view text);   // wirft ParseError
std::string to_string() const;                  // verlustfreier Text
std::string to_json() const;                    // kompaktes JSON (ohne Kommentare)
```

#### Lesen

```cpp
const Node* find(std::string_view path) const;  // nullptr, wenn nicht vorhanden
Node*       find(std::string_view path);
bool        contains(std::string_view path) const;

std::optional<std::string> get_string(std::string_view path) const;
std::optional<int64_t>     get_int(std::string_view path) const;
std::optional<double>      get_double(std::string_view path) const;
std::optional<bool>        get_bool(std::string_view path) const;
bool                       is_null(std::string_view path) const;
```

| Funktion | Liefert `nullopt` / `false`, wenn ... |
|---|---|
| `get_string` | Pfad fehlt, Wert ist `null` oder ein Container. Zahlen und Bools werden als Text geliefert (`"8080"`, `"true"`). |
| `get_int` | Wert ist keine Zahl oder hat `.`, `e` oder `E` (also `2.5` ist kein Int), oder der Wert ist außerhalb von `int64_t`. |
| `get_double` | Wert ist keine Zahl. Ganzzahlen werden als `double` geliefert. |
| `get_bool` | Wert ist kein Bool. `"true"` in Anführungszeichen ist ein String und liefert `nullopt`. |
| `is_null` | Pfad fehlt oder Wert ist nicht `null`. |

Ein **fehlender Pfad** und ein **Wert mit falschem Typ** sehen für die `get_*`-Funktionen gleich aus. Wer sie unterscheiden will, nutzt `find()` oder `contains()`.

Ein syntaktisch ungültiger Pfad wirft `std::invalid_argument`.

#### Pfad-Syntax

```
name                    Key auf oberster Ebene
server.host             verschachtelt
server.ports[1]         Array-Index
list[0].name            gemischt
a\.b                    Key, der einen Punkt enthält ("a.b")
```

Ein leerer Pfad ist bei `find` die Wurzel, bei `set` und `remove` nicht erlaubt.

#### Schreiben

```cpp
void set(path, const char*);        // String
void set(path, const std::string&); // String
void set(path, bool);               // true / false
void set(path, std::nullptr_t);     // null
void set(path, <integer>);          // Zahl (jeder Ganzzahltyp außer bool)
void set(path, <float/double>);     // Zahl

bool remove(path);                  // true, wenn etwas entfernt wurde
```

`set` legt fehlende Keys und Zwischenobjekte automatisch an. Ein Array-Index gleich der aktuellen Größe hängt ein Element an.

| Ausnahme | Wann |
|---|---|
| `std::invalid_argument` | ungültiger/leerer Pfad; Pfad führt durch einen Skalar; Index auf Nicht-Array; Key auf Nicht-Objekt; NaN/Infinity als Zahl |
| `std::out_of_range` | Index größer als die Array-Größe |

Zahlen werden verlustfrei ausgegeben (kürzeste Darstellung, die zurückgelesen denselben `double` ergibt) und haben bei ganzzahligen Werten ein `.0` (`3.0` bleibt `3.0`).

#### Öffentliche Felder

```cpp
std::string pre;    // Trivia vor dem Root (z. B. Datei-Kommentar)
Node        root;
std::string post;   // Trivia nach einem Root mit Klammern oder Skalar
std::string nl;     // erkanntes Zeilenende: "\n" oder "\r\n"
```

### 7.3 `Node`

```cpp
enum class Kind { Object, Array, String, Number, Bool, Null };

Kind kind;
std::string raw;               // Skalar: exakter Quelltext inkl. Quotes
bool braces;                   // false = Objekt ohne Klammern (nur Root)
std::vector<Entry> entries;    // Kinder bei Object/Array
std::string tail;              // Trivia vor der schließenden Klammer

bool is_container() const;
bool is_null() const;
std::string             text() const;      // dekodierter Text eines Skalars
std::optional<int64_t>  as_int() const;
std::optional<double>   as_double() const;
std::optional<bool>     as_bool() const;
void to_json(std::string& out) const;
```

`text()` entfernt Quotes, löst Escapes auf und verarbeitet `"""`-Strings. Bei Zahlen, Bools und Null liefert es den Quelltext. Bei Containern ist das Ergebnis leer.

### 7.4 `Entry`

```cpp
std::string lead;               // Trivia vor dem Eintrag
std::string key_raw;            // Key im Quelltext (leer bei Arrays)
std::string key;                // dekodierter Key
std::string between;            // Text zwischen Key und Wert, inkl. ':'
std::unique_ptr<Node> value;
std::string post;               // [ws] [,] [ws] [# Kommentar] auf der Zeile
```

### 7.5 Container durchlaufen

```cpp
const plain::Node* servers = doc.find("servers");
if (servers && servers->kind == plain::Node::Kind::Array) {
    for (const auto& e : servers->entries) {
        const plain::Node& item = *e.value;
        // ...
    }
}
```

Bei Objekten ist `e.key` der Key. Der Baum ist öffentlich lesbar. Wer ihn direkt verändert, muss selbst darauf achten, dass die Trivia-Felder zusammenpassen. Für Edits sind `set` und `remove` gedacht.

### 7.6 Vollständiges Beispiel

```cpp
#include <fstream>
#include <iostream>
#include <sstream>
#include "plain.hpp"

int main() {
    std::ifstream in("config.plain");
    std::stringstream ss;
    ss << in.rdbuf();

    try {
        auto doc = plain::Document::parse(ss.str());

        int port = static_cast<int>(doc.get_int("port").value_or(8080));
        std::cout << "port = " << port << "\n";

        doc.set("port", port + 1);
        doc.set("server.tls", true);
        doc.remove("legacy");

        std::ofstream out("config.plain");
        out << doc.to_string();
    } catch (const plain::ParseError& e) {
        std::cerr << "config.plain: " << e.what() << "\n";
        return 1;
    }
}
```

---

## 8. Edit-Verhalten im Detail

Edits ändern nur die betroffene Stelle. Alles andere bleibt Zeichen für Zeichen gleich.

### 8.1 Wert ändern

```plain
port: 8080   # wichtig
```
`doc.set("port", 9090)` ergibt:
```plain
port: 9090   # wichtig
```

Nur der Wert wird ersetzt. Leerzeichen und Kommentar daneben bleiben. Ersetzt man einen Container durch einen Skalar (oder umgekehrt), gehen die Kommentare **innerhalb** des alten Wertes verloren.

### 8.2 Quoting beim Schreiben von Strings

Ein String wird nur gequotet, wenn es nötig ist. Quotes sind nötig bei:

- leerem String, führendem/nachfolgendem Leerzeichen,
- Text, der wie `true`, `false`, `null` oder eine Zahl aussieht,
- Text, der mit `" ' [ { #` oder `, ] }` beginnt,
- Text, der `,` `]` `}` oder ` #` enthält,
- Steuerzeichen und Zeilenumbrüchen (werden als `\n` usw. escaped).

Stilregeln:

- War der **alte** Wert in `"..."` geschrieben, bleibt auch der neue in `"..."`.
- Sind in einem Objekt **alle** Keys in `"..."` geschrieben (JSON-Stil), werden neue Keys und neue String-Werte dort ebenfalls gequotet.
- Mehrzeilige Strings werden als `"...\n..."` geschrieben, nicht als `"""`.

### 8.3 Einfügen

| Situation | Ergebnis |
|---|---|
| Objekt ohne Klammern (Top-Level) | neue Zeile am Ende, gleiche Einrückung wie die letzte Zeile, das Zeilenende der Datei wird erkannt |
| mehrzeiliger Container | neue Zeile nach dem letzten Eintrag, Einrückung der Geschwister |
| mehrzeiliger Container mit Kommas | fehlendes Komma wird beim bisher letzten Eintrag ergänzt; war dort ein haengendes Komma, bekommt der neue ebenfalls eines |
| einzeiliger Container (`[1, 2]`) | `[1, 2, 3]`, Abstände wie beim Nachbarn |
| letzter Eintrag hat einen Kommentar | neue Zeile, damit der Kommentar nicht den neuen Eintrag verschluckt |
| leerer Container `{}` | wird mehrzeilig aufgeklappt, Einrückung um 2 Leerzeichen |
| leere Datei oder nur Kommentare | Eintrag wird nach den Kommentaren angefügt |
| fehlende Zwischenobjekte | werden angelegt (`db.primary.host` erzeugt zwei verschachtelte Objekte) |

Beispiel:

```cpp
plain::Document n;
n.set("db.primary.host", "localhost");
n.set("db.primary.port", 5432);
```
```plain
db: {
  primary: {
    host: localhost
    port: 5432
  }
}
```

### 8.4 Löschen

`remove(path)` entfernt einen Eintrag **zusammen mit**:

- seinem Kommentar am Zeilenende (`port: 80   # trailing`),
- den Kommentaren **direkt** darüber.

Kommentare, die durch eine **Leerzeile** vom Eintrag getrennt sind, bleiben erhalten, denn sie sind meist Abschnittsüberschriften oder allgemeine Hinweise.

```plain
a: 1

# Allgemeiner Hinweis

# gehoert zu port
port: 80   # trailing
b: 2
```
Nach `doc.remove("port")`:
```plain
a: 1

# Allgemeiner Hinweis

b: 2
```

Weitere Details:

- In einzeiligen Containern wird auch das Komma sauber entfernt (`[1, 2, 3]` ergibt nach dem Löschen von `3` ein `[1, 2]`, kein `[1, 2,]`).
- Beim Löschen aus einem Array rücken die Indizes nach.
- `remove` gibt `false` zurück, wenn der Pfad nicht existiert.

---

## 9. Wie die Kommentar-Erhaltung funktioniert

Die meisten Parser bauen einen AST und werfen Whitespace und Kommentare weg. Plain baut stattdessen einen verlustfreien Syntaxbaum (CST):

```
Entry:  [ lead ][ key_raw ][ between ][ value ][ post ]
         \n\n# Hinweis\n    port       : (space)  8080     (space)(space)# wichtig
```

- **`lead`:** alles zwischen dem vorherigen Eintrag und diesem: Zeilenumbrüche, Leerzeilen, Kommentarzeilen, Einrückung.
- **`post`:** alles nach dem Wert **auf derselben Zeile**: Komma und/oder Kommentar. Ein Kommentar am Zeilenende gehört dadurch zum Eintrag davor.
- **`tail`:** alles zwischen dem letzten Eintrag und der schließenden Klammer bzw. dem Dateiende.
- **`Document::pre`:** alles vor dem Root, etwa ein Datei-Header-Kommentar.

`to_string()` schreibt diese Teile einfach in Reihenfolge hintereinander. Dadurch gilt:

```
Document::parse(text).to_string() == text      // für jeden gültigen Text, byte-genau
```

Beim Editieren werden nur einzelne Felder dieser Struktur ersetzt oder Einträge ein- bzw. ausgefügt. Der Rest wird nie angefasst.

Das Prinzip ist aus `toml_edit` (Rust), `ruamel.yaml` (Python) und dem Roslyn-/rowan-Ansatz bekannt.

---

## 10. Bauen und Testen

Dateien:

| Datei | Inhalt |
|---|---|
| `plain.hpp` | die Bibliothek (Single-Header, nur Standardbibliothek) |
| `test.cpp` | Tests und Fuzz-Test |
| `PLAIN.md` | dieses Dokument |

Einbinden: `plain.hpp` ins Projekt kopieren und `#include "plain.hpp"`. Compiler mit C++17.

Tests ausführen:

```bash
g++ -std=c++17 -Wall -Wextra -O2 test.cpp -o plain_test
./plain_test
```

Mit Sanitizern:

```bash
g++ -std=c++17 -Wall -Wextra -O1 -fsanitize=address,undefined test.cpp -o plain_test
./plain_test
```

Die Tests prüfen unter anderem:

- Byte-genaues Roundtrip (inkl. CRLF, BOM, Kommentare an allen Stellen, JSON-Dateien),
- Typ-Erkennung und Wert-Dekodierung (Escapes, `'...'`, `"""`),
- Ändern, Einfügen, Löschen mit Kommentar-Erhaltung,
- JSON-Stil beim Einfügen,
- alle Fehlermeldungen,
- einen Fuzz-Test: zufällig verstümmelte Eingaben dürfen nie abstürzen, und jede noch parsebare Eingabe muss byte-genau zurückkommen.

---

## 11. Grenzen und Designentscheidungen

### Bewusst nicht enthalten

| Feature | Grund |
|---|---|
| Einrückung als Syntax (wie YAML) | Hauptfehlerquelle und erschwert automatisches Editieren |
| Datums-/Zeit-Typen | bleiben Strings, Auflösung liegt in der Anwendung |
| Includes, Variablen, Referenzen | "simple" bleibt simple |
| Blockkommentare | ein Kommentarstil reicht |
| `key:` ohne Wert als `null` | mehrdeutig, stattdessen `key: null` |
| `key { ... }` ohne Doppelpunkt | könnte später ergänzt werden |

### Einschränkungen der Implementierung

- **`set` schreibt nur Skalare.** Container entstehen indirekt über Pfade (`a.b.c`, `list[0]`).
- **Suche ist linear.** Ein Key-Lookup durchläuft die Einträge des Containers. Für Config-Dateien kein Problem, für Dateien mit Hunderttausenden Keys schon.
- **Keine Tiefenbegrenzung.** Der Parser ist rekursiv, extrem tief verschachtelte Eingaben können den Stack erschöpfen.
- **Kein UTF-8-Prüfung.** Bytes werden durchgereicht. `\u`-Escapes erzeugen gültiges UTF-8.
- **Doppelte Keys** werden nicht gemeldet. `find`/`set`/`remove` treffen den ersten.
- **Zahlenausgabe** nutzt `snprintf`/`strtod` und ist damit von der C-Locale abhängig. In Programmen, die eine Locale mit Komma als Dezimaltrennzeichen setzen, ist das ein Risiko.
- **Nicht thread-sicher** bei gleichzeitigem Schreiben auf dasselbe `Document`. Gleichzeitiges Lesen ist unproblematisch.
- **`get_int` und große Zahlen:** Werte außerhalb von `int64_t` liefern `nullopt`, sind aber über `raw` oder `get_double` zugänglich.

### Designentscheidungen im Überblick

1. **Klammern statt Einrückung:** Whitespace ist reine Formatierung.
2. **Kommas optional:** Zeilenumbruch trennt Einträge, dadurch bleibt JSON ein Teilmenge.
3. **Typen nur bei exakten Treffern:** `no`, `yes`, `on`, `off`, `1.2.3`, `007` sind Strings.
4. **Fehler statt Raten:** Mehrdeutige Fälle (`color: #fff`, `key:` ohne Wert) sind Fehler mit hilfreicher Meldung.
5. **Verlustfrei vor hübsch:** Der Parser normalisiert nie. Jede Änderung ist ein gezielter, lokaler Eingriff.

---

## 12. FAQ

**Warum wird `version: 1.2.3` ein String, aber `version: 1.2` eine Zahl?**
`1.2` entspricht der JSON-Zahlengrammatik, `1.2.3` nicht. Will man `1.2` als String, schreibt man `"1.2"`.

**Wie bekomme ich einen String, der mit `#` oder `[` beginnt?**
In Anführungszeichen: `color: "#fff"`, `note: "[wichtig]"`.

**Kann ein Wert ein Komma enthalten?**
Auf oberster Ebene ohne Klammern ja (`title: Hallo, Welt`). Innerhalb von `[ ]` und `{ }` muss er gequotet werden: `["Hallo, Welt"]`.

**Was passiert mit meinen Kommentaren, wenn ich `set` aufrufe?**
Sie bleiben. Nur beim **Ersetzen eines Containers** gehen Kommentare **innerhalb** des alten Containers verloren.

**Normalisiert `to_string()` meine Formatierung?**
Nein. Ohne Edits kommt exakt der Eingabetext zurück.

**Kann ich eine JSON-Datei laden und als Plain speichern?**
Sie ist bereits gültiges Plain. `parse` und `to_string` liefern denselben Text. Beim Einfügen neuer Einträge bleibt der JSON-Stil erhalten.

**Wie wandle ich Plain in JSON um?**
`doc.to_json()` liefert kompaktes JSON. Kommentare entfallen dabei naturgemäß.

**Wie unterscheide ich einen fehlenden Key von `null`?**
`doc.contains("x")` oder `doc.find("x")` prüfen die Existenz, `doc.is_null("x")` prüft auf `null`.

**Wie ändere ich einen Key, der einen Punkt enthält?**
Mit Backslash maskieren: `doc.set("a\\.b", 1)` (im C++-String doppelt escaped).
