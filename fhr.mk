U=/usr/local/lib/python3.13/dist-packages/unicorn
F=-O1 -w -fno-strict-aliasing -ffp-contract=off -fPIE -DFHOOK -I$(U)/include
O=$(patsubst genr/%.c,build/hr/%.o,$(wildcard genr/*.c)) build/hr/core.o build/hr/win32.o build/hr/snd.o build/hr/fh.o build/hr/touch.o build/hr/d3d.o build/hr/pc.o
build/xbhr: $(O)
	clang++ -o $@ $^ -Lbuild/dxvk/src/d3d9 -ldxvk_d3d9 -lSDL2 $(U)/lib/libunicorn.so.2 -Wl,-rpath,$(CURDIR)/build/dxvk/src/d3d9:$(U)/lib -lm -lpthread -fPIE -pie
build/hr/%.o: genr/%.c rt/cpu.h
	@mkdir -p build/hrr; clang $(F) -c $< -o $@
build/hr/%.o: rt/%.c rt/cpu.h rt/rt.h
	clang $(F) -c $< -o $@
build/hr/%.o: rt/%.cpp rt/cpu.h rt/rt.h
	clang++ -std=c++17 $(F) -Ithird/dxvk-native/include/native/windows -Ithird/dxvk-native/include/native/directx -c $< -o $@
