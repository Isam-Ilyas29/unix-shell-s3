CFLAGS = -Wall -Wextra -pthread -g
SRCS = src/*.c

all:
	mkdir -p build
	gcc $(CFLAGS) $(SRCS) -o build/s3
	./build/s3

tsan:
	mkdir -p build
	gcc $(CFLAGS) -fsanitize=thread $(SRCS) -o build/s3_tsan
	./build/s3_tsan

clean:
	rm -rf build
