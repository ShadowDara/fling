use crate::lexer::Span;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Severity {
    Error,
    Warning,
    Info,
    Hint,
}

#[derive(Debug, Clone)]
pub struct Diag {
    pub span: Span,
    pub severity: Severity,
    pub message: String,
    /// Short machine-readable code, e.g. "syntax", "undeclared",
    /// "call-member", ... (shown in the editor next to the message).
    pub code: Option<&'static str>,
}

impl Diag {
    pub fn error(span: Span, message: impl Into<String>) -> Self {
        Diag {
            span,
            severity: Severity::Error,
            message: message.into(),
            code: None,
        }
    }
    pub fn warning(span: Span, message: impl Into<String>) -> Self {
        Diag {
            span,
            severity: Severity::Warning,
            message: message.into(),
            code: None,
        }
    }
    pub fn info(span: Span, message: impl Into<String>) -> Self {
        Diag {
            span,
            severity: Severity::Info,
            message: message.into(),
            code: None,
        }
    }
    pub fn with_code(mut self, code: &'static str) -> Self {
        self.code = Some(code);
        self
    }
}
