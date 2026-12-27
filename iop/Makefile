IOP_BIN = usbinput.irx
IOP_OBJS = usbinput.o imports.o
IOP_WARNFLAGS = -Wall -Werror
all: $(IOP_BIN)
clean:
	rm -f $(IOP_BIN) $(IOP_OBJS) build-imports.c
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.iopglobal
