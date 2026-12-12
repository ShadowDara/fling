
import json


def main():
    with open("flingstd/std.fling", "r", newline="") as f:
        text = f.read()

    chunks = [text[i:i+100] for i in range(0, len(text), 100)]

    with open("cpp/std.hpp", "w") as c:
        c.write("#pragma once\n")
        c.write("constexpr char flingstd[] =\n")

        for chunk in chunks:
            c.write(json.dumps(chunk) + "\n")

        c.write(";\n")


if __name__ == "__main__":
    main()
