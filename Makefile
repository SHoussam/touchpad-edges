CC       := gcc
PKG_DEPS := libpulse libsystemd
CFLAGS   := -std=gnu11 -O2 -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion
CFLAGS   += $(shell pkg-config --cflags $(PKG_DEPS)) -I. -Isrc
LDFLAGS  := $(shell pkg-config --libs $(PKG_DEPS)) -pthread

TARGET       := touchpad-edges
INSTALL_BIN  := $(HOME)/.local/bin/$(TARGET)
INSTALL_UNIT := $(HOME)/.config/systemd/user/$(TARGET).service

SRCS := src/main.c src/evdev_uinput.c src/gesture.c src/audio.c src/brightness.c src/osd.c
OBJS := $(SRCS:.c=.o)

.PHONY: all install analyze test clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -s -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.c config.h
	$(CC) $(CFLAGS) -c -o $@ $<

install: $(TARGET)
	install -Dm755 $(TARGET) $(INSTALL_BIN)
	install -Dm644 systemd/$(TARGET).service $(INSTALL_UNIT)
	systemctl --user daemon-reload

analyze:
	$(CC) $(CFLAGS) -fanalyzer -fsyntax-only $(SRCS)

test: tests/test_gesture.c src/gesture.c src/gesture.h config.h
	$(CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
		-fsanitize=address,undefined -I. -Isrc -o tests/test_gesture tests/test_gesture.c src/gesture.c
	./tests/test_gesture

clean:
	rm -f $(OBJS) $(TARGET) tests/test_gesture
