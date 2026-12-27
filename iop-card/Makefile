IOP_BIN = cardinfo.irx
IOP_OBJS = cardinfo.o imports.o
IOP_WARNFLAGS = -Wall -Werror
all: $(IOP_BIN)
clean:
	rm -f $(IOP_BIN) $(IOP_OBJS) build-imports.c
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.iopglobal
