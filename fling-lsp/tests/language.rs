//! Regression tests for the language rules the LSP mirrors (see
//! `fling-language-spec.md`).

use std::fs;
use std::path::Path;

use fling_lsp::analysis::{self, Analysis};
use fling_lsp::diagnostics::{Diag, Severity};
use fling_lsp::imports::{whole_file_span, FsResolver};
use fling_lsp::{lexer, parser};

fn check_with(text: &str, resolver: &FsResolver) -> (Vec<Diag>, Analysis) {
    let lex = lexer::tokenize(text);
    let (program, mut diags) = parser::parse(&lex.tokens);
    for w in &lex.warnings {
        diags.push(Diag::warning(w.span, w.message.clone()).with_code("lex"));
    }
    if let Some(f) = &lex.fatal {
        diags.push(Diag::error(f.span, f.message.clone()).with_code("lex-fatal"));
    }
    let a = analysis::analyze_with(&program, whole_file_span(text), resolver);
    diags.extend(a.diags.clone());
    (diags, a)
}

fn check(text: &str) -> Vec<Diag> {
    check_with(text, &FsResolver::new(vec![], None, vec![])).0
}

fn codes(text: &str) -> Vec<&'static str> {
    check(text).iter().filter_map(|d| d.code).collect()
}

fn has(text: &str, code: &str) -> bool {
    codes(text).contains(&code)
}

#[test]
fn clean_program_has_no_diagnostics() {
    let src = r#"
        let my_var = 1;
        const _hidden = "a\tb \"q\" \\";
        fn add_one(x) { x + 1 }
        let r = add_one(my_var);
        if r =< 3 { print(r) } else { print(_hidden) }
        while r => 10 { r -= 1; }
    "#;
    assert_eq!(codes(src), Vec::<&str>::new());
}

#[test]
fn underscore_identifiers_and_escapes() {
    let lex = lexer::tokenize("let _a_1 = \"x\\ny\\\"z\";");
    assert!(lex.fatal.is_none());
    let strings: Vec<_> = lex
        .tokens
        .iter()
        .filter_map(|t| match &t.kind {
            lexer::TokenKind::String(s) => Some(s.clone()),
            _ => None,
        })
        .collect();
    assert_eq!(strings, vec!["x\ny\"z".to_string()]);
}

#[test]
fn strings_may_span_lines() {
    assert_eq!(codes("let s = \"a\nb\";"), Vec::<&str>::new());
}

#[test]
fn unterminated_string_warns() {
    assert!(has("let s = \"abc", "lex"));
}

#[test]
fn semicolons_are_allowed_everywhere() {
    let src = "let x = 1;\nx = 2;\n;\nif x == 2 { x = 3; ; }\nwhile x < 5 { x += 1; };";
    assert_eq!(codes(src), Vec::<&str>::new());
}

#[test]
fn let_needs_semicolon() {
    assert!(has("let x = 1\nlet y = 2;", "missing-semicolon") || !check("let x = 1\nlet y = 2;").is_empty());
}

#[test]
fn else_if_is_invalid() {
    assert!(has("let a = 1; if a { } else if a { }", "no-else-if"));
}

#[test]
fn member_after_call_is_syntax_error() {
    assert!(has("fn f() { 1 }\nlet r = f().x;", "call-member"));
}

#[test]
fn number_literals() {
    let src = "let a = 3.14; let b = 1.; let c = 1e3; let d = 2.5E-2; let e = 2f;";
    assert_eq!(codes(src), Vec::<&str>::new());
    for bad in ["12abc", "1e", "1e+", "1.2.3", "99999999999", "1e99"] {
        let src = format!("let x = {bad};");
        assert!(!check(&src).is_empty(), "{bad}");
    }
    assert!(has("let a = 5 / 0.0;", "div-zero"));
}

#[test]
fn unknown_character_is_fatal() {
    assert!(has("let x = 1; $", "lex-fatal"));
}

#[test]
fn shorthand_needs_following_comma() {
    assert!(has("let a = 1; let o = { a };", "shorthand-comma"));
    assert!(!has("let a = 1; let o = { a, };", "shorthand-comma"));
    assert!(!has("let a = 1; let o = { a, b: 2 };", "shorthand-comma"));
}

#[test]
fn mixed_logical_operators_warn() {
    assert!(has("let a = 1; let b = a || a && a;", "mixed-logical"));
    assert!(!has("let a = 1; let b = a || a || a;", "mixed-logical"));
    assert!(!has("let a = 1; let b = (a || a) && a;", "mixed-logical"));
}

#[test]
fn string_plus_string_is_valid() {
    assert!(!has("let s = \"a\" + \"b\";", "type-mismatch"));
    assert!(!has("let s = \"a\"; s += \"b\";", "type-mismatch"));
}

#[test]
fn mixed_arithmetic_warns() {
    assert!(has("let s = \"a\" + 1;", "type-mismatch"));
    assert!(has("let s = 2 * \"a\";", "type-mismatch"));
}

#[test]
fn modulo_and_division_by_zero() {
    assert!(has("let a = 5 % 0;", "mod-zero"));
    assert!(has("let a = 5 / 0;", "div-zero"));
    assert!(!has("let a = 5 % 2;", "mod-zero"));
}

#[test]
fn string_indexing_is_allowed() {
    let c = codes("let s = \"abc\"; let c = s[0];");
    assert!(c.is_empty(), "{c:?}");
}

#[test]
fn string_comparison_warns() {
    assert!(has("let a = \"a\" < \"b\";", "string-compare"));
}

#[test]
fn arrays_and_objects_compare_deeply() {
    assert_eq!(codes("let a = [1] == [1]; let b = {x: 1} != {x: 1};"), Vec::<&str>::new());
}

#[test]
fn reassigned_variable_is_not_type_checked() {
    let src = "let x = 1; x = \"a\"; let y = x + \"b\";";
    assert!(!has(src, "type-mismatch"));
}

#[test]
fn const_and_target_checks() {
    assert!(has("const c = 1; c = 2;", "assign-const"));
    assert!(has("const c = 1; c += 2;", "assign-const"));
    assert!(has("print = 1;", "assign-const"));
    assert!(has("let s = \"ab\"; s[0] = \"x\";", "assign-target"));
    assert!(has("let a = [1]; a.length = 2;", "assign-target"));
    assert!(has("let x = 1; let x = 2;", "redeclare"));
}

#[test]
fn undeclared_names() {
    assert!(has("let a = nope;", "undeclared"));
    // predeclared constants
    assert_eq!(codes("print(true, false, null); import(\"@std\");"), Vec::<&str>::new());
}

#[test]
fn calling_a_non_function() {
    assert!(has("let n = 1; n();", "call-non-function"));
    assert!(!has("let n = 1; n = print; n();", "call-non-function"));
}

#[test]
fn std_import_declares_names() {
    let src = "import(\"@std\")\nprint(Math.sqrt(4), List.map([1], Fn.id), str(1));";
    assert_eq!(codes(src), Vec::<&str>::new());
    assert!(has("print(Math.PI);", "undeclared"));
}

#[test]
fn std_json_loads_std() {
    assert_eq!(
        codes("import(\"@std_json\")\nprint(Json.parse(\"1\"), Str.upper(\"a\"));"),
        Vec::<&str>::new()
    );
}

#[test]
fn std_does_not_load_base() {
    assert!(has("import(\"@std\")\nprintln(\"x\");", "undeclared"));
    assert_eq!(codes("import(\"@base\")\nprintln(\"x\");"), Vec::<&str>::new());
}

#[test]
fn unknown_std_member_and_module() {
    assert!(has("import(\"@std\")\nlet a = Math.nope;", "unknown-member"));
    assert!(has("import(\"@nope\")", "unknown-module"));
    assert!(has("import(1)", "import-argument"));
}

#[test]
fn import_inside_function_stays_local() {
    let src = "fn f() { import(\"@std\") Math.abs(1) }\nlet a = Math.abs(1);";
    let c = codes(src);
    assert_eq!(c, vec!["undeclared"]);
}

#[test]
fn redeclaring_an_imported_name_errors() {
    assert!(has("import(\"@std\")\nlet Math = 1;", "redeclare"));
}

fn on_big_stack<F: FnOnce() + Send + 'static>(f: F) {
    std::thread::Builder::new()
        .stack_size(256 * 1024 * 1024)
        .spawn(f)
        .unwrap()
        .join()
        .unwrap();
}

#[test]
fn long_chains_are_bounded() {
    on_big_stack(|| {
        for src in [
            format!("let x = 1{};", " + 1".repeat(100_000)),
            format!("let x = f{};", "()".repeat(100_000)),
            format!("let x = a{};", ".b".repeat(100_000)),

        ] {
            let d = check(&src);
            assert!(!d.is_empty());
        }
        let d = check(&format!("let x = 1{};", " + 1".repeat(100_000)));
        assert!(d.iter().any(|d| d.code == Some("depth")));
    });
}

#[test]
fn deep_nesting_does_not_overflow() {
    on_big_stack(|| {
    let src = format!("let x = {}1;", "-".repeat(100_000));
    let d = check(&src);
    assert!(d.iter().any(|d| d.code == Some("depth")));
    let src = format!("let x = {}1{};", "(".repeat(100_000), ")".repeat(100_000));
    let d = check(&src);
    assert!(d.iter().any(|d| d.code == Some("depth")));
    let src = format!("{}{}", "if 1 { ".repeat(5_000), "}".repeat(5_000));
    let d = check(&src);
    assert!(d.iter().any(|d| d.code == Some("depth")));
    });
}

#[test]
fn file_imports_resolve_names() {
    let dir = std::env::temp_dir().join(format!("fling_lsp_test_{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(dir.join("lib")).unwrap();
    fs::write(
        dir.join("lib/util.fling"),
        "import(\"@std\")\nfn helper(a, b) { a + b }\nconst LIMIT = 3;\n",
    )
    .unwrap();
    fs::write(dir.join("main.fling"), "import(\"lib/util.fling\")\nprint(helper(1, 2), LIMIT, Math.abs(1));\n").unwrap();

    let main_path = dir.join("main.fling");
    let text = fs::read_to_string(&main_path).unwrap();
    let resolver = FsResolver::new(vec![dir.clone()], Some(Path::new(&main_path)), vec![]);
    let (diags, a) = check_with(&text, &resolver);
    assert!(diags.is_empty(), "{diags:?}");
    let helper = a.symbols.iter().find(|s| s.name == "helper").unwrap();
    assert!(helper.origin.is_some());
    assert_eq!(helper.params.as_deref().map(|p| p.len()), Some(2));

    // Arity is checked against the imported function.
    let bad = "import(\"lib/util.fling\")\nhelper(1);\n";
    let (diags, _) = check_with(bad, &resolver);
    assert!(diags.iter().any(|d| d.code == Some("arity")));

    // Missing file: warning, and undeclared names are softened.
    let missing = "import(\"nope.fling\")\nfoo();\n";
    let (diags, _) = check_with(missing, &resolver);
    assert!(diags.iter().any(|d| d.code == Some("import-not-found")));
    let undeclared = diags.iter().find(|d| d.code == Some("undeclared")).unwrap();
    assert_eq!(undeclared.severity, Severity::Warning);

    let _ = fs::remove_dir_all(&dir);
}

#[test]
fn import_cycles_terminate() {
    let dir = std::env::temp_dir().join(format!("fling_lsp_cycle_{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("a.fling"), "import(\"b.fling\")\nfn fa() { 1 }\n").unwrap();
    fs::write(dir.join("b.fling"), "import(\"a.fling\")\nfn fb() { 1 }\n").unwrap();
    let main = dir.join("a.fling");
    let text = fs::read_to_string(&main).unwrap();
    let resolver = FsResolver::new(vec![dir.clone()], Some(Path::new(&main)), vec![]);
    let (diags, _) = check_with(&text, &resolver);
    assert!(diags.iter().all(|d| d.severity != Severity::Error), "{diags:?}");
    let _ = fs::remove_dir_all(&dir);
}

#[test]
fn member_assignment_is_allowed() {
    let src = "const o = {a: 1}; o.a = 2; o.b += 1; o[\"c\"] = 3; let l = [o]; l[0].a = 4;";
    assert_eq!(codes(src), Vec::<&str>::new());
    assert_eq!(
        codes("import(\"@std\")\nMath.extra = 1; print(Math.extra);"),
        Vec::<&str>::new()
    );
}

#[test]
fn name_guard() {
    assert_eq!(codes("if __name__ == \"__main__\" { print(1) }"), Vec::<&str>::new());
}

#[test]
fn new_std_modules() {
    for (module, expr) in [
        ("@std_toml", "Toml.parse(\"\"), Str.upper(\"a\")"),
        ("@std_yaml", "Yaml.parseAll(\"\"), List.len(null)"),
        ("@std_curl", "Curl.curl(\"x\")"),
        ("@std_dll", "Dll.open(\"x\")"),
    ] {
        let src = format!("import(\"{module}\")\nprint({expr});");
        assert_eq!(codes(&src), Vec::<&str>::new(), "{module}");
    }
}

#[test]
fn for_loops() {
    let ok = "const l = [1, 2]; for (x : l) { let y = x; print(y) } for (const e : [3]) { print(e) }";
    assert_eq!(codes(ok), Vec::<&str>::new());
    assert!(has("for (const x : [1]) { x = 2 }", "assign-const"));
    assert!(has("for (x : [1]) {} print(x)", "undeclared"));
    assert!(has("for (x : [1]) { let x = 2 }", "redeclare"));
    assert!(has("for (x : 5) {}", "for-non-array"));
    assert!(has("for x : [1] {}", "syntax"));
}
