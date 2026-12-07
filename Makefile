all:
	mkdir -p build
	gcc src/*.c -o build/s3
	./build/s3

clean:
	rm -rf build