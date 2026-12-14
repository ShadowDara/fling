// plain.hpp - verlustfreier Parser + Editor fuer die "Plain" Config-Sprache
// C++17, Single-Header, keine Abhaengigkeiten.
//
// Garantie:  Document::parse(text).to_string() == text   (byte-genau)
// Edits (set / remove) aendern nur den betroffenen Eintrag, Kommentare und
// Formatierung der uebrigen Datei bleiben unangetastet.
#pragma once

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace plain {

// ---------------------------------------------------------------------------
// Fehler
// ---------------------------------------------------------------------------
struct ParseError : std::runtime_error {
    size_t line, column;
    ParseError(const std::string& msg, size_t l, size_t c)
        : std::runtime_error("line " + std::to_string(l) + ", column " + std::to_string(c) + ": " + msg),
          line(l), column(c) {}
};

// ---------------------------------------------------------------------------
// Syntaxbaum (CST)
//
// Jeder Eintrag speichert den Text VOR sich (lead), den Text zwischen Key und
// Wert (between) und den Text DANACH auf derselben Zeile (post: Komma und/oder
// Kommentar). Alles, was kein Token ist, steckt also als "Trivia" im Baum.
// ---------------------------------------------------------------------------
struct Entry;

struct Node {
    enum class Kind { Object, Array, String, Number, Bool, Null };

    Kind kind = Kind::Null;
    std::string raw;             // Skalare: exakter Quelltext (inkl. Quotes)
    bool braces = true;          // false = impliziter Top-Level-Objekt ohne { }
    std::vector<Entry> entries;  // Container
    std::string tail;            // Trivia vor der schliessenden Klammer / EOF

    bool is_container() const { return kind == Kind::Object || kind == Kind::Array; }
    bool is_null() const { return kind == Kind::Null; }

    std::string text() const;                 // dekodierter Text eines Skalars
    std::optional<int64_t> as_int() const;
    std::optional<double> as_double() const;
    std::optional<bool> as_bool() const;
    void to_json(std::string& out) const;
};

struct Entry {
    std::string lead;     // Whitespace/Kommentare/Zeilenumbrueche vor dem Eintrag
    std::string key_raw;  // Key im Quelltext (leer bei Arrays)
    std::string key;      // dekodierter Key
    std::string between;  // Text zwischen Key-Ende und Wert-Anfang (inkl. ':')
    std::unique_ptr<Node> value;
    std::string post;     // [ws] [','] [ws] [# Kommentar]  (gleiche Zeile)
};

// ---------------------------------------------------------------------------
// Hilfsfunktionen
// ---------------------------------------------------------------------------
namespace detail {

inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_hws(char c) { return c == ' ' || c == '\t'; }
inline bool contains(const std::string& s, char c) { return s.find(c) != std::string::npos; }
inline bool is_blank(std::string_view s) {
    for (char c : s)
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    return true;
}

// Beginnt der post-Text mit einem Trenn-Komma? (Ein Komma im Kommentar zaehlt nicht.)
inline bool has_sep_comma(const std::string& post) {
    size_t i = 0;
    while (i < post.size() && is_hws(post[i])) ++i;
    return i < post.size() && post[i] == ',';
}

inline bool is_json_number(std::string_view s) {
    size_t i = 0, n = s.size();
    if (i < n && s[i] == '-') ++i;
    if (i >= n) return false;
    if (s[i] == '0') ++i;
    else if (s[i] >= '1' && s[i] <= '9') { while (i < n && is_digit(s[i])) ++i; }
    else return false;
    if (i < n && s[i] == '.') {
        ++i;
        size_t st = i;
        while (i < n && is_digit(s[i])) ++i;
        if (i == st) return false;
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
        if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
        size_t st = i;
        while (i < n && is_digit(s[i])) ++i;
        if (i == st) return false;
    }
    return i == n;
}

// Typ eines UNQUOTED Werts: nur exakte Treffer sind kein String.
inline Node::Kind classify(std::string_view raw) {
    if (raw == "true" || raw == "false") return Node::Kind::Bool;
    if (raw == "null") return Node::Kind::Null;
    if (is_json_number(raw)) return Node::Kind::Number;
    return Node::Kind::String;
}

inline void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

inline int hex4(std::string_view s, size_t pos) {
    if (pos + 4 > s.size()) return -1;
    int v = 0;
    for (size_t i = 0; i < 4; ++i) {
        char c = s[pos + i];
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = 10 + c - 'a';
        else if (c >= 'A' && c <= 'F') d = 10 + c - 'A';
        else return -1;
        v = v * 16 + d;
    }
    return v;
}

// raw inkl. umschliessender Anfuehrungszeichen. Wirft std::invalid_argument.
inline std::string decode_quoted(std::string_view raw) {
    std::string out;
    for (size_t i = 1; i + 1 < raw.size(); ++i) {
        char c = raw[i];
        if (c != '\\') { out += c; continue; }
        if (++i + 1 >= raw.size()) throw std::invalid_argument("dangling backslash");
        switch (raw[i]) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                int cp = hex4(raw, i + 1);
                if (cp < 0) throw std::invalid_argument("invalid \\u escape");
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    int lo = (i + 2 < raw.size() && raw[i + 1] == '\\' && raw[i + 2] == 'u') ? hex4(raw, i + 3) : -1;
                    if (lo < 0xDC00 || lo > 0xDFFF) throw std::invalid_argument("invalid surrogate pair");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 6;
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    throw std::invalid_argument("invalid surrogate pair");
                }
                append_utf8(out, static_cast<uint32_t>(cp));
                break;
            }
            default: throw std::invalid_argument("invalid escape sequence");
        }
    }
    return out;
}

inline std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> out;
    size_t st = 0;
    for (;;) {
        size_t nl = s.find('\n', st);
        if (nl == std::string::npos) { out.push_back(s.substr(st)); break; }
        out.push_back(s.substr(st, nl - st));
        st = nl + 1;
    }
    return out;
}

// """ ... """  : keine Escapes, gemeinsame Einrueckung wird entfernt.
inline std::string decode_triple(const std::string& raw) {
    std::string body = raw.substr(3, raw.size() - 6);
    if (body.compare(0, 2, "\r\n") == 0) body.erase(0, 2);
    else if (!body.empty() && body[0] == '\n') body.erase(0, 1);
    else return body;  // einzeilige Form: """text"""
    auto lines = split_lines(body);
    for (auto& l : lines)
        if (!l.empty() && l.back() == '\r') l.pop_back();
    if (!lines.empty() && is_blank(lines.back())) lines.pop_back();  // Zeile mit schliessendem """
    size_t min_indent = std::string::npos;
    for (auto& l : lines) {
        if (is_blank(l)) continue;
        size_t k = 0;
        while (k < l.size() && is_hws(l[k])) ++k;
        if (k < min_indent) min_indent = k;
    }
    if (min_indent == std::string::npos) min_indent = 0;
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) out += '\n';
        const std::string& l = lines[i];
        size_t k = 0;
        while (k < l.size() && k < min_indent && is_hws(l[k])) ++k;
        out.append(l, k, std::string::npos);
    }
    return out;
}

inline std::string encode_quoted(const std::string& t) {
    std::string out = "\"";
    for (unsigned char c : t) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else out += static_cast<char>(c);
        }
    }
    out += '"';
    return out;
}

// Darf der String ohne Anfuehrungszeichen geschrieben werden?
inline bool safe_unquoted_value(const std::string& t) {
    if (t.empty() || is_hws(t.front()) || is_hws(t.back())) return false;
    switch (t.front()) {
        case '"': case '\'': case '[': case '{': case '#': case ',': case ']': case '}': return false;
        default: break;
    }
    for (size_t i = 0; i < t.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(t[i]);
        if (c < 0x20 || c == 0x7f) return false;
        if (c == ',' || c == ']' || c == '}') return false;
        if (c == '#' && i > 0 && is_hws(t[i - 1])) return false;
    }
    return classify(t) == Node::Kind::String;
}

inline std::string encode_string(const std::string& t, bool force_quote) {
    if (!force_quote && safe_unquoted_value(t)) return t;
    return encode_quoted(t);
}

inline bool is_key_stop(char c) { return std::strchr(":,{}[]#\"'\n", c) != nullptr && c != '\0'; }

inline std::string encode_key(const std::string& k) {
    bool ok = !k.empty() && !is_hws(k.front()) && !is_hws(k.back());
    for (unsigned char c : k)
        if (c < 0x20 || c == 0x7f || is_key_stop(static_cast<char>(c))) ok = false;
    return ok ? k : encode_quoted(k);
}

inline std::string format_double(double d) {
    if (!std::isfinite(d)) throw std::invalid_argument("NaN/Infinity cannot be represented");
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.15g", d);
    if (std::strtod(buf, nullptr) != d) std::snprintf(buf, sizeof buf, "%.17g", d);
    std::string s = buf;
    if (s.find_first_of(".eE") == std::string::npos) s += ".0";
    return s;
}

// Einrueckung der Zeile, in der ein Eintrag beginnt
inline std::string indent_of_lead(const std::string& lead, const std::string& fallback) {
    size_t nl = lead.rfind('\n');
    if (nl == std::string::npos) return fallback;
    size_t i = nl + 1, j = i;
    while (j < lead.size() && is_hws(lead[j])) ++j;
    return lead.substr(i, j - i);
}

// Welcher Teil des lead-Textes eines geloeschten Eintrags bleibt stehen?
// Kommentare direkt ueber dem Eintrag gehoeren zu ihm; was durch eine
// Leerzeile abgetrennt ist, bleibt erhalten.
inline std::string kept_lead(const std::string& lead) {
    auto pcs = split_lines(lead);
    std::string r;
    if (pcs.size() > 1) {
        long kk = -1;
        for (size_t j = 1; j + 1 < pcs.size(); ++j)
            if (is_blank(pcs[j])) kk = static_cast<long>(j);
        r = pcs[0];
        for (long j = 1; j <= kk; ++j) r += "\n" + pcs[static_cast<size_t>(j)];
    }
    if (!r.empty() && r.back() == '\r') r.pop_back();
    return r;
}

struct Seg {
    bool is_index = false;
    std::string key;
    size_t index = 0;
};

// Pfad-Syntax:  server.ports[1].name   ('\.' maskiert einen Punkt im Key)
inline std::vector<Seg> parse_path(std::string_view p) {
    std::vector<Seg> out;
    std::string cur;
    bool have = false;
    auto flush = [&] {
        if (have) { Seg s; s.key = cur; out.push_back(std::move(s)); }
        cur.clear();
        have = false;
    };
    for (size_t i = 0; i < p.size(); ++i) {
        char c = p[i];
        if (c == '\\' && i + 1 < p.size()) { cur += p[++i]; have = true; }
        else if (c == '.') {
            if (!have && (out.empty() || !out.back().is_index)) throw std::invalid_argument("invalid path");
            flush();
        } else if (c == '[') {
            flush();
            size_t j = i + 1, st = j;
            while (j < p.size() && is_digit(p[j])) ++j;
            if (j == st || j >= p.size() || p[j] != ']') throw std::invalid_argument("invalid array index in path");
            Seg s;
            s.is_index = true;
            s.index = static_cast<size_t>(std::strtoull(std::string(p.substr(st, j - st)).c_str(), nullptr, 10));
            out.push_back(std::move(s));
            i = j;
        } else { cur += c; have = true; }
    }
    flush();
    return out;
}

inline void write(const Node& n, std::string& out) {
    if (!n.is_container()) { out += n.raw; return; }
    const bool obj = n.kind == Node::Kind::Object;
    if (n.braces) out += obj ? '{' : '[';
    for (const Entry& e : n.entries) {
        out += e.lead;
        if (obj) { out += e.key_raw; out += e.between; }
        write(*e.value, out);
        out += e.post;
    }
    out += n.tail;
    if (n.braces) out += obj ? '}' : ']';
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Node-Methoden
// ---------------------------------------------------------------------------
inline std::string Node::text() const {
    if (kind == Kind::String && !raw.empty()) {
        if (raw.size() >= 6 && raw.compare(0, 3, "\"\"\"") == 0) return detail::decode_triple(raw);
        if (raw[0] == '"') return detail::decode_quoted(raw);
        if (raw[0] == '\'') return raw.substr(1, raw.size() - 2);
    }
    return raw;
}

inline std::optional<int64_t> Node::as_int() const {
    if (kind != Kind::Number || raw.find_first_of(".eE") != std::string::npos) return std::nullopt;
    errno = 0;
    long long v = std::strtoll(raw.c_str(), nullptr, 10);
    if (errno == ERANGE) return std::nullopt;
    return static_cast<int64_t>(v);
}

inline std::optional<double> Node::as_double() const {
    if (kind != Kind::Number) return std::nullopt;
    return std::strtod(raw.c_str(), nullptr);
}

inline std::optional<bool> Node::as_bool() const {
    if (kind != Kind::Bool) return std::nullopt;
    return raw == "true";
}

inline void Node::to_json(std::string& out) const {
    switch (kind) {
        case Kind::Object:
            out += '{';
            for (size_t i = 0; i < entries.size(); ++i) {
                if (i) out += ',';
                out += detail::encode_quoted(entries[i].key);
                out += ':';
                entries[i].value->to_json(out);
            }
            out += '}';
            break;
        case Kind::Array:
            out += '[';
            for (size_t i = 0; i < entries.size(); ++i) {
                if (i) out += ',';
                entries[i].value->to_json(out);
            }
            out += ']';
            break;
        case Kind::String: out += detail::encode_quoted(text()); break;
        default: out += raw; break;
    }
}

// ---------------------------------------------------------------------------
// Document
// ---------------------------------------------------------------------------
class Document {
public:
    std::string pre;   // Trivia vor dem Root (z.B. Datei-Kommentar)
    Node root;
    std::string post;  // Trivia nach einem geklammerten/skalaren Root
    std::string nl = "\n";

    Document() {
        root.kind = Node::Kind::Object;
        root.braces = false;
    }

    static Document parse(std::string_view text);  // wirft ParseError

    std::string to_string() const {
        std::string out = pre;
        detail::write(root, out);
        out += post;
        return out;
    }
    std::string to_json() const {
        std::string o;
        root.to_json(o);
        return o;
    }

    // --- Lesen -------------------------------------------------------------
    Node* find(std::string_view path) {
        Node* cur = &root;
        for (const auto& sg : detail::parse_path(path)) {
            if (sg.is_index) {
                if (cur->kind != Node::Kind::Array || sg.index >= cur->entries.size()) return nullptr;
                cur = cur->entries[sg.index].value.get();
            } else {
                if (cur->kind != Node::Kind::Object) return nullptr;
                Node* next = nullptr;
                for (auto& e : cur->entries)
                    if (e.key == sg.key) { next = e.value.get(); break; }
                if (!next) return nullptr;
                cur = next;
            }
        }
        return cur;
    }
    const Node* find(std::string_view path) const { return const_cast<Document*>(this)->find(path); }

    bool contains(std::string_view path) const { return find(path) != nullptr; }

    // String-Wert; Zahlen/Bools werden als Text geliefert. null/Container -> nullopt
    std::optional<std::string> get_string(std::string_view path) const {
        const Node* n = find(path);
        if (!n || n->is_container() || n->is_null()) return std::nullopt;
        return n->text();
    }
    std::optional<int64_t> get_int(std::string_view path) const {
        const Node* n = find(path);
        return n ? n->as_int() : std::nullopt;
    }
    std::optional<double> get_double(std::string_view path) const {
        const Node* n = find(path);
        return n ? n->as_double() : std::nullopt;
    }
    std::optional<bool> get_bool(std::string_view path) const {
        const Node* n = find(path);
        return n ? n->as_bool() : std::nullopt;
    }
    bool is_null(std::string_view path) const {
        const Node* n = find(path);
        return n && n->is_null();
    }

    // --- Schreiben (Kommentare/Formatierung bleiben erhalten) ---------------
    // Legt fehlende Keys/Objekte an. Index == size haengt an einem Array an.
    void set(std::string_view path, const char* v) { set_impl(path, {Node::Kind::String, v}); }
    void set(std::string_view path, const std::string& v) { set_impl(path, {Node::Kind::String, v}); }
    void set(std::string_view path, bool v) { set_impl(path, {Node::Kind::Bool, v ? "true" : "false"}); }
    void set(std::string_view path, std::nullptr_t) { set_impl(path, {Node::Kind::Null, "null"}); }
    template <class T, std::enable_if_t<std::is_integral<T>::value && !std::is_same<T, bool>::value, int> = 0>
    void set(std::string_view path, T v) {
        set_impl(path, {Node::Kind::Number, std::to_string(v)});
    }
    template <class T, std::enable_if_t<std::is_floating_point<T>::value, int> = 0>
    void set(std::string_view path, T v) {
        set_impl(path, {Node::Kind::Number, detail::format_double(static_cast<double>(v))});
    }

    // Entfernt einen Eintrag samt Kommentar auf derselben Zeile und den
    // Kommentaren direkt darueber. Gibt false zurueck, wenn er nicht existiert.
    bool remove(std::string_view path) {
        auto segs = detail::parse_path(path);
        if (segs.empty()) return false;
        Node* cur = &root;
        for (size_t i = 0; i + 1 < segs.size(); ++i) {
            Node* next = child(*cur, segs[i]);
            if (!next) return false;
            cur = next;
        }
        const auto& sg = segs.back();
        size_t idx = locate(*cur, sg);
        if (idx == npos) return false;
        erase_entry(*cur, idx);
        return true;
    }

private:
    static constexpr size_t npos = static_cast<size_t>(-1);

    struct NewValue {
        Node::Kind kind;
        std::string text;
    };

    static Node* child(Node& c, const detail::Seg& sg) {
        size_t i = locate(c, sg);
        return i == npos ? nullptr : c.entries[i].value.get();
    }
    static size_t locate(const Node& c, const detail::Seg& sg) {
        if (sg.is_index) {
            if (c.kind != Node::Kind::Array || sg.index >= c.entries.size()) return npos;
            return sg.index;
        }
        if (c.kind != Node::Kind::Object) return npos;
        for (size_t i = 0; i < c.entries.size(); ++i)
            if (c.entries[i].key == sg.key) return i;
        return npos;
    }

    // JSON-Stil: sind alle Keys eines Objekts in "..." geschrieben, werden neue
    // Keys und Strings ebenfalls gequotet.
    static bool all_keys_quoted(const Node& c) {
        if (c.kind != Node::Kind::Object || c.entries.empty()) return false;
        for (const auto& e : c.entries)
            if (e.key_raw.empty() || e.key_raw[0] != '"') return false;
        return true;
    }

    static std::unique_ptr<Node> make_value(const NewValue& nv, const Node* old, bool json_style) {
        auto n = std::make_unique<Node>();
        n->kind = nv.kind;
        if (nv.kind == Node::Kind::String) {
            // Stil beibehalten: war der alte Wert in "..." geschrieben, bleibt es so
            bool quote = json_style || (old && old->kind == Node::Kind::String && !old->raw.empty() && old->raw[0] == '"');
            n->raw = detail::encode_string(nv.text, quote);
        } else {
            n->raw = nv.text;
        }
        return n;
    }

    Entry& append_entry(Node& c, const std::string& key, std::unique_ptr<Node> v, const std::string& owner_indent,
                        bool json_style) {
        using detail::contains;
        Entry e;
        e.value = std::move(v);
        const bool obj = c.kind == Node::Kind::Object;
        if (obj) {
            e.key = key;
            e.key_raw = json_style ? detail::encode_quoted(key) : detail::encode_key(key);
            e.between = ": ";
        }
        if (c.entries.empty()) {
            if (!c.braces) {  // leere Datei / nur Kommentare
                e.lead = (!pre.empty() && pre.back() != '\n') ? nl : "";
                if (!contains(c.tail, '\n')) c.tail += nl;
            } else {
                e.lead = nl + owner_indent + "  ";
                if (!contains(c.tail, '\n')) c.tail = nl + owner_indent;
            }
        } else {
            Entry& last = c.entries.back();
            const bool inline_mode = c.braces && !contains(last.lead, '\n') && !contains(last.post, '#');
            if (inline_mode) {  // [1, 2]  ->  [1, 2, 3]
                e.lead = last.lead;
                if (!detail::has_sep_comma(last.post)) last.post = "," + last.post;
            } else {
                e.lead = nl + detail::indent_of_lead(last.lead, c.braces ? owner_indent + "  " : owner_indent);
                if (c.braces) {
                    bool comma_style = false;
                    for (auto& x : c.entries) comma_style |= detail::has_sep_comma(x.post);
                    if (comma_style) {
                        if (detail::has_sep_comma(last.post)) e.post = ",";
                        else last.post = "," + last.post;
                    }
                }
            }
        }
        c.entries.push_back(std::move(e));
        return c.entries.back();
    }

    void set_impl(std::string_view path, const NewValue& nv) {
        auto segs = detail::parse_path(path);
        if (segs.empty()) throw std::invalid_argument("empty path");
        Node* cur = &root;
        std::string indent;  // Einrueckung des Eintrags, dem `cur` gehoert
        bool json_style = false;
        for (size_t i = 0; i < segs.size(); ++i) {
            const bool last = i + 1 == segs.size();
            const auto& sg = segs[i];
            if (!cur->is_container()) throw std::invalid_argument("path goes through a scalar value");
            if (sg.is_index && cur->kind != Node::Kind::Array) throw std::invalid_argument("array index used on a non-array");
            if (!sg.is_index && cur->kind != Node::Kind::Object) throw std::invalid_argument("key used on a non-object");
            if (sg.is_index && sg.index > cur->entries.size()) throw std::out_of_range("array index out of range");

            if (all_keys_quoted(*cur)) json_style = true;
            size_t idx = locate(*cur, sg);
            const std::string base = cur->braces ? indent + "  " : indent;
            Entry* e;
            if (idx == npos) {
                std::unique_ptr<Node> v;
                if (last) v = make_value(nv, nullptr, json_style);
                else {
                    v = std::make_unique<Node>();
                    v->kind = segs[i + 1].is_index ? Node::Kind::Array : Node::Kind::Object;
                }
                e = &append_entry(*cur, sg.is_index ? std::string() : sg.key, std::move(v), indent, json_style && !sg.is_index);
            } else {
                e = &cur->entries[idx];
                if (last) e->value = make_value(nv, e->value.get(), false);
            }
            if (!last) {
                cur = e->value.get();
                indent = detail::indent_of_lead(e->lead, base);
            }
        }
    }

    static void erase_entry(Node& c, size_t i) {
        using detail::contains;
        Entry removed = std::move(c.entries[i]);
        std::string kept = detail::kept_lead(removed.lead);
        const bool was_last = i + 1 == c.entries.size();
        c.entries.erase(c.entries.begin() + static_cast<std::ptrdiff_t>(i));
        if (was_last) {
            c.tail = kept + c.tail;
            // [1, 2, 3] -> [1, 2]   (kein haengendes Komma zuruecklassen)
            if (!c.entries.empty() && !detail::has_sep_comma(removed.post) && c.entries.back().post == ",")
                c.entries.back().post.clear();
        } else {
            Entry& nx = c.entries[i];
            if (i == 0 && !contains(removed.lead, '\n') && !contains(nx.lead, '\n')) nx.lead = removed.lead;
            else nx.lead = kept + nx.lead;
        }
    }
};

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------
class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    Document run() {
        Document d;
        if (s_.substr(0, 3) == "\xEF\xBB\xBF") {
            d.pre = std::string(s_.substr(0, 3));
            p_ = 3;
        }
        d.pre += trivia();
        d.nl = s_.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
        if (eof()) return d;  // leere Datei bzw. nur Kommentare

        char c = peek();
        if (c == '{' || c == '[') {
            d.root = parse_value(false);
            d.post = trivia();
            if (!eof()) fail("unexpected content after the top-level value", p_);
        } else if (looks_like_member()) {
            Node n;
            n.kind = Node::Kind::Object;
            n.braces = false;
            parse_entries(n, 0, p_);
            d.root = std::move(n);
        } else {
            d.root = parse_value(false);
            d.post = trivia();
            if (!eof()) fail("unexpected content after the top-level value (missing ':' after a key?)", p_);
        }
        return d;
    }

private:
    std::string_view s_;
    size_t p_ = 0;

    bool eof() const { return p_ >= s_.size(); }
    char peek() const { return s_[p_]; }

    [[noreturn]] void fail(const std::string& msg, size_t at) const {
        size_t line = 1, col = 1;
        for (size_t i = 0; i < at && i < s_.size(); ++i) {
            if (s_[i] == '\n') { ++line; col = 1; }
            else ++col;
        }
        throw ParseError(msg, line, col);
    }

    std::string hws() {
        size_t st = p_;
        while (!eof() && detail::is_hws(peek())) ++p_;
        return std::string(s_.substr(st, p_ - st));
    }

    std::string comment() {  // ab '#' bis Zeilenende (ohne '\n')
        size_t st = p_;
        while (!eof() && peek() != '\n') ++p_;
        return std::string(s_.substr(st, p_ - st));
    }

    // Whitespace, Zeilenumbrueche und Kommentare
    std::string trivia() {
        size_t st = p_;
        while (!eof()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++p_;
            else if (c == '#') comment();
            else break;
        }
        return std::string(s_.substr(st, p_ - st));
    }

    // [ws] [','] [ws] [# Kommentar]  -- alles auf der Zeile NACH dem Wert
    std::string parse_post() {
        size_t save = p_;
        std::string w = hws();
        if (!eof() && peek() == ',') {
            ++p_;
            std::string post = w + ",";
            size_t save2 = p_;
            std::string w2 = hws();
            if (!eof() && peek() == '#') post += w2 + comment();
            else p_ = save2;
            return post;
        }
        if (!eof() && peek() == '#') return w + comment();
        p_ = save;
        return "";
    }

    bool looks_like_member() const {
        size_t q = p_;
        char c = s_[q];
        if (c == '"' || c == '\'') {
            if (s_.substr(q, 3) == "\"\"\"") return false;
            ++q;
            while (q < s_.size() && s_[q] != '\n' && s_[q] != c) {
                if (c == '"' && s_[q] == '\\') ++q;
                ++q;
            }
            if (q >= s_.size() || s_[q] != c) return false;
            ++q;
            while (q < s_.size() && detail::is_hws(s_[q])) ++q;
            return q < s_.size() && s_[q] == ':';
        }
        size_t st = q;
        while (q < s_.size() && !detail::is_key_stop(s_[q])) ++q;
        if (q >= s_.size() || s_[q] != ':') return false;
        return !detail::is_blank(s_.substr(st, q - st));
    }

    std::string scan_quoted() {
        char q = peek();
        size_t st = p_++;
        for (;;) {
            if (eof()) fail("unterminated string", st);
            char c = peek();
            if (c == '\n') fail("newline in string (use \"\"\" for multi-line text)", st);
            if (c == q) { ++p_; break; }
            if (q == '"' && c == '\\') {
                ++p_;
                if (eof()) fail("unterminated string", st);
            }
            ++p_;
        }
        return std::string(s_.substr(st, p_ - st));
    }

    void parse_key(Entry& e) {
        char c = peek();
        if (c == '"' || c == '\'') {
            size_t st = p_;
            if (s_.substr(p_, 3) == "\"\"\"") fail("a key cannot be a multi-line string", p_);
            e.key_raw = scan_quoted();
            if (c == '"') {
                try { e.key = detail::decode_quoted(e.key_raw); }
                catch (const std::invalid_argument& ex) { fail(ex.what(), st); }
            } else {
                e.key = e.key_raw.substr(1, e.key_raw.size() - 2);
            }
        } else {
            size_t st = p_;
            while (!eof() && !detail::is_key_stop(peek())) ++p_;
            if (eof() || peek() != ':') fail("expected ':' after key", p_);
            size_t end = p_;
            while (end > st && std::isspace(static_cast<unsigned char>(s_[end - 1]))) --end;
            if (end == st) fail("empty key", st);
            e.key_raw = std::string(s_.substr(st, end - st));
            e.key = e.key_raw;
            e.between = std::string(s_.substr(end, p_ - end));
        }
        e.between += hws();
        if (eof() || peek() != ':') fail("expected ':' after key", p_);
        e.between += ':';
        ++p_;
        std::string w = hws();
        if (!eof() && (peek() == '\n' || peek() == '\r' || peek() == '#')) {
            // Wert in der naechsten Zeile (JSON-Stil). Nur fuer eindeutige Werte erlaubt.
            std::string t = trivia();
            if (eof() || !std::strchr("{[\"'-0123456789", peek()))
                fail("expected a value after ':' (an unquoted value must start on the same line; "
                     "a value cannot start with '#', quote it)", p_);
            e.between += w + t;
        } else {
            e.between += w;
            if (eof()) fail("expected a value after ':'", p_);
        }
    }

    Node parse_scalar(bool in_c) {
        size_t st = p_;
        while (!eof()) {
            char c = peek();
            if (c == '\n') break;
            if (in_c && (c == ',' || c == ']' || c == '}')) break;
            if (c == '#' && p_ > st && detail::is_hws(s_[p_ - 1])) break;
            ++p_;
        }
        size_t end = p_;
        while (end > st && std::isspace(static_cast<unsigned char>(s_[end - 1]))) --end;
        if (end == st) fail("expected a value", st);
        p_ = end;  // nachfolgender Whitespace gehoert zur Trivia
        Node n;
        n.raw = std::string(s_.substr(st, end - st));
        n.kind = detail::classify(n.raw);
        return n;
    }

    Node parse_value(bool in_c) {
        char c = peek();
        size_t st = p_;
        Node n;
        if (c == '{' || c == '[') {
            n.kind = c == '{' ? Node::Kind::Object : Node::Kind::Array;
            ++p_;
            parse_entries(n, c == '{' ? '}' : ']', st);
            return n;
        }
        if (c == '"' && s_.substr(p_, 3) == "\"\"\"") {
            size_t end = s_.find("\"\"\"", p_ + 3);
            if (end == std::string_view::npos) fail("unterminated \"\"\" string", st);
            p_ = end + 3;
            n.kind = Node::Kind::String;
            n.raw = std::string(s_.substr(st, p_ - st));
            return n;
        }
        if (c == '"' || c == '\'') {
            n.kind = Node::Kind::String;
            n.raw = scan_quoted();
            if (c == '"') {
                try { detail::decode_quoted(n.raw); }
                catch (const std::invalid_argument& ex) { fail(ex.what(), st); }
            }
            return n;
        }
        if (in_c && (c == ',' || c == ']' || c == '}')) fail(std::string("unexpected '") + c + "'", p_);
        return parse_scalar(in_c);
    }

    void parse_entries(Node& n, char closer, size_t open_pos) {
        const bool in_c = closer != 0;
        const bool obj = n.kind == Node::Kind::Object;
        bool first = true, sep_ok = false;
        for (;;) {
            std::string lead = trivia();
            if (eof()) {
                if (closer) fail(std::string("unclosed '") + (closer == '}' ? '{' : '[') + "'", open_pos);
                n.tail = std::move(lead);
                return;
            }
            if (closer && peek() == closer) {
                n.tail = std::move(lead);
                ++p_;
                return;
            }
            if (!first && !sep_ok && !detail::contains(lead, '\n'))
                fail("expected a newline or ',' between entries", p_);
            Entry e;
            e.lead = std::move(lead);
            if (obj) parse_key(e);
            e.value = std::make_unique<Node>(parse_value(in_c));
            e.post = parse_post();
            sep_ok = detail::has_sep_comma(e.post);
            n.entries.push_back(std::move(e));
            first = false;
        }
    }
};

inline Document Document::parse(std::string_view text) { return Parser(text).run(); }

}  // namespace plain
