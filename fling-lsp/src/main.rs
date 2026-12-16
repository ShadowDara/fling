use tower_lsp::{LspService, Server};

use fling_lsp::server::Backend;

/// Stack size of the runtime threads. Parsing and analysis are recursive;
/// a generous stack makes pathological (deeply nested) input harmless.
const STACK_SIZE: usize = 256 * 1024 * 1024;

fn main() {
    let runtime = tokio::runtime::Builder::new_multi_thread()
        .enable_all()
        .thread_stack_size(STACK_SIZE)
        .build()
        .expect("failed to start the tokio runtime");
    runtime.block_on(run());
}

async fn run() {
    let stdin = tokio::io::stdin();
    let stdout = tokio::io::stdout();

    let (service, socket) = LspService::new(Backend::new);
    Server::new(stdin, stdout, socket).serve(service).await;
}
