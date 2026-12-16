# PC build from the register-cached code (GEN=genr) or the plain one (GEN=gen), both optimised like the phone
GEN?=genr
VID=$(if $(filter genr,$(GEN)),vid)
B=build/$(GEN)_o
CF=-O2 -w -fno-strict-aliasing -ffp-contract=off -DRETCHECK -fPIE
O=$(patsubst $(GEN)/%.c,$(B)/%.o,$(wildcard $(GEN)/*.c)) $(patsubst %,build/x/%.o,core win32 d3d pc touch snd $(VID))
build/xb_$(GEN): $(O)
	clang++ -o $@ $^ -Lbuild/dxvk/src/d3d9 -ldxvk_d3d9 -lSDL2 -Wl,-rpath,$(CURDIR)/build/dxvk/src/d3d9 -lm -lpthread -pie
$(B)/%.o: $(GEN)/%.c rt/cpu.h
	@mkdir -p $(B); clang $(CF) -c $< -o $@
