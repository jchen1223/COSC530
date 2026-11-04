CXX = g++
CXXFLAGS = -std=c++23 -Wall -Wextra

SRCS = main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp
OBJS = $(SRCS:.cpp=.o)
TARGET = vm

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)