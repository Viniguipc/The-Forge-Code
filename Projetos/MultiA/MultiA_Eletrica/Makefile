CXX = g++
CXXFLAGS = -std=c++20 -O2 -Wall -Wextra -Iinclude
LDFLAGS = -lws2_32

TARGET = multia_eletrica.exe
SRC = src/main.cpp

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

cli: $(TARGET)
	./$(TARGET) --cli

clean:
	del /Q $(TARGET) 2>nul || true
