# XO=
CF=-O1 -w -fno-strict-aliasing -ffp-contract=off -DRETCHECK -g0
G=$(patsubst gen/%.c,build/x/%.o,$(wildcard gen/g*.c)) build/x/table.o build/x/core.o build/x/win32.o build/x/d3d.o build/x/pc.o build/x/touch.o build/x/snd.o build/x/vid.o build/x/conv.o build/x/theora.o $(patsubst gen/%.c,build/x/%.o,$(wildcard gen/f[xe]_*.c))
GA=$(patsubst build/x/%,build/a/%,$(G))
build/xb: $(G)
	clang++ -o $@ $^ -Lbuild/dxvk/src/d3d9 -ldxvk_d3d9 -lSDL2 -Wl,-rpath,$(CURDIR)/build/dxvk/src/d3d9 -lm -lpthread -fPIE -pie
build/xb.arm: $(GA)
	aarch64-linux-gnu-gcc -pie -o $@ $^ -lm -lpthread
build/x/g%.o: build/t/g%.o
	@mkdir -p build/x; cp $< $@
build/x/table.o: build/t/table.o
	@cp $< $@
build/x/%.o: rt/%.c rt/cpu.h rt/rt.h
	@mkdir -p build/x; clang $(CF) -fPIE -c $< -o $@
build/a/%.o: rt/%.c rt/cpu.h rt/rt.h
	clang --target=aarch64-linux-gnu $(CF) -fPIE -c $< -o $@
build/x/d3d.o: rt/d3d.cpp rt/d3d_gen.inc rt/d3d_gen2.inc rt/cpu.h rt/rt.h
	clang++ -std=c++17 -O1 -w -fno-strict-aliasing -fPIE -Ithird/dxvk-native/include/native/windows -Ithird/dxvk-native/include/native/directx -c $< -o $@
build/x/pc.o: rt/pc.cpp rt/rt.h
	clang++ -std=c++17 -O1 -w -fPIE -c $< -o $@
build/x/f%.o: gen/f%.c rt/cpu.h
	clang $(CF) -fPIE -c $< -o $@
