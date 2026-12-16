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
    content = """#pragma once

// Generated file - do not edit manually.

#define FLING_STD flingstd
#define FLING_STD_JSON flingstdjson
#define FLING_LICENSE_TEXT flinglicensetext

"""
    content += format_string("flingstd", "flingstd/std.fling")
    content += format_string("flingstdjson", "flingstd/json.fling")
    content += format_string("flinglicensetext", "license.txt")
    content += format_string("___intern_runner", "flingstd/___intern_runner.fling")
    content += format_string("flingstdtoml", "flingstd/toml.fling")
    content += format_string("flingstdyaml", "flingstd/yaml.fling")

    if OUTPUT.exists() and OUTPUT.read_text(encoding="utf-8") == content:
        return

    OUTPUT.write_text(content, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
