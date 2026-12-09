SDK      := $(shell xcrun --sdk macosx --show-sdk-path)
KFW      := $(SDK)/System/Library/Frameworks/Kernel.framework
CXX      := $(shell xcrun --find clang++)
CC       := $(shell xcrun --find clang)
RES      := $(shell $(CXX) -print-resource-dir)
OUT      := build/ArlDmic.kext
CTL      := build/arldmicctl

CXXFLAGS := -arch x86_64 -mmacosx-version-min=13.0 -std=gnu++17 -fno-rtti -fno-exceptions -fno-builtin \
            -fapple-kext -mkernel -nostdinc -nostdinc++ -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-inconsistent-missing-override \
            -isystem $(RES)/include -I../include -I$(KFW)/Headers -I$(KFW)/PrivateHeaders \
            -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT

LDFLAGS  := -arch x86_64 -mmacosx-version-min=13.0 -Xlinker -kext -nostdlib \
            -L$(SDK)/usr/lib -lkmodc++ -lkmod $(RES)/lib/darwin/libclang_rt.cc_kext.a

all: $(OUT) $(CTL)

$(OUT): ArlDmic.cpp ../include/ArlDmicShared.h Info.plist Makefile
	rm -rf $(OUT)
	mkdir -p $(OUT)/Contents/MacOS
	cp Info.plist $(OUT)/Contents/Info.plist
	$(CXX) $(CXXFLAGS) ArlDmic.cpp -o $(OUT)/Contents/MacOS/ArlDmic $(LDFLAGS)
	codesign -f -s - $(OUT)

$(CTL): ../tools/arldmicctl.c ../include/ArlDmicShared.h Makefile
	mkdir -p build
	$(CXX) -arch x86_64 -isysroot $(SDK) -O2 -Wall -Wextra -I../include -x c++ ../tools/arldmicctl.c -framework IOKit -framework CoreFoundation -o $(CTL)

clean:
	rm -rf build

.PHONY: all clean
