//! Static description of the built-in modules that can be loaded with
//! `import("@name")` (spec section 8). `import` executes the module in the
//! *caller's* scope, so every export below becomes a name in the scope that
//! contains the `import(...)` statement.

/// What an export is, as far as the analyzer cares.
#[derive(Debug, Clone, Copy)]
pub enum ExportKind {
    /// A function; `Some(params)` when the parameter list is known.
    Function(Option<&'static [&'static str]>),
    /// An object (namespace) with a fixed set of members.
    Object(&'static [&'static str]),
    /// A constant string.
    Text,
}

#[derive(Debug, Clone, Copy)]
pub struct Export {
    pub name: &'static str,
    pub kind: ExportKind,
    pub doc: &'static str,
}

#[derive(Debug, Clone, Copy)]
pub struct Module {
    pub name: &'static str,
    /// Modules that this module loads itself (also into the caller's scope).
    pub deps: &'static [&'static str],
    pub exports: &'static [Export],
    pub doc: &'static str,
}

const fn f(name: &'static str, doc: &'static str) -> Export {
    Export {
        name,
        kind: ExportKind::Function(None),
        doc,
    }
}

const fn fp(name: &'static str, params: &'static [&'static str], doc: &'static str) -> Export {
    Export {
        name,
        kind: ExportKind::Function(Some(params)),
        doc,
    }
}

const fn obj(name: &'static str, members: &'static [&'static str], doc: &'static str) -> Export {
    Export {
        name,
        kind: ExportKind::Object(members),
        doc,
    }
}

pub const MODULES: &[Module] = &[
    Module {
        name: "@base",
        deps: &[],
        doc: "Native basics: `println`, `fling_version`, `fling_builddate`, `view_imports`, `native_trunc`, `__fling_numeric_type`.",
        exports: &[
            fp("println", &["text"], "Like `print`, but appends a newline (one argument)."),
            Export {
                name: "fling_version",
                kind: ExportKind::Text,
                doc: "The interpreter version as a string.",
            },
            Export {
                name: "fling_builddate",
                kind: ExportKind::Text,
                doc: "The build date of the interpreter as a string.",
            },
            f("view_imports", "Prints the modules/files that were imported so far."),
            f("native_trunc", "Native truncation towards zero (used by `Math.trunc`)."),
            fp(
                "__fling_numeric_type",
                &["x"],
                "Returns `int`, `float` or `number` (`null` for non-numbers).",
            ),
        ],
    },
    Module {
        name: "@std",
        deps: &[],
        doc: "The standard library written in Fling: `Type`, `Math`, `Str`, `List`, `Dict`, `Fn` and the helpers `orElse`, `str`, `show`, `panic`, `assert`. `panic`/`assert` print with `println`, so also `import(\"@base\")`.",
        exports: &[
            obj(
                "Type",
                &["of", "isNull", "isBool", "isNum", "isStr", "isArr", "isList", "isDict"],
                "Runtime type checks. `Type.of(x)` returns the type name.",
            ),
            obj(
                "Math",
                &[
                    "PI", "E", "abs", "sign", "min", "max", "clamp", "trunc", "floor", "ceil",
                    "round", "frac", "mod", "isEven", "isOdd", "between", "pow", "sqrt", "sin",
                    "cos", "tan", "gcd", "lcm", "isPrime", "factorial", "fib", "srand", "rand",
                    "randInt",
                ],
                "Math helpers. Arithmetic uses 32-bit floats.",
            ),
            obj(
                "Str",
                &[
                    "TAB", "NL", "isDigit", "isLower", "isUpper", "isAlpha", "isSpace", "ord",
                    "chr", "repeat", "slice", "first", "last", "indexOf", "indexFrom", "contains",
                    "startsWith", "endsWith", "count", "replace", "mapChars", "upper", "lower",
                    "capitalize", "reverse", "trim", "trimLeft", "trimRight", "padLeft",
                    "padRight", "center", "split", "chars", "lines", "words", "cmp", "less",
                    "num", "parseNum", "fmt",
                ],
                "String helpers. Use `Str.less` / `Str.cmp` to compare strings (`<` does not work on strings).",
            ),
            obj(
                "List",
                &[
                    "cons", "isEmpty", "of", "range", "rangeStep", "fill", "reverse", "len",
                    "get", "first", "rest", "last", "each", "map", "filter", "reject", "reduce",
                    "sum", "product", "min", "max", "avg", "find", "findIndex", "indexOf",
                    "contains", "any", "all", "count", "take", "drop", "slice", "concat", "push",
                    "flatten", "zip", "unique", "sort", "sortBy", "sortOn", "join",
                ],
                "Array helpers. Arrays are immutable values, so these return new arrays.",
            ),
            obj(
                "Dict",
                &[
                    "new", "of", "has", "get", "getOr", "set", "remove", "update", "size", "keys",
                    "values", "entries", "each",
                ],
                "Dictionary helpers (keeps insertion order).",
            ),
            obj(
                "Fn",
                &["id", "always", "not", "compose", "pipe", "bind", "flip", "times"],
                "Function helpers.",
            ),
            fp("orElse", &["x", "fallback"], "`orElse(x, fallback)` returns `fallback` if `x` is `null`, else `x`."),
            fp("str", &["x"], "Converts any value to its string form."),
            fp("show", &["x"], "Converts a value to a readable debug string."),
            fp("panic", &["msg"], "Aborts with an error message."),
            fp("assert", &["cond", "msg"], "Aborts with `msg` if `cond` is falsy."),
        ],
    },
    Module {
        name: "@std_json",
        deps: &["@std"],
        doc: "JSON parser: `Json.parse(text)` (loads `@std`).",
        exports: &[obj(
            "Json",
            &["parse", "parseTokens", "token"],
            "JSON parsing written in Fling.",
        )],
    },
    Module {
        name: "@std_color",
        deps: &[],
        doc: "ANSI escape sequences: `Ansi`.",
        exports: &[obj(
            "Ansi",
            &[
                "reset", "bold", "italic", "underlined", "notUnderlined", "reverse", "positive",
                "fg", "bright", "bg", "bgBright", "black", "red", "green", "yellow", "blue",
                "purple", "cyan", "white",
            ],
            "ANSI escape sequences for coloured terminal output.",
        )],
    },
    Module {
        name: "@std_file",
        deps: &[],
        doc: "File access: `File`.",
        exports: &[obj(
            "File",
            &["read", "readLines", "write", "append", "exists", "remove"],
            "Native file access.",
        )],
    },
    Module {
        name: "@std_ini",
        deps: &[],
        doc: "INI files: `Ini`.",
        exports: &[obj(
            "Ini",
            &["parse", "load", "get", "set", "sections", "keys", "remove"],
            "Native INI parser/editor.",
        )],
    },
    Module {
        name: "@std_plain",
        deps: &[],
        doc: "Plain config files (`fling.plain`): `Plain`.",
        exports: &[obj(
            "Plain",
            &["parse", "toJson", "get", "set", "remove"],
            "Native reader for the Plain configuration format.",
        )],
    },
    Module {
        name: "@std_arg",
        deps: &[],
        doc: "Command line arguments: `Arg.argc`, `Arg.argv`.",
        exports: &[obj(
            "Arg",
            &["argc", "argv"],
            "Command line arguments of the running script.",
        )],
    },
    Module {
        name: "@std_toml",
        deps: &["@std"],
        doc: "TOML parser written in Fling: `Toml` (loads `@std`).",
        exports: &[obj(
            "Toml",
            &["parse", "parseWith", "get", "getOr", "has", "isDatetime", "toText"],
            "TOML parsing.",
        )],
    },
    Module {
        name: "@std_yaml",
        deps: &["@std"],
        doc: "YAML parser written in Fling: `Yaml` (loads `@std`).",
        exports: &[obj(
            "Yaml",
            &[
                "parse", "parseAll", "parseWith", "parseAllWith", "get", "getOr", "has",
                "toText",
            ],
            "YAML parsing.",
        )],
    },
    Module {
        name: "@std_curl",
        deps: &[],
        doc: "HTTP via libcurl: `Curl` (only in builds with `FLING_CURL`).",
        exports: &[obj("Curl", &["curl"], "`Curl.curl(url)` returns the response body.")],
    },
    Module {
        name: "@std_dll",
        deps: &[],
        doc: "Native dynamic libraries: `Dll` (only in builds with `FLING_FFI`).",
        exports: &[obj(
            "Dll",
            &[
                "open", "close", "hasSymbol", "call", "callback", "closeCallback",
                "dropPointer", "callbackError",
            ],
            "Calls into native libraries.",
        )],
    },
];

pub fn find(name: &str) -> Option<&'static Module> {
    MODULES.iter().find(|m| m.name == name)
}

pub fn module_names() -> Vec<&'static str> {
    MODULES.iter().map(|m| m.name).collect()
}

/// All exports of a module including those of the modules it loads, in
/// load order (dependencies first).
pub fn exports_with_deps(name: &str) -> Vec<(&'static Module, &'static Export)> {
    fn walk(name: &str, seen: &mut Vec<&'static str>, out: &mut Vec<(&'static Module, &'static Export)>) {
        let Some(m) = find(name) else { return };
        if seen.contains(&m.name) {
            return;
        }
        seen.push(m.name);
        for d in m.deps {
            walk(d, seen, out);
        }
        for e in m.exports {
            out.push((m, e));
        }
    }
    let mut seen = Vec::new();
    let mut out = Vec::new();
    walk(name, &mut seen, &mut out);
    out
}
