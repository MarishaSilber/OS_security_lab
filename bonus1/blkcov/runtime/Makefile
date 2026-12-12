CC = clang
CFLAGS = -O2 -g -Wall -Wextra

all: blkcov_rt.o libblkcov_rt.so

blkcov_rt.o: blkcov_rt.c
	$(CC) $(CFLAGS) -fPIC -c $< -o $@

libblkcov_rt.so: blkcov_rt.c
	$(CC) $(CFLAGS) -fPIC -shared $< -o $@

clean:
	rm -f blkcov_rt.o libblkcov_rt.so

.PHONY: all clean
