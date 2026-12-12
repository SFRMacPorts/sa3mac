CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -fPIC -DPORTABLE -DPLATFORM_SDL -I../../include
LDFLAGS ?= -dynamiclib

TARGET := libexample_mod.dylib

.PHONY: all clean

all: $(TARGET)

$(TARGET): example_mod.c ../../include/platform/shared/mod_api.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ example_mod.c

clean:
	rm -f $(TARGET)
