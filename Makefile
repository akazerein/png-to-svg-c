CC      ?= cc
CFLAGS  = -O2 -Wall -Wno-unused-function -std=c99
LDFLAGS = -lm

POTRACE_SRC = lib/potrace/potracelib.c lib/potrace/curve.c \
              lib/potrace/decompose.c lib/potrace/trace.c
SRCS        = main.c $(POTRACE_SRC)
OBJS        = $(SRCS:.c=.o)
TARGET      = png2svg

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -DVERSION='"1.16"' -I. -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean
