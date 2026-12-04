.PHONY: all system engineering host-test test smoke repro
SYSTEM_OUT ?= build/system
all: system
system:
	python3 tools/build.py --arch x86_64 --desktop-owned-shell-865 --installed-stylefs --clean-installed-stylefs --output $(SYSTEM_OUT)
engineering:
	python3 tools/build.py --arch all --output build/engineering
host-test:
	python3 tools/test.py --host
smoke:
	python3 tools/test.py --qemu
repro:
	python3 tools/test.py --repro
test:
	python3 tools/test.py --all
