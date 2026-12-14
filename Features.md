# Fling Features

## Comments
Everything after `//` or `#` up to the end of the line.

## Values
null, booleans, numbers (32-bit float, no decimal literals), strings (with `\" \\ \n \r \t`), arrays, objects, functions.

## Variables
```fling
let count = 1;
const name = "fling";
count += 2
```

## Control flow
```fling
if count > 2 {
    print("big")
} else {
    print("small")
}
while count > 0 {
    count -= 1
}
```
No `else if`, `for`, `break` or `continue`. Do not use `;` after expressions inside these blocks (bug K2).

## Functions
The last expression is the return value. Closures and recursion (depth 1000) work.

## Modules
`import("@std")`, `@std_json`, `@std_color`, `@base`, or a file path.
`print` adds no newline; use `println` from `@base`.

## Embedding
C++, C, Rust (cxx) and WebAssembly.
