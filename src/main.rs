mod bridge;

use std::process::ExitCode;

fn main() -> ExitCode {
    let files: Vec<String> = std::env::args().skip(1).collect();

    if files.len() == 1 && files[0] == "run" {
        match bridge::ffi::run_project() {
            Ok(()) => return ExitCode::SUCCESS,
            Err(err) => {
                eprintln!("{err}");
                return ExitCode::FAILURE;
            }
        }
    }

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
