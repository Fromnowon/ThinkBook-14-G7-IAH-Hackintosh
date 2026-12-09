SDK    := $(shell xcrun --sdk macosx --show-sdk-path)
CC     := $(shell xcrun --find clang)
CFLAGS := -O2 -Wall -Wextra -arch x86_64 -mmacosx-version-min=13.0 -isysroot $(SDK) -fblocks -std=gnu11 -I../include -I.

all: build/arldmicd build/ArlDmic.driver

build/arldmicd: arldmicd.c protocol.h ../include/ArlDmicShared.h Makefile
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ arldmicd.c -framework IOKit -framework CoreFoundation -framework CoreAudio
	codesign -f -s - $@

build/ArlDmic.driver: driver/ArlDmicDriver.c driver/Info.plist protocol.h Makefile
	rm -rf $@
	mkdir -p $@/Contents/MacOS
	cp driver/Info.plist $@/Contents/Info.plist
	$(CC) $(CFLAGS) -bundle -o $@/Contents/MacOS/ArlDmicDriver driver/ArlDmicDriver.c -framework CoreAudio -framework CoreFoundation
	codesign -f -s - $@

clean:
	rm -rf build

.PHONY: all clean
