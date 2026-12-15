# CHANGELOG

## next

- added std, written in Fling (`@std`)
- added json parser (`@std_json`)
- added color module (`@std_color`)
- added base module (`@base`) with `println`, version and build date
- added separate file module (`@std_file`) with read, readLines, write, append, exists and remove
- added native INI module (`@std_ini`) with parse, load, get, set, sections, keys and remove
- added native Plain config module (`@std_plain`) with parse, toJson, get, set and remove; file access stays in `@std_file`
- added native argument module (`@std_arg`) with `Arg.argc` and `Arg.argv`
- added `import` for files and std parts, C++ API for own std parts
- added compound assignment (`+=`, `-=`, `*=`, `/=`, `%=`)
- added string escapes and `_` in identifiers
- added recursion limit and errors for calling non-functions
- changed `%` to work on floats (`fmod`)

### fixes
- regenerated `cpp/std/std.hpp` (build was broken by an empty `___intern_runner`)
- `;` inside `if`/`while`/function blocks no longer crashes
- `print` writes top-level strings raw and separates arguments with a space (`println` printed `"\n"` literally)
- `Math.trunc`/`floor`/`ceil`/`round` and number output of the std fixed via native `native_trunc`
- module with big numbers fixed
- string literals are no longer parsed as operators
- REPL stops on end of input

### known issues
- std can only be loaded in one VM per process

## 0.2.0

- first release version
