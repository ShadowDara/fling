//! Static semantic analysis for Fling (spec section 11.1-11.4).
//!
//! Builds a scope/symbol table that mirrors the reference interpreter's
//! `Environment` model (spec section 3): every `while` loop body and every
//! function call gets its own scope, but `if`/`else` blocks do **not** get
//! their own scope -- declarations inside them land directly in the
//! enclosing scope, which this analyzer reproduces so it doesn't flag
//! false positives (or miss real ones).
//!
//! `import("...")` statements are resolved here: `@std`-style modules come
//! from [`crate::stdlib`], file imports are resolved through an
//! [`ImportResolver`] (the server reads the file from disk). Imported names
//! are declared in the scope that contains the `import` call, exactly like
//! the interpreter runs the module in the caller's scope.
//!
//! Undefined names, `const` assignments and invalid assignment targets are
//! runtime errors in the interpreter; this module reports them in the editor.

use std::collections::{HashMap, HashSet};

use crate::ast::*;
use crate::diagnostics::Diag;
use crate::lexer::Span;
use crate::stdlib;

/// Where an imported name was declared (for go-to-definition).
#[derive(Debug, Clone)]
pub struct Origin {
    pub path: String,
    pub span: Span,
}

/// A name that an `import(...)` brings into scope.
#[derive(Debug, Clone)]
pub struct ImportedName {
    pub name: String,
    pub kind: SymbolKind,
    pub simple_type: SimpleType,
    pub params: Option<Vec<String>>,
    pub members: Option<Vec<String>>,
    pub members_exact: bool,
    pub doc: Option<String>,
    /// Human readable source, e.g. `@std` or `lib/util.fling`.
    pub from: String,
    pub origin: Option<Origin>,
}

pub enum ImportResolution {
    Names(Vec<ImportedName>),
    /// The file could not be found / read.
    Unresolved,
}

/// Resolves `import("file.fling")` to the names it declares.
pub trait ImportResolver {
    fn resolve_file(&self, path: &str) -> ImportResolution;
}

/// Resolver that knows no files (everything is unresolved).
pub struct NoResolver;

impl ImportResolver for NoResolver {
    fn resolve_file(&self, _path: &str) -> ImportResolution {
        ImportResolution::Unresolved
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SymbolKind {
    Let,
    Const,
    Param,
    Function,
    /// Built-in global (`true`, `false`, `null`, `print`).
    Global,
}

impl SymbolKind {
    pub fn label(&self) -> &'static str {
        match self {
            SymbolKind::Let => "let variable",
            SymbolKind::Const => "const variable",
            SymbolKind::Param => "function parameter",
            SymbolKind::Function => "function",
            SymbolKind::Global => "built-in global",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SimpleType {
    Number,
    String,
    Boolean,
    Null,
    Array,
    Object,
    Function,
    Unknown,
}

impl SimpleType {
    pub fn label(&self) -> &'static str {
        match self {
            SimpleType::Number => "Number",
            SimpleType::String => "String",
            SimpleType::Boolean => "Boolean",
            SimpleType::Null => "Null",
            SimpleType::Array => "Array",
            SimpleType::Object => "Object",
            SimpleType::Function => "Function",
            SimpleType::Unknown => "unknown",
        }
    }
}

pub type SymbolId = usize;
pub type ScopeId = usize;

#[derive(Debug, Clone)]
pub struct Symbol {
    pub id: SymbolId,
    pub name: String,
    pub kind: SymbolKind,
    pub decl_span: Span,
    pub scope: ScopeId,
    pub simple_type: SimpleType,
    pub object_keys: Option<Vec<String>>,
    pub params: Option<Vec<String>>,
    pub fn_body_span: Option<Span>,
    /// Declared by an `import(...)`, not in this document.
    pub imported: bool,
    /// For imported names: the module/file they come from.
    pub imported_from: Option<String>,
    /// Where the name is declared when that is in another file.
    pub origin: Option<Origin>,
    pub doc: Option<String>,
    /// `object_keys` is the complete member list (std module namespaces).
    pub members_exact: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ScopeKind {
    Global,
    Function,
    While,
}

#[derive(Debug, Clone)]
pub struct Scope {
    pub parent: Option<ScopeId>,
    pub kind: ScopeKind,
    pub symbols: HashMap<String, SymbolId>,
}

#[derive(Debug, Clone)]
pub struct Use {
    pub span: Span,
    pub symbol: Option<SymbolId>,
    pub is_write: bool,
    pub is_decl: bool,
}

#[derive(Debug, Clone)]
pub struct OpHover {
    pub span: Span,
    pub text: String,
}

pub struct Analysis {
    pub symbols: Vec<Symbol>,
    pub scopes: Vec<Scope>,
    pub diags: Vec<Diag>,
    pub uses: Vec<Use>,
    /// (span, scope) pairs for every block-like container, used to find the
    /// innermost scope at a given cursor position (for completion).
    pub containers: Vec<(Span, ScopeId)>,
    pub op_hovers: Vec<OpHover>,
    /// Spans of property *names* (object literal keys, `.member` names) --
    /// these are not variables and get their own semantic token category.
    pub property_spans: Vec<Span>,
}

pub fn analyze(program: &Program, file_span: Span) -> Analysis {
    analyze_with(program, file_span, &NoResolver)
}

pub fn analyze_with(
    program: &Program,
    file_span: Span,
    resolver: &dyn ImportResolver,
) -> Analysis {
    let mut assigned_names = HashSet::new();
    collect_assigned(&program.body, &mut assigned_names);

    let mut a = Analyzer {
        symbols: Vec::new(),
        scopes: Vec::new(),
        diags: Vec::new(),
        uses: Vec::new(),
        containers: Vec::new(),
        op_hovers: Vec::new(),
        property_spans: Vec::new(),
        resolver,
        assigned_names,
        has_unknown_import: false,
    };

    let global = a.new_scope(None, ScopeKind::Global);
    a.predeclare_global(global);

    a.declare_block(&program.body, global);
    a.containers.push((file_span, global));
    a.analyze_block(&program.body, global);

    // If some import could not be resolved, names it would have provided
    // are reported as undeclared; soften those so they don't look certain.
    if a.has_unknown_import {
        for d in a.diags.iter_mut() {
            if d.code.as_deref() == Some("undeclared") {
                d.severity = crate::diagnostics::Severity::Warning;
                d.message.push_str(" (an import in this file could not be resolved and may provide it)");
            }
        }
    }

    Analysis {
        symbols: a.symbols,
        scopes: a.scopes,
        diags: a.diags,
        uses: a.uses,
        containers: a.containers,
        op_hovers: a.op_hovers,
        property_spans: a.property_spans,
    }
}

/// Names that a file brings into the scope of whoever imports it: every
/// symbol in its global scope (own declarations and its own imports).
pub fn exports_of(analysis: &Analysis, path: &str, from: &str) -> Vec<ImportedName> {
    let mut out = Vec::new();
    let Some(global) = analysis.scopes.first() else {
        return out;
    };
    let mut ids: Vec<_> = global.symbols.values().copied().collect();
    ids.sort();
    for id in ids {
        let s = &analysis.symbols[id];
        if s.kind == SymbolKind::Global {
            continue;
        }
        let (origin, from_label) = if s.imported {
            (s.origin.clone(), s.imported_from.clone().unwrap_or_else(|| from.to_string()))
        } else {
            (
                Some(Origin {
                    path: path.to_string(),
                    span: s.decl_span,
                }),
                from.to_string(),
            )
        };
        out.push(ImportedName {
            name: s.name.clone(),
            kind: s.kind,
            simple_type: s.simple_type,
            params: s.params.clone(),
            members: s.object_keys.clone(),
            members_exact: s.members_exact,
            doc: s.doc.clone(),
            from: from_label,
            origin,
        });
    }
    out
}

fn collect_assigned(stmts: &[Stmt], out: &mut HashSet<String>) {
    for s in stmts {
        match s {
            Stmt::VarDecl(d) => {
                if let Some(v) = &d.value {
                    collect_assigned_expr(v, out);
                }
            }
            Stmt::FunctionDecl(d) => collect_assigned(&d.body, out),
            Stmt::If(i) => {
                collect_assigned_expr(&i.condition, out);
                collect_assigned(&i.then_branch, out);
                if let Some(e) = &i.else_branch {
                    collect_assigned(e, out);
                }
            }
            Stmt::While(w) => {
                collect_assigned_expr(&w.condition, out);
                collect_assigned(&w.body, out);
            }
            Stmt::For(f) => {
                collect_assigned_expr(&f.iterable, out);
                collect_assigned(&f.body, out);
            }
            Stmt::ExprStmt(e) => collect_assigned_expr(&e.expr, out),
            Stmt::Empty(_) | Stmt::Error(_) => {}
        }
    }
}

fn collect_assigned_expr(e: &Expr, out: &mut HashSet<String>) {
    match e {
        Expr::Assignment { target, value, .. } | Expr::CompoundAssignment { target, value, .. } => {
            if let Expr::Identifier { name, .. } = target.as_ref() {
                out.insert(name.clone());
            } else {
                collect_assigned_expr(target, out);
            }
            collect_assigned_expr(value, out);
        }
        Expr::Logical { left, right, .. } | Expr::Binary { left, right, .. } => {
            collect_assigned_expr(left, out);
            collect_assigned_expr(right, out);
        }
        Expr::Unary { operand, .. } => collect_assigned_expr(operand, out),
        Expr::Call { callee, args, .. } => {
            collect_assigned_expr(callee, out);
            for a in args {
                collect_assigned_expr(a, out);
            }
        }
        Expr::Member { object, property, .. } => {
            collect_assigned_expr(object, out);
            collect_assigned_expr(property, out);
        }
        Expr::ArrayLiteral { elements, .. } => {
            for x in elements {
                collect_assigned_expr(x, out);
            }
        }
        Expr::ObjectLiteral { properties, .. } => {
            for p in properties {
                if let Some(v) = &p.value {
                    collect_assigned_expr(v, out);
                }
            }
        }
        Expr::Identifier { .. }
        | Expr::NumericLiteral { .. }
        | Expr::StringLiteral { .. }
        | Expr::Error(_) => {}
    }
}

struct Analyzer<'r> {
    symbols: Vec<Symbol>,
    scopes: Vec<Scope>,
    diags: Vec<Diag>,
    uses: Vec<Use>,
    containers: Vec<(Span, ScopeId)>,
    op_hovers: Vec<OpHover>,
    property_spans: Vec<Span>,
    resolver: &'r dyn ImportResolver,
    /// Names that are the target of an assignment anywhere in the file;
    /// their type can't be trusted from the declaration alone.
    assigned_names: HashSet<String>,
    has_unknown_import: bool,
}

impl<'r> Analyzer<'r> {
    fn new_scope(&mut self, parent: Option<ScopeId>, kind: ScopeKind) -> ScopeId {
        self.scopes.push(Scope {
            parent,
            kind,
            symbols: HashMap::new(),
        });
        self.scopes.len() - 1
    }

    fn add_symbol(
        &mut self,
        name: String,
        kind: SymbolKind,
        decl_span: Span,
        scope: ScopeId,
    ) -> SymbolId {
        let id = self.symbols.len();
        self.symbols.push(Symbol {
            id,
            name,
            kind,
            decl_span,
            scope,
            simple_type: SimpleType::Unknown,
            object_keys: None,
            params: None,
            fn_body_span: None,
            imported: false,
            imported_from: None,
            origin: None,
            doc: None,
            members_exact: false,
        });
        id
    }

    fn predeclare_global(&mut self, scope: ScopeId) {
        let zero = Span::default();
        for (name, kind, ty) in [
            ("true", SymbolKind::Global, SimpleType::Boolean),
            ("false", SymbolKind::Global, SimpleType::Boolean),
            ("null", SymbolKind::Global, SimpleType::Null),
            ("print", SymbolKind::Global, SimpleType::Function),
            ("import", SymbolKind::Global, SimpleType::Function),
            ("__name__", SymbolKind::Global, SimpleType::String),
        ] {
            let id = self.add_symbol(name.to_string(), kind, zero, scope);
            self.symbols[id].simple_type = ty;
            self.scopes[scope].symbols.insert(name.to_string(), id);
        }
    }

    fn resolve(&self, name: &str, scope: ScopeId) -> Option<SymbolId> {
        let mut cur = Some(scope);
        while let Some(s) = cur {
            if let Some(id) = self.scopes[s].symbols.get(name) {
                return Some(*id);
            }
            cur = self.scopes[s].parent;
        }
        None
    }

    // ---- declaration collection (crosses if/else, stops at while/fn) ----

    fn declare_block(&mut self, stmts: &[Stmt], scope: ScopeId) {
        for stmt in stmts {
            match stmt {
                Stmt::VarDecl(d) => self.declare_var(d, scope),
                Stmt::FunctionDecl(d) => self.declare_fn(d, scope),
                Stmt::If(s) => {
                    self.declare_block(&s.then_branch, scope);
                    if let Some(else_b) = &s.else_branch {
                        self.declare_block(else_b, scope);
                    }
                }
                Stmt::ExprStmt(s) => self.declare_import(&s.expr, scope),
                Stmt::While(_) | Stmt::For(_) | Stmt::Empty(_) | Stmt::Error(_) => {}
            }
        }
    }

    /// Handles a statement-level `import("...")`: declares the names the
    /// module provides in `scope`.
    fn declare_import(&mut self, expr: &Expr, scope: ScopeId) {
        let Expr::Call { callee, args, .. } = expr else {
            return;
        };
        let Expr::Identifier { name, .. } = callee.as_ref() else {
            return;
        };
        if name != "import" {
            return;
        }
        let Some(first) = args.first() else {
            self.diags.push(
                Diag::error(
                    expr.span(),
                    "`import` needs a file path or a standard module name as a string -- the \
                     interpreter throws a runtime error otherwise",
                )
                .with_code("import-argument"),
            );
            return;
        };
        let Expr::StringLiteral { value, span } = first else {
            if matches!(
                first,
                Expr::NumericLiteral { .. } | Expr::ArrayLiteral { .. } | Expr::ObjectLiteral { .. }
            ) {
                self.diags.push(
                    Diag::error(
                        first.span(),
                        "`import` expects a string (file path or `@module` name) -- the \
                         interpreter throws a runtime error otherwise",
                    )
                    .with_code("import-argument"),
                );
            } else {
                // Computed module name: can't know what it provides.
                self.has_unknown_import = true;
            }
            return;
        };

        if value.starts_with('@') {
            if stdlib::find(value).is_none() {
                self.diags.push(
                    Diag::error(
                        *span,
                        format!(
                            "unknown standard module '{}' -- available: {}",
                            value,
                            stdlib::module_names().join(", ")
                        ),
                    )
                    .with_code("unknown-module"),
                );
                return;
            }
            for (module, export) in stdlib::exports_with_deps(value) {
                let mut n = ImportedName {
                    name: export.name.to_string(),
                    kind: SymbolKind::Const,
                    simple_type: SimpleType::Unknown,
                    params: None,
                    members: None,
                    members_exact: false,
                    doc: Some(export.doc.to_string()),
                    from: module.name.to_string(),
                    origin: None,
                };
                match export.kind {
                    stdlib::ExportKind::Function(params) => {
                        n.kind = SymbolKind::Function;
                        n.simple_type = SimpleType::Function;
                        n.params = params.map(|p| p.iter().map(|s| s.to_string()).collect());
                    }
                    stdlib::ExportKind::Object(members) => {
                        n.simple_type = SimpleType::Object;
                        n.members = Some(members.iter().map(|s| s.to_string()).collect());
                        n.members_exact = true;
                    }
                    stdlib::ExportKind::Text => {
                        n.simple_type = SimpleType::String;
                    }
                }
                self.add_imported(scope, n);
            }
        } else {
            match self.resolver.resolve_file(value) {
                ImportResolution::Names(names) => {
                    for n in names {
                        self.add_imported(scope, n);
                    }
                }
                ImportResolution::Unresolved => {
                    self.has_unknown_import = true;
                    self.diags.push(
                        Diag::warning(
                            *span,
                            format!(
                                "cannot find '{value}' -- imports are resolved relative to the \
                                 working directory the script is run from"
                            ),
                        )
                        .with_code("import-not-found"),
                    );
                }
            }
        }
    }

    fn add_imported(&mut self, scope: ScopeId, n: ImportedName) {
        if self.scopes[scope].symbols.contains_key(&n.name) {
            return; // already provided (e.g. same module imported twice)
        }
        let id = self.add_symbol(n.name.clone(), n.kind, Span::default(), scope);
        let s = &mut self.symbols[id];
        s.simple_type = n.simple_type;
        s.params = n.params;
        s.object_keys = n.members;
        s.members_exact = n.members_exact;
        s.doc = n.doc;
        s.imported = true;
        s.imported_from = Some(n.from);
        s.origin = n.origin;
        self.scopes[scope].symbols.insert(n.name, id);
    }

    fn declare_var(&mut self, d: &VarDecl, scope: ScopeId) {
        if d.identifier.is_empty() {
            return; // already reported as a parse error
        }
        if self.scopes[scope].symbols.contains_key(&d.identifier) {
            self.diags.push(
                Diag::error(
                    d.identifier_span,
                    format!(
                        "cannot redeclare '{}' -- it already exists in this scope \
                         (the interpreter throws a runtime error here)",
                        d.identifier
                    ),
                )
                .with_code("redeclare"),
            );
            return;
        }
        let kind = if d.constant {
            SymbolKind::Const
        } else {
            SymbolKind::Let
        };
        let id = self.add_symbol(d.identifier.clone(), kind, d.identifier_span, scope);
        self.scopes[scope].symbols.insert(d.identifier.clone(), id);
        self.uses.push(Use {
            span: d.identifier_span,
            symbol: Some(id),
            is_write: true,
            is_decl: true,
        });
    }

    fn declare_fn(&mut self, d: &FunctionDecl, scope: ScopeId) {
        if d.name.is_empty() {
            return;
        }
        if self.scopes[scope].symbols.contains_key(&d.name) {
            self.diags.push(
                Diag::error(
                    d.name_span,
                    format!(
                        "cannot redeclare '{}' in this scope -- a variable or function with \
                         that name already exists here (the interpreter throws a runtime error)",
                        d.name
                    ),
                )
                .with_code("redeclare"),
            );
            return;
        }
        let id = self.add_symbol(d.name.clone(), SymbolKind::Function, d.name_span, scope);
        self.symbols[id].simple_type = SimpleType::Function;
        self.scopes[scope].symbols.insert(d.name.clone(), id);
        self.uses.push(Use {
            span: d.name_span,
            symbol: Some(id),
            is_write: true,
            is_decl: true,
        });
    }

    // ---- analysis / use-resolution pass ---------------------------------

    fn analyze_block(&mut self, stmts: &[Stmt], scope: ScopeId) {
        for stmt in stmts {
            match stmt {
                Stmt::VarDecl(d) => {
                    if let Some(value) = &d.value {
                        self.analyze_expr(value, scope);
                        if !d.identifier.is_empty() {
                            if let Some(&id) = self.scopes[scope].symbols.get(&d.identifier) {
                                let ty = self.infer_type(value, scope);
                                self.symbols[id].simple_type = ty;
                                if let Expr::ObjectLiteral { properties, .. } = value {
                                    self.symbols[id].object_keys = Some(
                                        properties.iter().map(|p| p.key.clone()).collect(),
                                    );
                                }
                            }
                        }
                    }
                }
                Stmt::FunctionDecl(d) => {
                    let sym_id = self.scopes[scope].symbols.get(&d.name).copied();
                    let child = self.new_scope(Some(scope), ScopeKind::Function);
                    for (pname, pspan) in &d.parameters {
                        if pname.is_empty() {
                            continue;
                        }
                        if self.scopes[child].symbols.contains_key(pname) {
                            self.diags.push(
                                Diag::error(
                                    *pspan,
                                    format!("duplicate parameter name '{pname}'"),
                                )
                                .with_code("redeclare"),
                            );
                            continue;
                        }
                        let pid = self.add_symbol(pname.clone(), SymbolKind::Param, *pspan, child);
                        self.scopes[child].symbols.insert(pname.clone(), pid);
                        self.uses.push(Use {
                            span: *pspan,
                            symbol: Some(pid),
                            is_write: true,
                            is_decl: true,
                        });
                    }
                    self.declare_block(&d.body, child);
                    self.containers.push((d.body_span, child));
                    self.analyze_block(&d.body, child);
                    if let Some(id) = sym_id {
                        self.symbols[id].params =
                            Some(d.parameters.iter().map(|(n, _)| n.clone()).collect());
                        self.symbols[id].fn_body_span = Some(d.body_span);
                    }
                }
                Stmt::If(s) => {
                    self.analyze_expr(&s.condition, scope);
                    self.containers.push((s.then_span, scope));
                    self.analyze_block(&s.then_branch, scope);
                    if let Some(else_b) = &s.else_branch {
                        if let Some(espan) = s.else_span {
                            self.containers.push((espan, scope));
                        }
                        self.analyze_block(else_b, scope);
                    }
                }
                Stmt::While(s) => {
                    self.analyze_expr(&s.condition, scope);
                    let child = self.new_scope(Some(scope), ScopeKind::While);
                    self.declare_block(&s.body, child);
                    self.containers.push((s.body_span, child));
                    self.analyze_block(&s.body, child);
                }
                Stmt::For(s) => {
                    self.analyze_expr(&s.iterable, scope);
                    let ty = self.infer_type(&s.iterable, scope);
                    if !matches!(ty, SimpleType::Array | SimpleType::Unknown) {
                        self.diags.push(
                            Diag::error(s.iterable.span(), "for-loop iterable must be an array")
                                .with_code("for-non-array"),
                        );
                    }
                    let child = self.new_scope(Some(scope), ScopeKind::While);
                    self.declare_var(
                        &VarDecl {
                            constant: s.constant,
                            identifier: s.variable.clone(),
                            identifier_span: s.variable_span,
                            value: None,
                            span: s.variable_span,
                            has_semicolon: true,
                        },
                        child,
                    );
                    self.declare_block(&s.body, child);
                    self.containers.push((s.body_span, child));
                    self.analyze_block(&s.body, child);
                }
                Stmt::ExprStmt(s) => {
                    self.analyze_expr(&s.expr, scope);
                }
                Stmt::Empty(_) | Stmt::Error(_) => {}
            }
        }
    }

    fn analyze_expr(&mut self, expr: &Expr, scope: ScopeId) {
        match expr {
            Expr::Identifier { name, span } => {
                let sym = self.resolve(name, scope);
                self.uses.push(Use {
                    span: *span,
                    symbol: sym,
                    is_write: false,
                    is_decl: false,
                });
                if sym.is_none() {
                    self.diags.push(
                        Diag::error(
                            *span,
                            format!(
                                "undeclared variable or function '{name}' -- at runtime the \
                                 interpreter stops with a runtime error here"
                            ),
                        )
                        .with_code("undeclared"),
                    );
                }
            }
            Expr::NumericLiteral { .. } | Expr::StringLiteral { .. } | Expr::Error(_) => {}
            Expr::ArrayLiteral { elements, .. } => {
                for e in elements {
                    self.analyze_expr(e, scope);
                }
            }
            Expr::ObjectLiteral { properties, .. } => {
                for p in properties {
                    self.property_spans.push(p.key_span);
                    match &p.value {
                        Some(v) => self.analyze_expr(v, scope),
                        None => {
                            // Shorthand `{ key }` resolves `key` as a
                            // variable *at runtime*, not parse time (spec 5).
                            let sym = self.resolve(&p.key, scope);
                            self.uses.push(Use {
                                span: p.key_span,
                                symbol: sym,
                                is_write: false,
                                is_decl: false,
                            });
                            if sym.is_none() {
                                self.diags.push(
                                    Diag::error(
                                        p.key_span,
                                        format!(
                                            "undeclared variable '{}' used as shorthand object \
                                             property -- `{{ {} }}` needs a variable named '{}' \
                                             in scope",
                                            p.key, p.key, p.key
                                        ),
                                    )
                                    .with_code("undeclared"),
                                );
                            }
                        }
                    }
                }
            }
            Expr::Unary { operand, .. } => self.analyze_expr(operand, scope),
            Expr::Logical {
                left,
                right,
                op_span,
                ..
            } => {
                self.analyze_expr(left, scope);
                self.analyze_expr(right, scope);
                self.op_hovers.push(OpHover {
                    span: *op_span,
                    text: "**`&&` / `||`:** both operators have the *same* precedence and are \
                           evaluated left to right. Neither short-circuits -- both sides are \
                           always evaluated -- and the result is a Boolean. Falsy values are \
                           `null`, `false`, `0`, `\"\"`, `[]` and `{}`."
                        .to_string(),
                });
            }
            Expr::Binary {
                left,
                op,
                op_span,
                right,
                ..
            } => {
                self.analyze_expr(left, scope);
                self.analyze_expr(right, scope);

                let hover_text = match op {
                    BinaryOp::Mod => Some(
                        "**`%`:** floating-point remainder (`fmod`, so `5 % 2` is `1` and \
                         `7 % 2` is `1`, fractions are kept). `x % 0` evaluates to `NaN`."
                            .to_string(),
                    ),
                    BinaryOp::Div => Some(
                        "**`/`:** numbers only. Division by zero evaluates to `0` instead of \
                         raising an error or producing `Infinity`/`NaN`."
                            .to_string(),
                    ),
                    BinaryOp::Add => Some(
                        "**`+`:** `Number + Number` adds, `String + String` concatenates. Any \
                         other combination evaluates to `null`."
                            .to_string(),
                    ),
                    BinaryOp::Sub | BinaryOp::Mul => Some(format!(
                        "**`{}`:** numbers only; anything else evaluates to `null`.",
                        op.as_str()
                    )),
                    BinaryOp::EqEq | BinaryOp::NotEq => Some(
                        "**`==`/`!=`:** compare `null`, numbers, strings and booleans (values \
                         of different types are never equal). Arrays and objects are compared \
                         deeply; functions are never equal."
                            .to_string(),
                    ),
                    BinaryOp::Lt | BinaryOp::Gt | BinaryOp::Le | BinaryOp::Ge => Some(
                        "**Relational operator:** only compares the numeric value. Strings \
                         count as `0`, so comparing strings gives meaningless results -- use \
                         `Str.less` / `Str.cmp` from `import(\"@std\")`. `=<` and `=>` are \
                         accepted as aliases of `<=` and `>=`."
                            .to_string(),
                    ),
                };
                if let Some(text) = hover_text {
                    self.op_hovers.push(OpHover {
                        span: *op_span,
                        text,
                    });
                }

                let lt = self.infer_type(left, scope);
                let rt = self.infer_type(right, scope);
                self.check_binary_types(*op, lt, rt, expr.span(), right);
            }
            Expr::Assignment { target, value, .. } => {
                self.analyze_expr(value, scope);
                match target.as_ref() {
                    Expr::Identifier { name, span } => {
                        let sym = self.resolve(name, scope);
                        self.uses.push(Use {
                            span: *span,
                            symbol: sym,
                            is_write: true,
                            is_decl: false,
                        });
                        match sym {
                            None => {
                                self.diags.push(
                                    Diag::error(
                                        *span,
                                        format!("assignment to undeclared variable '{name}'"),
                                    )
                                    .with_code("undeclared"),
                                );
                            }
                            Some(id) => {
                                if self.is_constant(id) {
                                    self.diags.push(
                                        Diag::error(
                                            *span,
                                            format!(
                                                "cannot assign to constant '{name}' -- this is \
                                                 a runtime error"
                                            ),
                                        )
                                        .with_code("assign-const"),
                                    );
                                }
                            }
                        }
                    }
                    other => self.check_member_target(other, scope),
                }
            }
            Expr::CompoundAssignment {
                target,
                op,
                op_span,
                value,
                span,
            } => {
                self.analyze_expr(value, scope);

                let sym_name = op.as_str();
                let hover_text = match op {
                    BinaryOp::Mod => "**`%=`:** `a %= b` is `a = a % b` (floating-point \
                         remainder; `x % 0` is `NaN`)."
                        .to_string(),
                    BinaryOp::Div => "**`/=`:** `a /= b` is `a = a / b`. Division by zero \
                         yields `0` instead of an error."
                        .to_string(),
                    BinaryOp::Add => "**`+=`:** `a += b` is `a = a + b`: adds two numbers or \
                         concatenates two strings (`s += \"x\"`); other combinations evaluate \
                         to `null`."
                        .to_string(),
                    _ => format!(
                        "**`{sym_name}=`:** `a {sym_name}= b` is shorthand for `a = a {sym_name} b`."
                    ),
                };
                self.op_hovers.push(OpHover {
                    span: *op_span,
                    text: hover_text,
                });

                match target.as_ref() {
                    Expr::Identifier { name, span: tspan } => {
                        let sym = self.resolve(name, scope);
                        // A compound assignment both reads and writes the target.
                        self.uses.push(Use {
                            span: *tspan,
                            symbol: sym,
                            is_write: true,
                            is_decl: false,
                        });
                        match sym {
                            None => {
                                self.diags.push(
                                    Diag::error(
                                        *tspan,
                                        format!(
                                            "'{sym_name}=' on undeclared variable '{name}'"
                                        ),
                                    )
                                    .with_code("undeclared"),
                                );
                            }
                            Some(id) => {
                                if self.is_constant(id) {
                                    self.diags.push(
                                        Diag::error(
                                            *tspan,
                                            format!(
                                                "cannot assign to constant '{name}' with \
                                                 '{sym_name}=' -- this is a runtime error"
                                            ),
                                        )
                                        .with_code("assign-const"),
                                    );
                                }
                            }
                        }
                        let lt = self.infer_type(target, scope);
                        let rt = self.infer_type(value, scope);
                        self.check_binary_types(*op, lt, rt, *span, value);
                    }
                    other => self.check_member_target(other, scope),
                }
            }
            Expr::Call { callee, args, span } => {
                self.analyze_expr(callee, scope);
                for a in args {
                    self.analyze_expr(a, scope);
                }
                let callee_ty = self.infer_type(callee, scope);
                if matches!(
                    callee_ty,
                    SimpleType::Number
                        | SimpleType::String
                        | SimpleType::Boolean
                        | SimpleType::Null
                        | SimpleType::Array
                        | SimpleType::Object
                ) {
                    // `let abort = null; abort()` is how std's `panic` aborts on
                    // purpose, so a null callee is only a warning.
                    let message = format!(
                        "calling a {} value -- the interpreter throws a RuntimeError \
                         when the callee is not a function",
                        callee_ty.label()
                    );
                    let diag = if callee_ty == SimpleType::Null {
                        Diag::warning(callee.span(), message)
                    } else {
                        Diag::error(callee.span(), message)
                    };
                    self.diags.push(diag.with_code("call-non-function"));
                }
                if let Expr::Identifier { name, .. } = callee.as_ref() {
                    if let Some(id) = self.resolve(name, scope) {
                        if let Some(params) = self.symbols[id].params.clone() {
                            if params.len() != args.len() {
                                self.diags.push(
                                    Diag::warning(
                                        *span,
                                        format!(
                                            "'{}' expects {} argument{}, but {} {} passed -- \
                                             Fling does not check arity at runtime, so missing \
                                             arguments become Null and extra ones are silently \
                                             ignored",
                                            name,
                                            params.len(),
                                            if params.len() == 1 { "" } else { "s" },
                                            args.len(),
                                            if args.len() == 1 { "is" } else { "are" }
                                        ),
                                    )
                                    .with_code("arity"),
                                );
                            }
                        }
                    }
                }
            }
            Expr::Member {
                object,
                property,
                computed,
                span,
            } => {
                self.analyze_expr(object, scope);
                let obj_ty = self.infer_type(object, scope);
                if *computed {
                    self.analyze_expr(property, scope);
                } else if let Expr::Identifier { name, span: prop_span } = property.as_ref() {
                    self.property_spans.push(*prop_span);
                    if matches!(obj_ty, SimpleType::Array | SimpleType::String) && name != "length"
                    {
                        self.diags.push(
                            Diag::info(
                                *span,
                                format!(
                                    "only `.length` is supported on {}s in Fling -- `.{}` will \
                                     evaluate to null",
                                    obj_ty.label().to_lowercase(),
                                    name
                                ),
                            )
                            .with_code("member-unsupported"),
                        );
                    }
                    if let Expr::Identifier { name: oname, .. } = object.as_ref() {
                        if let Some(id) = self.resolve(oname, scope) {
                            let sym = &self.symbols[id];
                            if sym.members_exact {
                                if let Some(keys) = &sym.object_keys {
                                    if !keys.iter().any(|k| k == name) {
                                        self.diags.push(
                                            Diag::warning(
                                                *prop_span,
                                                format!(
                                                    "'{oname}' has no member '{name}' -- this \
                                                     evaluates to null"
                                                ),
                                            )
                                            .with_code("unknown-member"),
                                        );
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    /// `const` variables and predeclared globals (except `__name__`).
    fn is_constant(&self, id: SymbolId) -> bool {
        let s = &self.symbols[id];
        s.kind == SymbolKind::Const || (s.kind == SymbolKind::Global && s.name != "__name__")
    }

    /// `a[0] = ...`, `o.x = ...`, `o["x"] = ...`: allowed when the chain starts
    /// at a variable (even a `const` one).
    fn check_member_target(&mut self, target: &Expr, scope: ScopeId) {
        let mut root = target;
        while let Expr::Member { object, .. } = root {
            root = object;
        }
        let mut problem = None;
        match (target, root) {
            (Expr::Member { object, computed, .. }, Expr::Identifier { name, .. }) => {
                let object_type = self.infer_type(object, scope);
                if object_type == SimpleType::String
                    || (object_type == SimpleType::Array && !*computed)
                {
                    problem = Some(
                        "only object properties and array elements can be assigned -- this is \
                         a runtime error",
                    );
                }
                // The object may gain members, so its member list is no longer complete.
                if let Some(id) = self.resolve(name, scope) {
                    self.symbols[id].members_exact = false;
                }
            }
            _ => {
                problem = Some(
                    "assignment target must be a variable, an object property or an array element",
                );
            }
        }
        if let Some(message) = problem {
            self.diags
                .push(Diag::error(target.span(), message).with_code("assign-target"));
        }
        self.analyze_expr(target, scope);
    }

    /// Type-based warnings for arithmetic and comparison operators; only
    /// fires when both operand types are known with certainty.
    fn check_binary_types(
        &mut self,
        op: BinaryOp,
        lt: SimpleType,
        rt: SimpleType,
        span: Span,
        right: &Expr,
    ) {
        use SimpleType::*;
        let known = |t: SimpleType| t != Unknown;
        match op {
            BinaryOp::Add => {
                if known(lt) && known(rt) && !((lt == Number && rt == Number) || (lt == String && rt == String)) {
                    self.diags.push(
                        Diag::warning(
                            span,
                            format!(
                                "`+` between {} and {} evaluates to null -- `+` needs two numbers \
                                 or two strings (convert with `str(x)` from `import(\"@std\")`)",
                                lt.label(),
                                rt.label()
                            ),
                        )
                        .with_code("type-mismatch"),
                    );
                }
            }
            BinaryOp::Sub | BinaryOp::Mul | BinaryOp::Div | BinaryOp::Mod => {
                if (known(lt) && lt != Number) || (known(rt) && rt != Number) {
                    self.diags.push(
                        Diag::warning(
                            span,
                            format!(
                                "`{}` between {} and {} evaluates to null -- arithmetic only \
                                 works on two numbers",
                                op.as_str(),
                                lt.label(),
                                rt.label()
                            ),
                        )
                        .with_code("type-mismatch"),
                    );
                }
                if let Expr::NumericLiteral { value, .. } = right {
                    if value.trim_end_matches(['f', 'F']).parse::<f64>() == Ok(0.0) {
                        match op {
                            BinaryOp::Div => self.diags.push(
                                Diag::info(span, "division by zero evaluates to 0 in Fling")
                                    .with_code("div-zero"),
                            ),
                            BinaryOp::Mod => self.diags.push(
                                Diag::warning(span, "`x % 0` evaluates to NaN")
                                    .with_code("mod-zero"),
                            ),
                            _ => {}
                        }
                    }
                }
            }
            BinaryOp::Lt | BinaryOp::Gt | BinaryOp::Le | BinaryOp::Ge => {
                if lt == String || rt == String {
                    self.diags.push(
                        Diag::warning(
                            span,
                            "relational operators only compare the numeric value, strings count \
                             as 0 -- use `Str.less(a, b)` / `Str.cmp(a, b)` from \
                             `import(\"@std\")` to compare strings",
                        )
                        .with_code("string-compare"),
                    );
                }
            }
            BinaryOp::EqEq | BinaryOp::NotEq => {}
        }
    }

    /// Very small best-effort static type inference: only looks at literal
    /// syntax and declared variable types. Names that are assigned anywhere
    /// in the file (and parameters) are treated as unknown.
    fn infer_type(&self, expr: &Expr, scope: ScopeId) -> SimpleType {
        match expr {
            Expr::NumericLiteral { .. } => SimpleType::Number,
            Expr::StringLiteral { .. } => SimpleType::String,
            Expr::ArrayLiteral { .. } => SimpleType::Array,
            Expr::ObjectLiteral { .. } => SimpleType::Object,
            Expr::Unary {
                op: UnaryOp::Not, ..
            } => SimpleType::Boolean,
            Expr::Unary {
                op: UnaryOp::Neg, ..
            } => SimpleType::Number,
            Expr::Logical { .. } => SimpleType::Boolean,
            Expr::Binary { left, right, op, .. } => match op {
                BinaryOp::EqEq
                | BinaryOp::NotEq
                | BinaryOp::Lt
                | BinaryOp::Gt
                | BinaryOp::Le
                | BinaryOp::Ge => SimpleType::Boolean,
                _ => {
                    let l = self.infer_type(left, scope);
                    let r = self.infer_type(right, scope);
                    match (op, l, r) {
                        (BinaryOp::Add, SimpleType::String, SimpleType::String) => {
                            SimpleType::String
                        }
                        (_, SimpleType::Number, SimpleType::Number) => SimpleType::Number,
                        _ => SimpleType::Unknown,
                    }
                }
            },
            Expr::Identifier { name, .. } => match self.resolve(name, scope) {
                Some(id) => {
                    let s = &self.symbols[id];
                    let stable = (matches!(s.kind, SymbolKind::Const | SymbolKind::Global)
                        && name != "__name__")
                        || !self.assigned_names.contains(name);
                    if stable && s.kind != SymbolKind::Param {
                        s.simple_type
                    } else {
                        SimpleType::Unknown
                    }
                }
                None => SimpleType::Unknown,
            },
            _ => SimpleType::Unknown,
        }
    }
}

/// Finds the innermost container span that contains `pos`, returning its
/// scope id. Falls back to `default_scope` (usually the global scope) if
/// nothing matches.
pub fn scope_at(containers: &[(Span, ScopeId)], pos: crate::lexer::Pos, default_scope: ScopeId) -> ScopeId {    let mut best: Option<(Span, ScopeId)> = None;
    for &(span, scope) in containers {
        if contains(span, pos) {
            let smaller = match best {
                None => true,
                Some((b, _)) => size(span) <= size(b),
            };
            if smaller {
                best = Some((span, scope));
            }
        }
    }
    best.map(|(_, s)| s).unwrap_or(default_scope)
}

fn contains(span: Span, pos: crate::lexer::Pos) -> bool {
    let after_start = (pos.line, pos.col) >= (span.start.line, span.start.col);
    let before_end = (pos.line, pos.col) <= (span.end.line, span.end.col);
    after_start && before_end
}

fn size(span: Span) -> (u32, u32) {
    let lines = span.end.line.saturating_sub(span.start.line);
    (lines, span.end.col.saturating_sub(span.start.col))
}
