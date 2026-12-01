mod bridge;

use std::process::ExitCode;

fn main() -> ExitCode {
    let files: Vec<String> = std::env::args().skip(1).collect();

    // Ohne Argumente: REPL (endet bei EOF)
    if files.is_empty() {
        bridge::ffi::runREPL();
        return ExitCode::SUCCESS;
    }

    let mut ok = true;
    for file in &files {
        if let Err(err) = bridge::ffi::run_file(file) {
            eprintln!("{file}: {err}");
            ok = false;
        }
    }

    if ok { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}
