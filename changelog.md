# CHANGELOG

## next

- added std, written in Fling (`@std`)
- added json parser (`@std_json`)
- added color module (`@std_color`)
- added base module (`@base`) with `println`, version and build date
- added `import` for files and std parts, C++ API for own std parts
- added compound assignment (`+=`, `-=`, `*=`, `/=`, `%=`)
- added string escapes and `_` in identifiers
- added recursion limit and errors for calling non-functions
- changed `%` to work on floats (`fmod`)

### fixes
- module with big numbers fixed
- string literals are no longer parsed as operators
- REPL stops on end of input

### known issues
- source does not compile (`stdcpp.cpp`)
- `;` inside `if`/`while` blocks crashes
- `Math.trunc`/`floor`/`ceil`/`round` and number output of the std are wrong
- std can only be loaded in one VM per process

## 0.2.0

- first release version
