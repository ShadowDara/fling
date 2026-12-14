#include <iostream>
#include <random>
#include "plain.hpp"

static int failures = 0;
#define CHECK_EQ(a, b)                                                                   \
    do {                                                                                 \
        std::string _a = (a), _b = (b);                                                  \
        if (_a != _b) {                                                                  \
            ++failures;                                                                  \
            std::cerr << "FAIL line " << __LINE__ << "\n--- got ---\n" << _a             \
                      << "\n--- expected ---\n" << _b << "\n";                           \
        }                                                                                \
    } while (0)

static void roundtrip(const std::string& s) {
    auto d = plain::Document::parse(s);
    CHECK_EQ(d.to_string(), s);
}

int main() {
    const std::string sample = R"(# Projekt-Config
name: Mein Projekt
version: 1.2.3          # kein Zahlenformat -> String
debug: true
port: 8080   # wichtig
timeout: 2.5
proxy: null
answer: no

tags: [web, api, "mit, komma"]

# Der Server
server: {
  host: localhost
  ports: [80, 443]
  url: https://example.com/path?x=1
}

description: """
  Mehrzeiliger Text
  ohne Escape-Chaos
"""
)";

    // 1. Byte-genaues Roundtrip
    roundtrip(sample);

    // 2. Lesen + Typen
    auto d = plain::Document::parse(sample);
    CHECK_EQ(*d.get_string("name"), "Mein Projekt");
    CHECK_EQ(*d.get_string("version"), "1.2.3");
    CHECK_EQ(d.find("version")->kind == plain::Node::Kind::String ? "string" : "other", "string");
    CHECK_EQ(*d.get_bool("debug") ? "true" : "false", "true");
    CHECK_EQ(std::to_string(*d.get_int("port")), "8080");
    CHECK_EQ(std::to_string(*d.get_double("timeout")), "2.500000");
    CHECK_EQ(d.is_null("proxy") ? "null" : "x", "null");
    CHECK_EQ(*d.get_string("answer"), "no");  // kein Norway-Problem
    CHECK_EQ(*d.get_string("tags[2]"), "mit, komma");
    CHECK_EQ(*d.get_string("server.url"), "https://example.com/path?x=1");
    CHECK_EQ(std::to_string(*d.get_int("server.ports[1]")), "443");
    CHECK_EQ(*d.get_string("description"), "Mehrzeiliger Text\nohne Escape-Chaos");

    // 3. Wert aendern: Kommentar daneben bleibt
    d.set("port", 9090);
    d.set("version", "2.0.0");
    d.set("server.host", "example.org");
    d.set("debug", false);
    std::string expected = sample;
    auto rep = [&](const std::string& a, const std::string& b) {
        size_t p = expected.find(a);
        if (p == std::string::npos) { std::cerr << "test bug: " << a << "\n"; ++failures; return; }
        expected.replace(p, a.size(), b);
    };
    rep("port: 8080   # wichtig", "port: 9090   # wichtig");
    rep("version: 1.2.3          #", "version: 2.0.0          #");
    rep("host: localhost", "host: example.org");
    rep("debug: true", "debug: false");
    CHECK_EQ(d.to_string(), expected);

    // 4. Neue Keys: Einrueckung wird uebernommen
    d.set("server.tls", true);
    rep("  url: https://example.com/path?x=1\n}", "  url: https://example.com/path?x=1\n  tls: true\n}");
    CHECK_EQ(d.to_string(), expected);
    auto d2 = plain::Document::parse(sample);
    d2.set("author", "Max Mustermann");
    CHECK_EQ(d2.to_string(), sample + "author: Max Mustermann\n");

    // 5. Strings, die Quotes brauchen
    plain::Document q;
    q.set("a", "123");
    q.set("b", "true");
    q.set("c", "hello # world");
    q.set("d", "x, y");
    q.set("e", "line1\nline2");
    q.set("f", "");
    q.set("g", 1.5);
    q.set("h", nullptr);
    CHECK_EQ(q.to_string(),
             "a: \"123\"\nb: \"true\"\nc: \"hello # world\"\nd: \"x, y\"\ne: \"line1\\nline2\"\nf: \"\"\ng: 1.5\nh: null\n");
    auto q2 = plain::Document::parse(q.to_string());
    CHECK_EQ(*q2.get_string("e"), "line1\nline2");
    CHECK_EQ(*q2.get_string("a"), "123");
    CHECK_EQ(q2.find("a")->kind == plain::Node::Kind::String ? "string" : "other", "string");

    // 6. Verschachtelte Pfade anlegen
    plain::Document n;
    n.set("db.primary.host", "localhost");
    n.set("db.primary.port", 5432);
    n.set("list[0]", 1);
    n.set("list[1]", 2);
    CHECK_EQ(n.to_string(),
             "db: {\n  primary: {\n    host: localhost\n    port: 5432\n  }\n}\nlist: [\n  1\n  2\n]\n");
    CHECK_EQ(plain::Document::parse(n.to_string()).to_json(),
             "{\"db\":{\"primary\":{\"host\":\"localhost\",\"port\":5432}},\"list\":[1,2]}");

    // 7. Inline-Container
    {
        auto x = plain::Document::parse("a: [1, 2]\nb: { x: 1 }\n");
        x.set("a[2]", 3);
        x.set("b.y", 2);
        CHECK_EQ(x.to_string(), "a: [1, 2, 3]\nb: { x: 1, y: 2 }\n");
        x.remove("a[2]");
        x.remove("b.y");
        CHECK_EQ(x.to_string(), "a: [1, 2]\nb: { x: 1 }\n");
        x.remove("a[0]");
        CHECK_EQ(x.to_string(), "a: [2]\nb: { x: 1 }\n");
    }

    // 8. Loeschen: Kommentare am Eintrag verschwinden, abgetrennte bleiben
    {
        std::string src =
            "a: 1\n"
            "\n"
            "# Allgemeiner Hinweis\n"
            "\n"
            "# gehoert zu port\n"
            "port: 80   # trailing\n"
            "b: 2\n";
        auto x = plain::Document::parse(src);
        CHECK_EQ(x.to_string(), src);
        CHECK_EQ(x.remove("port") ? "ok" : "no", "ok");
        CHECK_EQ(x.to_string(), "a: 1\n\n# Allgemeiner Hinweis\n\nb: 2\n");
        CHECK_EQ(x.remove("nope") ? "ok" : "no", "no");
    }

    // 9. JSON ist gueltig (Superset)
    {
        std::string json = R"({
  "name": "x",
  "n": [1, -2.5e3, 0, true, false, null],
  "o": {"a": {}, "b": []},
  "s": "tab\t \u00e4 \ud83d\ude00 \"q\"",
  "k": 1
})";
        roundtrip(json);
        auto j = plain::Document::parse(json);
        CHECK_EQ(j.to_json(),
                 "{\"name\":\"x\",\"n\":[1,-2.5e3,0,true,false,null],\"o\":{\"a\":{},\"b\":[]},"
                 "\"s\":\"tab\\t \xC3\xA4 \xF0\x9F\x98\x80 \\\"q\\\"\",\"k\":1}");
        j.set("k", 2);
        j.set("added", "yes");
        CHECK_EQ(j.to_string().substr(j.to_string().size() - 26),
                 "\"k\": 2,\n  \"added\": \"yes\"\n}");
        roundtrip("42");
        roundtrip("\"hallo\"");
        roundtrip("[1,2,3]");
        roundtrip("  # c\n[ ]  # d\n");
    }

    // 10. Weitere Roundtrips (CRLF, Kommentare ueberall, Sonderfaelle)
    roundtrip("");
    roundtrip("# nur Kommentar");
    roundtrip("\xEF\xBB\xBF" "a: 1\r\nb: [1, 2] # x\r\n");
    roundtrip("a:\n  {\n    b: 1 # c\n  }\n");
    roundtrip("a: 'C:\\pfad\\datei'\n");
    roundtrip("\"quoted key\" : 1\nother key: 2\n");
    roundtrip("x: [\n  # kommentar\n  1, # eins\n  2\n  # ende\n]\n");
    roundtrip("url: http://x.y/#frag\ncolor: \"#fff\"\n");
    roundtrip("a: \"\"\"einzeilig\"\"\"\n");
    {
        auto x = plain::Document::parse("a: 'C:\\pfad'\nb: \"\"\"einzeilig\"\"\"\nurl: http://x.y/#frag\n");
        CHECK_EQ(*x.get_string("a"), "C:\\pfad");
        CHECK_EQ(*x.get_string("b"), "einzeilig");
        CHECK_EQ(*x.get_string("url"), "http://x.y/#frag");
    }

    // 11. CRLF beim Einfuegen
    {
        auto x = plain::Document::parse("a: 1\r\nb: 2\r\n");
        x.set("c", 3);
        CHECK_EQ(x.to_string(), "a: 1\r\nb: 2\r\nc: 3\r\n");
    }

    // 12. Fehler
    auto expect_error = [&](const std::string& src, const std::string& needle) {
        try {
            plain::Document::parse(src);
            ++failures;
            std::cerr << "FAIL expected error for: " << src << "\n";
        } catch (const plain::ParseError& e) {
            if (std::string(e.what()).find(needle) == std::string::npos) {
                ++failures;
                std::cerr << "FAIL wrong error: " << e.what() << " (wanted '" << needle << "')\n";
            }
        }
    };
    expect_error("a: [1, 2\n", "unclosed '['");
    expect_error("a: {\n  b: 1\n", "unclosed '{'");
    expect_error("a: \"abc\n", "newline in string");
    expect_error("a: \"\\x\"\n", "invalid escape");
    expect_error("a:\nb: 1\n", "expected a value after ':'");
    expect_error("color: #fff\n", "expected a value after ':'");
    expect_error("a: [1 2 }", "expected a newline or ','");
    expect_error("x: {a: \"1\" b: 2}", "expected a newline or ','");
    expect_error("a: [1, }", "unexpected '}'");
    expect_error("name Mein Projekt\nport: 1\n", "missing ':'");
    expect_error("a: [,]", "unexpected ','");

    // 13. Fuzz: jede Eingabe, die sich parsen laesst, muss byte-genau zurueckkommen
    {
        std::mt19937 rng(12345);
        const std::string alphabet = "ab1 :,#\n\t{}[]\"'\\-.e";
        int parsed = 0;
        for (int i = 0; i < 20000; ++i) {
            std::string s = sample;
            int muts = 1 + static_cast<int>(rng() % 4);
            for (int m = 0; m < muts && !s.empty(); ++m) {
                size_t pos = rng() % s.size();
                switch (rng() % 3) {
                    case 0: s.erase(pos, 1 + rng() % 3); break;
                    case 1: s.insert(s.begin() + pos, alphabet[rng() % alphabet.size()]); break;
                    default: s[pos] = alphabet[rng() % alphabet.size()]; break;
                }
            }
            try {
                auto x = plain::Document::parse(s);
                ++parsed;
                if (x.to_string() != s) { ++failures; std::cerr << "FUZZ roundtrip fail:\n" << s << "\n"; break; }
                x.set("zz.new", 1);  // Editieren darf nie abstuerzen
                x.remove("server");
                plain::Document::parse(x.to_string());  // Ergebnis muss wieder parsebar sein
            } catch (const plain::ParseError&) {
            }
        }
        std::cout << "fuzz: " << parsed << " parsebare Mutationen ok\n";
    }

    if (failures == 0) std::cout << "alle Tests ok\n";
    return failures ? 1 : 0;
}
