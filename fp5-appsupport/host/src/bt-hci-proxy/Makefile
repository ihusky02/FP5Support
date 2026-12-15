CC := aarch64-linux-gnu-gcc
STRIP := aarch64-linux-gnu-strip
CFLAGS ?= -O2 -Wall -Wextra -std=c11
LDFLAGS ?= -static

all: fp5-bt-hci-proxy

fp5-bt-hci-proxy: fp5-bt-hci-proxy.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

clean:
	rm -f fp5-bt-hci-proxy
