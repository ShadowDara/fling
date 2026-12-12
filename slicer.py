
import json


def format(name: str):
    with open(name, "r", newline="") as f:
        text = f.read()

    chunks = [text[i:i+100] for i in range(0, len(text), 100)]

    return chunks


def main():
    chunks = format("flingstd/std.fling")
    chunks2 = format("flingstd/json.fling")

    with open("cpp/std.hpp", "w") as c:
        c.write("""#pragma once
        
#define FLING_STD flingstd

#define FLING_STD_JSON flingstdjson
""")
        c.write("\nconstexpr char flingstd[] =\n")

        for chunk in chunks:
            c.write(json.dumps(chunk) + "\n")

        c.write(";\n")

        c.write("\nconstexpr char flingstdjson[] =\n")
        
        for chunk in chunks2:
            c.write(json.dumps(chunk) + "\n")
        
        c.write(";\n")


if __name__ == "__main__":
    main()
