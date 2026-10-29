# A module built out of this tree, in a folder (a repository) of its own (the review 2026-11-11,
# 4.3). From that folder:
#   make -f /path/to/elz_1/sdk/module.mk              check: the checks any module must pass (gcc)
#   make -f /path/to/elz_1/sdk/module.mk mod          build/NAME.MOD for the unit (the C6x GCC)
# NAME is the folder's name unless given; SRC its .c and .cpp files unless given; FLAGS for both
# builds (-I and -D for vendored code). The unit's build is the tree's own: the same flags, three
# links at the same bases, tools/mkmod.py to pack and check it. SPDX-License-Identifier: MIT
ELZ   := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
NAME  ?= $(notdir $(CURDIR))
SRC   ?= $(wildcard *.c *.cpp)
FLAGS ?=
OPT   ?= -O2
OUT   ?= build
GCC6X ?= $(ELZ)/third_party/tic6x/bin/tic6x-elf-gcc
BASES := 0x10000000 0x2A350000 0x3C470000
CFLAGS6X := -march=c674x -ffast-math -msdata=none -fno-exceptions -fno-rtti -I$(ELZ)/sdk -isystem $(ELZ)/sdk/gcc
SDK   := $(ELZ)/sdk/module.h $(ELZ)/sdk/modtime.h

.PHONY: check mod
check: $(OUT)/modcheck
	$(OUT)/modcheck

# The host: the module, renamed NAME_desc, linked with tests/host/modcheck.c and run
$(OUT)/modcheck: $(SRC) $(SDK) $(ELZ)/tests/host/modcheck.c
	@mkdir -p $(OUT)/host
	@printf 'extern const struct mod_desc %s_desc;\nstatic const struct mod_desc *const mods[] = { &%s_desc };\n#define NMODS 1\n' \
	    $(NAME) $(NAME) > $(OUT)/host/deskrack_mods.h
	@for f in $(SRC); do case $$f in *.c) c="gcc -std=gnu11";; *) c="g++ -std=gnu++17 -fno-exceptions -fno-rtti";; esac; \
	    $$c -O2 -w -I$(ELZ)/sdk $(FLAGS) -DDESKRACK -Dmodule_desc=$(NAME)_desc -c $$f -o $(OUT)/host/$$(echo $$f | tr / _).o || exit 1; done
	gcc -O2 -Wall -I$(ELZ)/sdk -I$(OUT)/host -c $(ELZ)/tests/host/modcheck.c -o $(OUT)/host/modcheck.o
	g++ -o $@ $(OUT)/host/*.o -lm

# The unit: as the tree's Makefile builds work/modules/NAME.MOD
mod: $(OUT)/$(NAME).MOD
$(OUT)/$(NAME).MOD: $(SRC) $(SDK) $(ELZ)/sdk/module.ld $(ELZ)/sdk/module_gcc.c $(ELZ)/tools/mkmod.py
	@test -x $(GCC6X) || { echo "no C6x GCC at $(GCC6X): build it with $(ELZ)/tools/build-gcc-tic6x.sh, or set GCC6X"; exit 1; }
	@mkdir -p $(OUT)/unit
	@for f in $(SRC); do case $$f in *.c) s="-std=gnu11";; *) s="-std=gnu++17";; esac; \
	    $(GCC6X) $(CFLAGS6X) $(OPT) $$s $(FLAGS) -c $$f -o $(OUT)/unit/a_$$(echo $$f | tr / _).o || exit 1; done
	@$(GCC6X) $(CFLAGS6X) $(OPT) -std=gnu11 $(FLAGS) -c $(ELZ)/sdk/module_gcc.c -o $(OUT)/unit/z_module_gcc.o
	@# (a_, z_: linked in the tree's order, so the same sources give the same .MOD byte for byte)
	@for b in $(BASES); do $(GCC6X) -march=c674x -nostartfiles -static -Wl,--no-warn-rwx-segments \
	    -Wl,-T,$(ELZ)/sdk/module.ld -Wl,--defsym=MOD_BASE=$$b $(OUT)/unit/*.o -lm -lgcc -o $(OUT)/unit/$$b.out || exit 1; done
	python3 -I $(ELZ)/tools/mkmod.py $(BASES:%=$(OUT)/unit/%.out) $@
