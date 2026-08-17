CPP=clang++
MAIN=src/main.cpp
BINARY=adiff
build:
	$(CPP) $(MAIN) -o $(BINARY)
