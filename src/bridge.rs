#[cxx::bridge]
pub mod ffi {
    unsafe extern "C++" {
        include!("rustffi/ffi.hpp");

        // Wirft die C++-Seite (SyntaxError, RuntimeError, Datei fehlt),
        // kommt das hier als Err(cxx::Exception) an.
        pub fn run_file(filename: &str) -> Result<()>;

        pub fn run_project() -> Result<()>;
    }

    unsafe extern "C++" {
        include!("rustffi/ffi.hpp");

        pub fn runREPL();
    }
}
