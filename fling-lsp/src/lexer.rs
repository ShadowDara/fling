//! Lexer for Fling, reproducing the *actual* behaviour of the C++ reference
//! implementation described in `fling-language-spec.md` (section 1):
//! identifiers are `[A-Za-z_][A-Za-z0-9_]*` (ASCII only), numbers are integers
//! or floats (`1.5`, `1.`, `1e3`, `2f`), strings support the escapes
//! `\" \\ \n \r \t` (unknown escapes yield the character itself) and may span
//! lines, `=<` / `=>` are accepted as aliases of `<=` / `>=`, a single `&` or
//! `|` is reported and skipped, and any other unknown character is a
//! `SyntaxError` in the interpreter.

use std::fmt;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Pos {
    /// 0-based line, matching LSP conventions.
    pub line: u32,
    /// 0-based column (character offset), matching LSP conventions.
    pub col: u32,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Span {
    pub start: Pos,
    pub end: Pos,
}

impl Span {
    pub fn new(start: Pos, end: Pos) -> Self {
        Span { start, end }
    }
    pub fn point(p: Pos) -> Self {
        Span { start: p, end: p }
    }
}

#[derive(Debug, Clone, PartialEq)]
pub enum TokenKind {
    // Keywords
    Let,
    Const,
    Fn,
    If,
    Else,
    While,
    For,

    // Literals / identifiers
    Identifier(String),
    Number(String), // raw literal text, validated by the parser
    String(String),

    // Punctuation
    OpenParen,
    CloseParen,
    OpenCurly,
    CloseCurly,
    OpenSquare,
    CloseSquare,
    Comma,
    Dot,
    Colon,
    Semicolon,

    // Operators
    Equals,   // =
    EqEq,     // ==
    NotEq,    // !=
    Lt,       // <
    Gt,       // >
    Le,       // <=
    Ge,       // >=
    EqLt,     // =< (alias of <=)
    EqGt,     // => (alias of >=)
    Plus,     // +
    Minus,    // -
    Star,     // *
    Slash,    // /
    Percent,  // %
    Bang,     // ! (unary not)
    AndAnd,   // &&
    OrOr,     // ||
    PlusEq,    // +=
    MinusEq,   // -=
    StarEq,    // *=
    SlashEq,   // /=
    PercentEq, // %=

    Eof,
}

impl fmt::Display for TokenKind {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        use TokenKind::*;
        match self {
            Let => write!(f, "'let'"),
            Const => write!(f, "'const'"),
            Fn => write!(f, "'fn'"),
            If => write!(f, "'if'"),
            Else => write!(f, "'else'"),
            While => write!(f, "'while'"),
            For => write!(f, "'for'"),
            Identifier(s) => write!(f, "identifier '{s}'"),
            Number(s) => write!(f, "number '{s}'"),
            String(s) => write!(f, "string \"{s}\""),
            OpenParen => write!(f, "'('"),
            CloseParen => write!(f, "')'"),
            OpenCurly => write!(f, "'{{'"),
            CloseCurly => write!(f, "'}}'"),
            OpenSquare => write!(f, "'['"),
            CloseSquare => write!(f, "']'"),
            Comma => write!(f, "','"),
            Dot => write!(f, "'.'"),
            Colon => write!(f, "':'"),
            Semicolon => write!(f, "';'"),
            Equals => write!(f, "'='"),
            EqEq => write!(f, "'=='"),
            NotEq => write!(f, "'!='"),
            Lt => write!(f, "'<'"),
            Gt => write!(f, "'>'"),
            Le => write!(f, "'<='"),
            Ge => write!(f, "'>='"),
            EqLt => write!(f, "'=<'"),
            EqGt => write!(f, "'=>'"),
            Plus => write!(f, "'+'"),
            Minus => write!(f, "'-'"),
            Star => write!(f, "'*'"),
            Slash => write!(f, "'/'"),
            Percent => write!(f, "'%'"),
            Bang => write!(f, "'!'"),
            AndAnd => write!(f, "'&&'"),
            OrOr => write!(f, "'||'"),
            PlusEq => write!(f, "'+='"),
            MinusEq => write!(f, "'-='"),
            StarEq => write!(f, "'*='"),
            SlashEq => write!(f, "'/='"),
            PercentEq => write!(f, "'%='"),
            Eof => write!(f, "end of file"),
        }
    }
}

#[derive(Debug, Clone)]
pub struct Token {
    pub kind: TokenKind,
    pub span: Span,
}

#[derive(Debug, Clone)]
pub struct LexWarning {
    pub message: String,
    pub span: Span,
}

/// Result of tokenizing: either a full token stream, or a fatal error that
/// mirrors the reference lexer's behaviour of discarding the rest of the
/// source on an unrecognized character.
pub struct LexResult {
    pub tokens: Vec<Token>,
    pub warnings: Vec<LexWarning>,
    /// Spans of `#...` and `//...` comments (for syntax highlighting).
    pub comments: Vec<Span>,
    /// Set if an unrecognized character was hit (the reference lexer throws
    /// a SyntaxError; tokenization stops here).
    pub fatal: Option<LexWarning>,
}

pub fn tokenize(src: &str) -> LexResult {
    let chars: Vec<char> = src.chars().collect();
    let mut i = 0usize;
    let mut line: u32 = 0;
    let mut col: u32 = 0;
    let mut tokens = Vec::new();
    let mut warnings = Vec::new();
    let mut comments = Vec::new();
    let mut fatal = None;

    let advance = |i: &mut usize, line: &mut u32, col: &mut u32, chars: &[char]| -> char {
        let c = chars[*i];
        *i += 1;
        if c == '\n' {
            *line += 1;
            *col = 0;
        } else {
            *col += 1;
        }
        c
    };

    while i < chars.len() {
        let start_pos = Pos { line, col };
        let c = chars[i];

        // Whitespace (space, tab) - skippable
        if c == ' ' || c == '\t' {
            advance(&mut i, &mut line, &mut col, &chars);
            continue;
        }
        // Newlines: no syntactic meaning, just tracked for position.
        if c == '\n' || c == '\r' {
            advance(&mut i, &mut line, &mut col, &chars);
            continue;
        }

        // Comments: # ... or // ...
        if c == '#' {
            while i < chars.len() && chars[i] != '\n' {
                advance(&mut i, &mut line, &mut col, &chars);
            }
            comments.push(Span::new(start_pos, Pos { line, col }));
            continue;
        }
        if c == '/' && i + 1 < chars.len() && chars[i + 1] == '/' {
            while i < chars.len() && chars[i] != '\n' {
                advance(&mut i, &mut line, &mut col, &chars);
            }
            comments.push(Span::new(start_pos, Pos { line, col }));
            continue;
        }

        // Identifiers / keywords: `[A-Za-z_][A-Za-z0-9_]*`, ASCII only.
        if c.is_ascii_alphabetic() || c == '_' {
            let mut s = String::new();
            while i < chars.len() && (chars[i].is_ascii_alphanumeric() || chars[i] == '_') {
                s.push(advance(&mut i, &mut line, &mut col, &chars));
            }
            let end_pos = Pos { line, col };
            let span = Span::new(start_pos, end_pos);
            let kind = match s.as_str() {
                "let" => TokenKind::Let,
                "const" => TokenKind::Const,
                "fn" => TokenKind::Fn,
                "if" => TokenKind::If,
                "else" => TokenKind::Else,
                "while" => TokenKind::While,
                "for" => TokenKind::For,
                _ => TokenKind::Identifier(s),
            };
            tokens.push(Token { kind, span });
            continue;
        }

        // Numbers: digits [. digits] [e[+-]digits] [f]. Trailing letters, digits
        // and `_` stay part of the token so the parser can report them.
        if c.is_ascii_digit() {
            let mut s = String::new();
            let digits = |s: &mut String, i: &mut usize, line: &mut u32, col: &mut u32| {
                while *i < chars.len() && chars[*i].is_ascii_digit() {
                    s.push(advance(i, line, col, &chars));
                }
            };
            digits(&mut s, &mut i, &mut line, &mut col);
            if i < chars.len() && chars[i] == '.' {
                s.push(advance(&mut i, &mut line, &mut col, &chars));
                digits(&mut s, &mut i, &mut line, &mut col);
            }
            if i < chars.len() && matches!(chars[i], 'e' | 'E') {
                s.push(advance(&mut i, &mut line, &mut col, &chars));
                if i < chars.len() && matches!(chars[i], '+' | '-') {
                    s.push(advance(&mut i, &mut line, &mut col, &chars));
                }
                digits(&mut s, &mut i, &mut line, &mut col);
            }
            while i < chars.len() && (chars[i].is_ascii_alphanumeric() || chars[i] == '_') {
                s.push(advance(&mut i, &mut line, &mut col, &chars));
            }
            let end_pos = Pos { line, col };
            tokens.push(Token {
                kind: TokenKind::Number(s),
                span: Span::new(start_pos, end_pos),
            });
            continue;
        }

        // Strings: "..." with the escapes \" \\ \n \r \t (any other escaped
        // character yields the character itself). Line breaks inside a
        // string are allowed. An unterminated string runs to end of file.
        if c == '"' {
            advance(&mut i, &mut line, &mut col, &chars); // consume opening quote
            let mut s = String::new();
            while i < chars.len() && chars[i] != '"' {
                let ch = advance(&mut i, &mut line, &mut col, &chars);
                if ch == '\\' && i < chars.len() {
                    let esc = advance(&mut i, &mut line, &mut col, &chars);
                    s.push(match esc {
                        'n' => '\n',
                        'r' => '\r',
                        't' => '\t',
                        other => other,
                    });
                } else {
                    s.push(ch);
                }
            }
            if i < chars.len() {
                advance(&mut i, &mut line, &mut col, &chars); // consume closing quote
            } else {
                warnings.push(LexWarning {
                    message: "unterminated string literal (runs to end of file)".into(),
                    span: Span::new(start_pos, Pos { line, col }),
                });
            }
            let end_pos = Pos { line, col };
            tokens.push(Token {
                kind: TokenKind::String(s),
                span: Span::new(start_pos, end_pos),
            });
            continue;
        }

        // Two-character operators first.
        let two: Option<(char, char, TokenKind)> = if i + 1 < chars.len() {
            Some((c, chars[i + 1], TokenKind::Eof))
        } else {
            None
        };
        if let Some((a, b, _)) = two {
            let kind = match (a, b) {
                ('=', '=') => Some(TokenKind::EqEq),
                ('!', '=') => Some(TokenKind::NotEq),
                ('<', '=') => Some(TokenKind::Le),
                ('>', '=') => Some(TokenKind::Ge),
                ('=', '<') => Some(TokenKind::EqLt),
                ('=', '>') => Some(TokenKind::EqGt),
                ('&', '&') => Some(TokenKind::AndAnd),
                ('|', '|') => Some(TokenKind::OrOr),
                ('+', '=') => Some(TokenKind::PlusEq),
                ('-', '=') => Some(TokenKind::MinusEq),
                ('*', '=') => Some(TokenKind::StarEq),
                ('/', '=') => Some(TokenKind::SlashEq),
                ('%', '=') => Some(TokenKind::PercentEq),
                _ => None,
            };
            if let Some(kind) = kind {
                advance(&mut i, &mut line, &mut col, &chars);
                advance(&mut i, &mut line, &mut col, &chars);
                let end_pos = Pos { line, col };
                tokens.push(Token {
                    kind,
                    span: Span::new(start_pos, end_pos),
                });
                continue;
            }
        }

        // Single-character punctuation / operators.
        let single = match c {
            '(' => Some(TokenKind::OpenParen),
            ')' => Some(TokenKind::CloseParen),
            '{' => Some(TokenKind::OpenCurly),
            '}' => Some(TokenKind::CloseCurly),
            '[' => Some(TokenKind::OpenSquare),
            ']' => Some(TokenKind::CloseSquare),
            ',' => Some(TokenKind::Comma),
            '.' => Some(TokenKind::Dot),
            ':' => Some(TokenKind::Colon),
            ';' => Some(TokenKind::Semicolon),
            '=' => Some(TokenKind::Equals),
            '<' => Some(TokenKind::Lt),
            '>' => Some(TokenKind::Gt),
            '+' => Some(TokenKind::Plus),
            '-' => Some(TokenKind::Minus),
            '*' => Some(TokenKind::Star),
            '/' => Some(TokenKind::Slash),
            '%' => Some(TokenKind::Percent),
            '!' => Some(TokenKind::Bang),
            _ => None,
        };
        if let Some(kind) = single {
            advance(&mut i, &mut line, &mut col, &chars);
            let end_pos = Pos { line, col };
            tokens.push(Token {
                kind,
                span: Span::new(start_pos, end_pos),
            });
            continue;
        }

        // Single & or | (not doubled): reference lexer reports it and *skips*
        // the character, producing no token (spec 1).
        if c == '&' || c == '|' {
            advance(&mut i, &mut line, &mut col, &chars);
            let end_pos = Pos { line, col };
            warnings.push(LexWarning {
                message: format!(
                    "unexpected '{c}' (bitwise operators are not supported by Fling; did you mean '{c}{c}'?)"
                ),
                span: Span::new(start_pos, end_pos),
            });
            continue;
        }

        // Unknown character: the reference lexer throws a SyntaxError and
        // nothing runs. We stop tokenizing here but keep the tokens collected
        // so far, so the rest of the LSP can still work on the prefix.
        let end_pos = Pos {
            line,
            col: col + 1,
        };
        fatal = Some(LexWarning {
            message: format!(
                "unrecognized character '{c}' -- the interpreter aborts with a SyntaxError (identifiers are ASCII only)"
            ),
            span: Span::new(start_pos, end_pos),
        });
        break;
    }

    let eof_pos = Pos { line, col };
    tokens.push(Token {
        kind: TokenKind::Eof,
        span: Span::point(eof_pos),
    });

    LexResult {
        tokens,
        warnings,
        comments,
        fatal,
    }
}
