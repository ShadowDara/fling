# Makefile for Fling

all: drun std

cpp/std/std.hpp: slicer.py flingstd/std.fling flingstd/json.fling flingstd/jsonc.fling flingstd/csv.fling flingstd/env.fling flingstd/url.fling flingstd/semver.fling flingstd/test.fling flingstd/log.fling flingstd/set.fling flingstd/stack.fling flingstd/queue.fling flingstd/json_stringify.fling flingstd/result.fling flingstd/template.fling flingstd/vdf.fling flingstd/xml.fling flingstd/regex.fling flingstd/format.fling flingstd/args.fling flingstd/___intern_runner.fling license.txt
	python3 slicer.py

std: cpp/std/std.hpp

dbuild: std
	echo Building Debug
	cmake -S . -B dbuild -DCMAKE_BUILD_TYPE=Debug
	cmake --build dbuild

drun:
	$(MAKE) dbuild
	./dbuild/fling-lang

build: std
	echo Building Release
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build

run:
	$(MAKE) build
	./build/fling-lang

runp: std dbuild
	./dbuild/fling-lang ./example_proj/main.fling

runplain: std dbuild
	./dbuild/fling-lang ./examples/plain_example.fling

runarg: dbuild
	./dbuild/fling-lang ./examples/arg_example.fling alpha beta

mrun:
	cmake -S . -B dbuild -DCMAKE_BUILD_TYPE=Debug
	cmake --build dbuild --target macro-tets
	./dbuild/macro-tets

install: build
	cp ./build/fling-lang /bin/fling
