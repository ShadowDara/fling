//! Resolution of `import("file.fling")` for the language server.
//!
//! The interpreter resolves import paths relative to its *working
//! directory*. The server doesn't know that, so it tries the workspace
//! folders first (the usual place to run `fling` from) and then the
//! directory of the importing document. Files that are currently open in
//! the editor are read from the editor buffer, everything else from disk.

use std::cell::RefCell;
use std::path::{Path, PathBuf};

use crate::analysis::{self, ImportResolution, ImportResolver};
use crate::lexer::{self, Pos, Span};
use crate::parser;

const MAX_DEPTH: usize = 8;

pub struct FsResolver {
    pub roots: Vec<PathBuf>,
    pub doc_dir: Option<PathBuf>,
    /// Snapshot of the open editor buffers: (canonical path, text).
    pub open_docs: Vec<(PathBuf, String)>,
    stack: RefCell<Vec<PathBuf>>,
}

impl FsResolver {
    pub fn new(roots: Vec<PathBuf>, doc_path: Option<&Path>, open_docs: Vec<(PathBuf, String)>) -> Self {
        let mut stack = Vec::new();
        if let Some(p) = doc_path {
            stack.push(canon(p));
        }
        FsResolver {
            roots,
            doc_dir: doc_path.and_then(|p| p.parent().map(|d| d.to_path_buf())),
            open_docs,
            stack: RefCell::new(stack),
        }
    }

    fn find(&self, rel: &str) -> Option<PathBuf> {
        let p = Path::new(rel);
        if p.is_absolute() {
            return p.is_file().then(|| p.to_path_buf());
        }
        let mut dirs: Vec<&Path> = self.roots.iter().map(|r| r.as_path()).collect();
        if let Some(d) = &self.doc_dir {
            dirs.push(d.as_path());
        }
        dirs.into_iter().map(|d| d.join(rel)).find(|c| c.is_file())
    }

    fn read(&self, path: &Path) -> Option<String> {
        if let Some((_, text)) = self.open_docs.iter().find(|(p, _)| p == path) {
            return Some(text.clone());
        }
        std::fs::read_to_string(path).ok()
    }
}

fn canon(p: &Path) -> PathBuf {
    std::fs::canonicalize(p).unwrap_or_else(|_| p.to_path_buf())
}

impl ImportResolver for FsResolver {
    fn resolve_file(&self, path: &str) -> ImportResolution {
        let Some(found) = self.find(path) else {
            return ImportResolution::Unresolved;
        };
        let canonical = canon(&found);
        {
            let stack = self.stack.borrow();
            if stack.contains(&canonical) || stack.len() >= MAX_DEPTH {
                // Import cycle (or absurd depth): the interpreter would
                // skip an already loaded file as well.
                return ImportResolution::Names(Vec::new());
            }
        }
        let Some(text) = self.read(&canonical) else {
            return ImportResolution::Unresolved;
        };

        self.stack.borrow_mut().push(canonical.clone());
        let lex = lexer::tokenize(&text);
        let (program, _) = parser::parse(&lex.tokens);
        let analysis = analysis::analyze_with(&program, whole_file_span(&text), self);
        self.stack.borrow_mut().pop();

        let names = analysis::exports_of(&analysis, &canonical.to_string_lossy(), path);
        ImportResolution::Names(names)
    }
}

pub fn whole_file_span(text: &str) -> Span {
    let mut line = 0u32;
    let mut col = 0u32;
    for c in text.chars() {
        if c == '\n' {
            line += 1;
            col = 0;
        } else {
            col += 1;
        }
    }
    Span::new(Pos { line: 0, col: 0 }, Pos { line, col })
}
