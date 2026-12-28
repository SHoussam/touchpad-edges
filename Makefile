CC       := gcc
PKG_DEPS := libpulse libsystemd
CFLAGS   := -std=gnu11 -O2 -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion
CFLAGS   += $(shell pkg-config --cflags $(PKG_DEPS)) -I. -Isrc
LDFLAGS  := $(shell pkg-config --libs $(PKG_DEPS)) -pthread

TARGET       := touchpad-edges
INSTALL_BIN  := $(HOME)/.local/bin/$(TARGET)
INSTALL_UNIT := $(HOME)/.config/systemd/user/$(TARGET).service
INSTALL_CFG  := $(HOME)/.config/$(TARGET)/config.conf

SRCS := src/main.c src/runtime_config.c src/evdev_uinput.c src/gesture.c src/audio.c src/brightness.c src/media.c src/osd.c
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
	@if [ ! -f "$(INSTALL_CFG)" ]; then \
		install -Dm644 config/config.conf "$(INSTALL_CFG)"; \
		echo "Installed default config to $(INSTALL_CFG)"; \
	else \
		echo "Keeping existing config at $(INSTALL_CFG)"; \
	fi
	systemctl --user daemon-reload

analyze:
	$(CC) $(CFLAGS) -fanalyzer -fsyntax-only $(SRCS)

test: tests/test_gesture.c tests/test_media.c src/gesture.c src/gesture.h src/runtime_config.c src/runtime_config.h src/media.c src/media.h src/brightness.c src/brightness.h config.h
	$(CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
		-fsanitize=address,undefined -I. -Isrc -o tests/test_gesture \
		tests/test_gesture.c src/gesture.c src/runtime_config.c
	./tests/test_gesture
	$(CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
		-fsanitize=address,undefined $(shell pkg-config --cflags libsystemd) -I. -Isrc -o tests/test_media \
		tests/test_media.c src/media.c src/brightness.c $(shell pkg-config --libs libsystemd)
	./tests/test_media

clean:
	rm -f $(OBJS) $(TARGET) tests/test_gesture tests/test_media
