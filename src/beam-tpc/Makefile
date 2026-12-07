# Build against the active ROOT/Artemis environment (e.g. nix develop).
.PHONY: all configure clean
all: configure
	+cmake --build build
configure:
	cmake -S . -B build
clean:
	cmake --build build --target clean
