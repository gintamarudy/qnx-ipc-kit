# Build the qnx-ipc-kit demo for QNX OS 8.0 (x86_64 target) with the SDP's qcc.
#   source ~/qnx800/qnxsdp-env.sh && make -C ipc
# SPDX-License-Identifier: MIT

QCC ?= qcc
TARGET ?= gcc_ntox86_64
CFLAGS ?= -O2 -Wall -Wextra -std=gnu11
OUT := build/x86_64

all: $(OUT)/ipc-server $(OUT)/ipc-client

$(OUT):
	mkdir -p $@

$(OUT)/ipc-server: server.c | $(OUT)
	$(QCC) -V$(TARGET) $(CFLAGS) -o $@ $<

$(OUT)/ipc-client: client.c | $(OUT)
	$(QCC) -V$(TARGET) $(CFLAGS) -o $@ $<

clean:
	rm -rf build

.PHONY: all clean
