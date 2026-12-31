//! tower-lsp `Backend` implementation: wires the lexer/parser/analysis
//! pipeline up to the LSP protocol (diagnostics, hover, go-to-definition,
//! find-references, completion).

use std::path::PathBuf;
use std::sync::RwLock;

use dashmap::DashMap;
use tower_lsp::jsonrpc::Result as RpcResult;
use tower_lsp::lsp_types::*;
use tower_lsp::{Client, LanguageServer};

use crate::analysis::{self, Analysis, SimpleType, SymbolKind};
use crate::ast::Program;
use crate::diagnostics::{Diag, Severity};
use crate::lexer::{self, Pos, Span};
use crate::imports::FsResolver;
use crate::parser;
use crate::stdlib;

pub struct Document {
    pub text: String,
    pub program: Program,
    pub analysis: Analysis,
    pub diags: Vec<Diag>,
}

pub struct Backend {
    pub client: Client,
    pub docs: DashMap<Url, Document>,
    /// Workspace folders, used to resolve `import("file")`.
    pub roots: RwLock<Vec<PathBuf>>,
}

impl Backend {
    pub fn new(client: Client) -> Self {
        Backend {
            client,
            docs: DashMap::new(),
            roots: RwLock::new(Vec::new()),
        }
    }

    fn resolver_for(&self, uri: &Url) -> FsResolver {
        let roots = self.roots.read().map(|r| r.clone()).unwrap_or_default();
        let open_docs = self
            .docs
            .iter()
            .filter_map(|e| {
                let p = e.key().to_file_path().ok()?;
                Some((std::fs::canonicalize(&p).unwrap_or(p), e.value().text.clone()))
            })
            .collect();
        let doc_path = uri.to_file_path().ok();
        FsResolver::new(roots, doc_path.as_deref(), open_docs)
    }

    fn analyze_text(text: &str, resolver: &FsResolver) -> Document {
        let lex = lexer::tokenize(text);
        let (program, mut diags) = parser::parse(&lex.tokens);

        for w in &lex.warnings {
            diags.push(Diag::warning(w.span, w.message.clone()).with_code("lex"));
        }
        if let Some(f) = &lex.fatal {
            diags.push(Diag::error(f.span, f.message.clone()).with_code("lex-fatal"));
        }

        let file_span = whole_file_span(text);
        let analysis = analysis::analyze_with(&program, file_span, resolver);

        let mut all = diags;
        all.extend(analysis.diags.clone());

        Document {
            text: text.to_string(),
            program,
            analysis,
            diags: all,
        }
    }

    async fn publish(&self, uri: Url, doc: &Document) {
        let diags: Vec<Diagnostic> = doc
            .diags
            .iter()
            .map(|d| Diagnostic {
                range: span_to_range(d.span),
                severity: Some(match d.severity {
                    Severity::Error => DiagnosticSeverity::ERROR,
                    Severity::Warning => DiagnosticSeverity::WARNING,
                    Severity::Info => DiagnosticSeverity::INFORMATION,
                    Severity::Hint => DiagnosticSeverity::HINT,
                }),
                code: d.code.map(|c| NumberOrString::String(c.to_string())),
                source: Some("fling".into()),
                message: d.message.clone(),
                ..Default::default()
            })
            .collect();
        self.client.publish_diagnostics(uri, diags, None).await;
    }

    async fn on_change(&self, uri: Url, text: String) {
        let resolver = self.resolver_for(&uri);
        let doc = Self::analyze_text(&text, &resolver);
        self.publish(uri.clone(), &doc).await;
        self.docs.insert(uri, doc);
    }

    /// Re-analyzes every open document (e.g. after a file they may import
    /// was saved).
    async fn reanalyze_all(&self) {
        let open: Vec<(Url, String)> = self
            .docs
            .iter()
            .map(|e| (e.key().clone(), e.value().text.clone()))
            .collect();
        for (uri, text) in open {
            self.on_change(uri, text).await;
        }
    }
}

use crate::imports::whole_file_span;

fn span_to_range(span: Span) -> Range {
    Range {
        start: Position {
            line: span.start.line,
            character: span.start.col,
        },
        end: Position {
            line: span.end.line,
            character: span.end.col,
        },
    }
}

fn pos_from_lsp(p: Position) -> Pos {
    Pos {
        line: p.line,
        col: p.character,
    }
}

fn span_contains(span: Span, pos: Pos) -> bool {
    (pos.line, pos.col) >= (span.start.line, span.start.col)
        && (pos.line, pos.col) <= (span.end.line, span.end.col)
}

#[tower_lsp::async_trait]
impl LanguageServer for Backend {
    async fn initialize(&self, params: InitializeParams) -> RpcResult<InitializeResult> {
        let mut roots: Vec<PathBuf> = Vec::new();
        if let Some(folders) = &params.workspace_folders {
            roots.extend(folders.iter().filter_map(|f| f.uri.to_file_path().ok()));
        }
        if roots.is_empty() {
            #[allow(deprecated)]
            if let Some(root) = params.root_uri.as_ref().and_then(|u| u.to_file_path().ok()) {
                roots.push(root);
            }
        }
        if let Ok(mut r) = self.roots.write() {
            *r = roots;
        }
        Ok(InitializeResult {
            capabilities: ServerCapabilities {
                text_document_sync: Some(TextDocumentSyncCapability::Options(
                    TextDocumentSyncOptions {
                        open_close: Some(true),
                        change: Some(TextDocumentSyncKind::FULL),
                        // needed so that `did_save` is sent at all
                        save: Some(TextDocumentSyncSaveOptions::Supported(true)),
                        ..Default::default()
                    },
                )),
                hover_provider: Some(HoverProviderCapability::Simple(true)),
                definition_provider: Some(OneOf::Left(true)),
                references_provider: Some(OneOf::Left(true)),
                completion_provider: Some(CompletionOptions {
                    trigger_characters: Some(vec![".".to_string(), "\"".to_string(), "@".to_string()]),
                    ..Default::default()
                }),
                document_symbol_provider: Some(OneOf::Left(true)),
                semantic_tokens_provider: Some(
                    SemanticTokensServerCapabilities::SemanticTokensOptions(
                        SemanticTokensOptions {
                            legend: semantic_tokens_legend(),
                            full: Some(SemanticTokensFullOptions::Bool(true)),
                            range: None,
                            work_done_progress_options: Default::default(),
                        },
                    ),
                ),
                ..Default::default()
            },
            server_info: Some(ServerInfo {
                name: "fling-lsp".into(),
                version: Some(env!("CARGO_PKG_VERSION").into()),
            }),
        })
    }

    async fn initialized(&self, _: InitializedParams) {
        self.client
            .log_message(MessageType::INFO, "fling-lsp initialized")
            .await;
    }

    async fn shutdown(&self) -> RpcResult<()> {
        Ok(())
    }

    async fn did_open(&self, params: DidOpenTextDocumentParams) {
        self.on_change(params.text_document.uri, params.text_document.text)
            .await;
    }

    async fn did_change(&self, params: DidChangeTextDocumentParams) {
        // FULL sync: the last change event contains the entire new text.
        if let Some(change) = params.content_changes.into_iter().last() {
            self.on_change(params.text_document.uri, change.text).await;
        }
    }

    async fn did_close(&self, params: DidCloseTextDocumentParams) {
        self.docs.remove(&params.text_document.uri);
        self.client
            .publish_diagnostics(params.text_document.uri, vec![], None)
            .await;
    }

    async fn did_change_watched_files(&self, _: DidChangeWatchedFilesParams) {
        // `.fling` files changed on disk (git checkout, other editor, ...):
        // imports of open documents may be stale.
        self.reanalyze_all().await;
    }

    async fn did_save(&self, _: DidSaveTextDocumentParams) {
        // An imported file may have changed on disk.
        self.reanalyze_all().await;
    }

    async fn hover(&self, params: HoverParams) -> RpcResult<Option<Hover>> {
        let uri = params.text_document_position_params.text_document.uri;
        let pos = pos_from_lsp(params.text_document_position_params.position);
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };

        // 1. Operator hovers (%, /, +, comparisons).
        for oh in &doc.analysis.op_hovers {
            if span_contains(oh.span, pos) {
                return Ok(Some(Hover {
                    contents: HoverContents::Markup(MarkupContent {
                        kind: MarkupKind::Markdown,
                        value: oh.text.clone(),
                    }),
                    range: Some(span_to_range(oh.span)),
                }));
            }
        }

        // 2. Identifier hovers (declarations and uses).
        let mut best: Option<(&crate::analysis::Use, u32)> = None;
        for u in &doc.analysis.uses {
            if span_contains(u.span, pos) {
                let width = u.span.end.col.saturating_sub(u.span.start.col)
                    + 1000 * u.span.end.line.saturating_sub(u.span.start.line);
                if best.map(|(_, w)| width < w).unwrap_or(true) {
                    best = Some((u, width));
                }
            }
        }
        if let Some((u, _)) = best {
            if let Some(sym_id) = u.symbol {
                let sym = &doc.analysis.symbols[sym_id];
                let value = symbol_hover(sym);
                return Ok(Some(Hover {
                    contents: HoverContents::Markup(MarkupContent {
                        kind: MarkupKind::Markdown,
                        value,
                    }),
                    range: Some(span_to_range(u.span)),
                }));
            }
        }

        Ok(None)
    }

    async fn goto_definition(
        &self,
        params: GotoDefinitionParams,
    ) -> RpcResult<Option<GotoDefinitionResponse>> {
        let uri = params.text_document_position_params.text_document.uri;
        let pos = pos_from_lsp(params.text_document_position_params.position);
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };
        for u in &doc.analysis.uses {
            if span_contains(u.span, pos) {
                if let Some(sym_id) = u.symbol {
                    let sym = &doc.analysis.symbols[sym_id];
                    if let Some(origin) = &sym.origin {
                        // Declared in another file.
                        if let Ok(target) = Url::from_file_path(&origin.path) {
                            return Ok(Some(GotoDefinitionResponse::Scalar(Location {
                                uri: target,
                                range: span_to_range(origin.span),
                            })));
                        }
                        return Ok(None);
                    }
                    if sym.imported || sym.decl_span == Span::default() {
                        // built-in global or std module name: no source location
                        return Ok(None);
                    }
                    let loc = Location {
                        uri: uri.clone(),
                        range: span_to_range(sym.decl_span),
                    };
                    return Ok(Some(GotoDefinitionResponse::Scalar(loc)));
                }
                return Ok(None);
            }
        }
        Ok(None)
    }

    async fn references(&self, params: ReferenceParams) -> RpcResult<Option<Vec<Location>>> {
        let uri = params.text_document_position.text_document.uri;
        let pos = pos_from_lsp(params.text_document_position.position);
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };
        let target = doc
            .analysis
            .uses
            .iter()
            .find(|u| span_contains(u.span, pos))
            .and_then(|u| u.symbol);
        let Some(target) = target else {
            return Ok(None);
        };
        let include_decl = params.context.include_declaration;
        let locs: Vec<Location> = doc
            .analysis
            .uses
            .iter()
            .filter(|u| u.symbol == Some(target) && (include_decl || !u.is_decl))
            .map(|u| Location {
                uri: uri.clone(),
                range: span_to_range(u.span),
            })
            .collect();
        Ok(Some(locs))
    }

    async fn completion(&self, params: CompletionParams) -> RpcResult<Option<CompletionResponse>> {
        let uri = params.text_document_position.text_document.uri;
        let pos = pos_from_lsp(params.text_document_position.position);
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };

        if in_import_string(&doc.text, pos) {
            let items = stdlib::MODULES
                .iter()
                .map(|m| CompletionItem {
                    label: m.name.to_string(),
                    kind: Some(CompletionItemKind::MODULE),
                    detail: Some("standard module".into()),
                    documentation: Some(Documentation::MarkupContent(MarkupContent {
                        kind: MarkupKind::Markdown,
                        value: m.doc.to_string(),
                    })),
                    ..Default::default()
                })
                .collect();
            return Ok(Some(CompletionResponse::Array(items)));
        }

        let dot_prefix = identifier_before_dot(&doc.text, pos);

        if let Some(name) = dot_prefix {
            let scope = analysis::scope_at(&doc.analysis.containers, pos, 0);
            let sym_id = doc
                .analysis
                .scopes
                .get(scope)
                .and_then(|_| resolve_in_chain(&doc.analysis, &name, scope));
            let exact = sym_id
                .map(|id| doc.analysis.symbols[id].members_exact)
                .unwrap_or(false);
            let mut items = Vec::new();
            if !exact {
                items.push(CompletionItem {
                    label: "length".into(),
                    kind: Some(CompletionItemKind::PROPERTY),
                    detail: Some("Array/String length".into()),
                    ..Default::default()
                });
            }
            if let Some(id) = sym_id {
                if let Some(keys) = &doc.analysis.symbols[id].object_keys {
                    for k in keys {
                        items.push(CompletionItem {
                            label: k.clone(),
                            kind: Some(CompletionItemKind::FIELD),
                            detail: Some(format!("property of '{name}'")),
                            ..Default::default()
                        });
                    }
                }
            }
            return Ok(Some(CompletionResponse::Array(items)));
        }

        let mut items = Vec::new();
        for kw in ["let", "const", "fn", "if", "else", "while", "for"] {
            items.push(CompletionItem {
                label: kw.into(),
                kind: Some(CompletionItemKind::KEYWORD),
                ..Default::default()
            });
        }

        let scope = analysis::scope_at(&doc.analysis.containers, pos, 0);
        let mut cur = Some(scope);
        let mut seen = std::collections::HashSet::new();
        while let Some(s) = cur {
            if let Some(scope_data) = doc.analysis.scopes.get(s) {
                for (name, &id) in &scope_data.symbols {
                    if !seen.insert(name.clone()) {
                        continue;
                    }
                    let sym = &doc.analysis.symbols[id];
                    let kind = match sym.kind {
                        SymbolKind::Function => CompletionItemKind::FUNCTION,
                        SymbolKind::Param => CompletionItemKind::VARIABLE,
                        SymbolKind::Const => CompletionItemKind::CONSTANT,
                        SymbolKind::Global => CompletionItemKind::CONSTANT,
                        SymbolKind::Let => CompletionItemKind::VARIABLE,
                    };
                    let detail = match &sym.imported_from {
                        Some(from) => format!("{} (from {from})", sym.kind.label()),
                        None => sym.kind.label().to_string(),
                    };
                    items.push(CompletionItem {
                        label: name.clone(),
                        kind: Some(kind),
                        detail: Some(detail),
                        documentation: sym.doc.clone().map(|d| {
                            Documentation::MarkupContent(MarkupContent {
                                kind: MarkupKind::Markdown,
                                value: d,
                            })
                        }),
                        ..Default::default()
                    });
                }
                cur = scope_data.parent;
            } else {
                break;
            }
        }

        Ok(Some(CompletionResponse::Array(items)))
    }

    async fn semantic_tokens_full(
        &self,
        params: SemanticTokensParams,
    ) -> RpcResult<Option<SemanticTokensResult>> {
        let uri = params.text_document.uri;
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };

        let lex = lexer::tokenize(&doc.text);

        // (span, token_type_index, modifier_bitset)
        let mut raw: Vec<(Span, u32, u32)> = Vec::new();

        use lexer::TokenKind::*;
        for t in &lex.tokens {
            let ty = match &t.kind {
                Let | Const | Fn | If | Else | While | For => Some(TT_KEYWORD),
                String(_) => Some(TT_STRING),
                Number(_) => Some(TT_NUMBER),
                Equals | EqEq | NotEq | Lt | Gt | Le | Ge | EqLt | EqGt | Plus | Minus | Star | Slash
                | Percent | Bang | AndAnd | OrOr | PlusEq | MinusEq | StarEq | SlashEq
                | PercentEq => Some(TT_OPERATOR),
                _ => None,
            };
            if let Some(ty) = ty {
                raw.push((t.span, ty, 0));
            }
        }
        for c in &lex.comments {
            raw.push((*c, TT_COMMENT, 0));
        }

        // Identifiers get their category from the semantic analysis
        // (function / parameter / variable / readonly-const / global).
        for u in &doc.analysis.uses {
            let Some(sym_id) = u.symbol else { continue };
            let sym = &doc.analysis.symbols[sym_id];
            let (ty, modifiers) = match sym.kind {
                SymbolKind::Function => (TT_FUNCTION, 0),
                SymbolKind::Param => (TT_PARAMETER, 0),
                SymbolKind::Const => (TT_VARIABLE, MOD_READONLY),
                SymbolKind::Let => (TT_VARIABLE, 0),
                SymbolKind::Global => {
                    if sym.name == "print" || sym.name == "import" {
                        (TT_FUNCTION, 0)
                    } else {
                        (TT_KEYWORD, 0) // true / false / null
                    }
                }
            };
            raw.push((u.span, ty, modifiers));
        }

        // Property names (object keys, `.member` access) get their own color.
        for span in &doc.analysis.property_spans {
            raw.push((*span, TT_PROPERTY, 0));
        }

        // Sort, then drop exact-duplicate spans (a span can legitimately be
        // pushed twice, e.g. by both the raw-token pass and the uses pass).
        raw.sort_by_key(|(s, _, _)| (s.start.line, s.start.col, s.end.line, s.end.col));
        raw.dedup_by_key(|(s, _, _)| *s);

        let mut data = Vec::with_capacity(raw.len());
        let mut prev_line = 0u32;
        let mut prev_start = 0u32;
        for (span, ty, modifiers) in raw {
            // Semantic tokens must be single-line per LSP spec; Fling spans
            // are always single-line in practice (strings/comments can't
            // legally cross lines here), but guard just in case.
            if span.end.line != span.start.line {
                continue;
            }
            let length = span.end.col.saturating_sub(span.start.col);
            if length == 0 {
                continue;
            }
            let delta_line = span.start.line - prev_line;
            let delta_start = if delta_line == 0 {
                span.start.col - prev_start
            } else {
                span.start.col
            };
            data.push(SemanticToken {
                delta_line,
                delta_start,
                length,
                token_type: ty,
                token_modifiers_bitset: modifiers,
            });
            prev_line = span.start.line;
            prev_start = span.start.col;
        }

        Ok(Some(SemanticTokensResult::Tokens(SemanticTokens {
            result_id: None,
            data,
        })))
    }

    async fn document_symbol(
        &self,
        params: DocumentSymbolParams,
    ) -> RpcResult<Option<DocumentSymbolResponse>> {
        let uri = params.text_document.uri;
        let Some(doc) = self.docs.get(&uri) else {
            return Ok(None);
        };
        #[allow(deprecated)]
        let symbols: Vec<SymbolInformation> = doc
            .analysis
            .symbols
            .iter()
            .filter(|s| !s.imported && !matches!(s.kind, SymbolKind::Global | SymbolKind::Param))
            .map(|s| SymbolInformation {
                name: s.name.clone(),
                kind: match s.kind {
                    SymbolKind::Function => SymbolKind_LSP::FUNCTION,
                    SymbolKind::Const => SymbolKind_LSP::CONSTANT,
                    _ => SymbolKind_LSP::VARIABLE,
                },
                tags: None,
                deprecated: None,
                location: Location {
                    uri: uri.clone(),
                    range: span_to_range(s.decl_span),
                },
                container_name: None,
            })
            .collect();
        Ok(Some(DocumentSymbolResponse::Flat(symbols)))
    }
}

fn symbol_hover(sym: &analysis::Symbol) -> String {
    let mut value = String::new();
    match sym.kind {
        SymbolKind::Function => {
            match &sym.params {
                Some(p) => value.push_str(&format!(
                    "```fling\nfn {}({}) {{ ... }}\n```\n\n",
                    sym.name,
                    p.join(", ")
                )),
                None if sym.imported => {
                    value.push_str(&format!("```fling\nfn {}(...)\n```\n\n", sym.name))
                }
                None => value.push_str(&format!("```fling\nfn {}() {{ ... }}\n```\n\n", sym.name)),
            }
            if !sym.imported {
                value.push_str(
                    "Fling has no `return` keyword: the function's result is the value \
                     of its **last statement**, or -- if that's `null` -- the value of a \
                     variable named `result` if one exists in its scope.",
                );
            }
        }
        SymbolKind::Global => {
            value.push_str(&format!("**`{}`** -- built-in global", sym.name));
            match sym.name.as_str() {
                "print" => value.push_str(
                    "\n\nVariadic; prints all arguments separated by a space, **without** a \
                     trailing newline (`println` from `import(\"@base\")` adds one). Strings are \
                     printed raw at top level and in quotes inside arrays/objects.",
                ),
                "import" => value.push_str(
                    "\n\n`import(\"file.fling\")` runs a file in the caller's scope, once per \
                     process, relative to the working directory. `import(\"@std\")` and the other \
                     `@...` names load the standard library (`@base`, `@std`, `@std_json`, \
                     `@std_color`, `@std_file`, `@std_ini`, `@std_plain`, `@std_arg`, `@std_toml`, \
                     `@std_yaml`, `@std_curl`, `@std_dll`).",
                ),
                "__name__" => value.push_str(
                    "\n\n`\"__main__\"` in the script being run, the import path inside an \
                     imported file.",
                ),
                _ => value.push_str(
                    "\n\nNot a keyword -- a predeclared constant in the global scope.",
                ),
            }
        }
        _ => {
            value.push_str(&format!("**`{}`**: {}", sym.name, sym.kind.label()));
            if sym.simple_type != SimpleType::Unknown {
                value.push_str(&format!("\n\n*(type: {})*", sym.simple_type.label()));
            }
            if let Some(keys) = &sym.object_keys {
                if !keys.is_empty() {
                    let label = if sym.members_exact { "Members" } else { "Known properties" };
                    value.push_str(&format!("\n\n{label}: `{}`", keys.join("`, `")));
                }
            }
        }
    }
    if let Some(from) = &sym.imported_from {
        value.push_str(&format!("\n\n*imported from `{from}`*"));
    }
    if let Some(doc) = &sym.doc {
        value.push_str(&format!("\n\n{doc}"));
    }
    value
}

// tower-lsp's SymbolKind clashes in name with our own analysis::SymbolKind;
// alias it locally for the document_symbol handler above.
#[allow(non_camel_case_types)]
type SymbolKind_LSP = tower_lsp::lsp_types::SymbolKind;

// ---- Semantic tokens legend ----------------------------------------------
//
// Indices here MUST match the order pushed into `token_types` below, since
// SemanticToken.token_type is just an index into that array.
const TT_KEYWORD: u32 = 0;
const TT_STRING: u32 = 1;
const TT_NUMBER: u32 = 2;
const TT_COMMENT: u32 = 3;
const TT_OPERATOR: u32 = 4;
const TT_FUNCTION: u32 = 5;
const TT_VARIABLE: u32 = 6;
const TT_PARAMETER: u32 = 7;
const TT_PROPERTY: u32 = 8;

const MOD_READONLY: u32 = 1; // bit 0

fn semantic_tokens_legend() -> SemanticTokensLegend {
    SemanticTokensLegend {
        token_types: vec![
            SemanticTokenType::KEYWORD,
            SemanticTokenType::STRING,
            SemanticTokenType::NUMBER,
            SemanticTokenType::COMMENT,
            SemanticTokenType::OPERATOR,
            SemanticTokenType::FUNCTION,
            SemanticTokenType::VARIABLE,
            SemanticTokenType::PARAMETER,
            SemanticTokenType::PROPERTY,
        ],
        token_modifiers: vec![SemanticTokenModifier::READONLY],
    }
}

fn resolve_in_chain(analysis: &Analysis, name: &str, scope: analysis::ScopeId) -> Option<analysis::SymbolId> {
    let mut cur = Some(scope);
    while let Some(s) = cur {
        if let Some(id) = analysis.scopes[s].symbols.get(name) {
            return Some(*id);
        }
        cur = analysis.scopes[s].parent;
    }
    None
}

/// Looks backward from `pos` on its line to see whether the cursor directly
/// follows `<identifier>.`, returning the identifier if so.
fn identifier_before_dot(text: &str, pos: Pos) -> Option<String> {
    let line = text.lines().nth(pos.line as usize)?;
    let chars: Vec<char> = line.chars().collect();
    let col = (pos.col as usize).min(chars.len());
    if col == 0 || chars[col - 1] != '.' {
        return None;
    }
    let mut i = col - 1;
    let mut ident = String::new();
    while i > 0 && chars[i - 1].is_ascii_alphanumeric() {
        i -= 1;
        ident.insert(0, chars[i]);
    }
    if ident.is_empty() {
        None
    } else {
        Some(ident)
    }
}

/// True if the cursor is inside the string literal of `import("...`.
fn in_import_string(text: &str, pos: Pos) -> bool {
    let Some(line) = text.lines().nth(pos.line as usize) else {
        return false;
    };
    let before: String = line.chars().take(pos.col as usize).collect();
    let Some(idx) = before.rfind("import(\"") else {
        return false;
    };
    let rest = &before[idx + "import(\"".len()..];
    !rest.contains('"')
}
