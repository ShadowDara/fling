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
let count = 3;
if count > 2 {
    print("big")
} else {
    print("small")
}
while count > 0 {
    count -= 1
}

for (const item : ["a", "b", "c"]) {
    print(item)
}
```
`for (...)` iterates over arrays. The loop variable can be declared with
`const` or without it. No `else if`, `break` or `continue`.

## Functions
The last expression is the return value. Closures and recursion (depth 1000) work.

## Modules
`import("@std")`, `@std_json`, `@std_color`, `@base`, `@std_file`, `@std_ini`, `@std_plain`, `@std_arg`, or a file path.
`print` adds no newline (several arguments are separated by a space); use `println` from `@base` for a trailing newline.

## Embedding
C++, C, Rust (cxx) and WebAssembly.
