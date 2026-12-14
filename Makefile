# Makefile for Fling

all: drun

dbuild:
	echo Building Debug
	cmake -S . -B dbuild -DCMAKE_BUILD_TYPE=Debug
	cmake --build dbuild

drun:
	$(MAKE) dbuild
	./dbuild/fling-lang

build:
	echo Building Release
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build

run:
	$(MAKE) build
	./build/fling-lang

runp:
	./dbuild/fling-lang ./example_proj/main.fling
