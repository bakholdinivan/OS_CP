CC = gcc
CFLAGS = -Wall -pthread

all: server client

server: server.c protocol.h
	$(CC) $(CFLAGS) server.c -o server

client: client.c protocol.h
	$(CC) $(CFLAGS) client.c -o client

clean:
	rm -f server client /tmp/chat_*

.PHONY: all clean