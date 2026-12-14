import json
from pathlib import Path


OUTPUT = Path("cpp/std/std.hpp")


def format_file(filename: str, chunk_size: int = 100) -> list[str]:
    text = Path(filename).read_text(encoding="utf-8")

    return [
        text[i:i + chunk_size]
        for i in range(0, len(text), chunk_size)
    ]


def format_string(name: str, filename: str) -> str:
    chunks = format_file(filename)

    result = f"\ninline constexpr char {name}[] =\n"
    result += "\n".join(json.dumps(chunk) for chunk in chunks)
    result += ";\n"

    return result


def main():
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)

    with OUTPUT.open("w", encoding="utf-8", newline="\n") as file:
        file.write("""#pragma once

// Generated file - do not edit manually.

#define FLING_STD flingstd
#define FLING_STD_JSON flingstdjson
#define FLING_LICENSE_TEXT flinglicensetext

""")

        file.write(format_string("flingstd", "flingstd/std.fling"))
        file.write(format_string("flingstdjson", "flingstd/json.fling"))
        file.write(format_string("flinglicensetext", "license.txt"))
        file.write(format_string("___intern_runner", "flingstd/___intern_runner.fling"))


if __name__ == "__main__":
    main()
