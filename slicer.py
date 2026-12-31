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
#define FLING_STD_JSONC flingstdjsonc
#define FLING_STD_CSV flingstdcsv
#define FLING_STD_ENV flingstdenv
#define FLING_STD_URL flingstdurl
#define FLING_STD_SEMVER flingstdsemver
#define FLING_STD_TEST flingstdtest
#define FLING_STD_LOG flingstdlog
#define FLING_STD_SET flingstdset
#define FLING_STD_STACK flingstdstack
#define FLING_STD_QUEUE flingstdqueue
#define FLING_STD_JSON_STRINGIFY flingstdjsonstringify
#define FLING_STD_RESULT flingstdresult
#define FLING_STD_TEMPLATE flingstdtemplate
#define FLING_STD_VDF flingstdvdf
#define FLING_STD_XML flingstdxml
#define FLING_STD_REGEX flingstdregex
#define FLING_STD_FORMAT flingstdformat
#define FLING_STD_ARGS flingstdargs
#define FLING_LICENSE_TEXT flinglicensetext

"""
    content += format_string("flingstd", "flingstd/std.fling")
    content += format_string("flingstdjson", "flingstd/json.fling")
    content += format_string("flingstdjsonc", "flingstd/jsonc.fling")
    content += format_string("flingstdcsv", "flingstd/csv.fling")
    content += format_string("flingstdenv", "flingstd/env.fling")
    content += format_string("flingstdurl", "flingstd/url.fling")
    content += format_string("flingstdsemver", "flingstd/semver.fling")
    content += format_string("flingstdtest", "flingstd/test.fling")
    content += format_string("flingstdlog", "flingstd/log.fling")
    content += format_string("flingstdset", "flingstd/set.fling")
    content += format_string("flingstdstack", "flingstd/stack.fling")
    content += format_string("flingstdqueue", "flingstd/queue.fling")
    content += format_string("flingstdjsonstringify", "flingstd/json_stringify.fling")
    content += format_string("flingstdresult", "flingstd/result.fling")
    content += format_string("flingstdtemplate", "flingstd/template.fling")
    content += format_string("flingstdvdf", "flingstd/vdf.fling")
    content += format_string("flingstdxml", "flingstd/xml.fling")
    content += format_string("flingstdregex", "flingstd/regex.fling")
    content += format_string("flingstdformat", "flingstd/format.fling")
    content += format_string("flingstdargs", "flingstd/args.fling")
    content += format_string("flinglicensetext", "license.txt")
    content += format_string("___intern_runner", "flingstd/___intern_runner.fling")
    content += format_string("flingstdtoml", "flingstd/toml.fling")
    content += format_string("flingstdyaml", "flingstd/yaml.fling")
    content += format_string("flingstdgitignore", "flingstd/gitignore.fling")
    content += format_string("flingstdtsv", "flingstd/tsv.fling")

    if OUTPUT.exists() and OUTPUT.read_text(encoding="utf-8") == content:
        return

    OUTPUT.write_text(content, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
