CXX = g++
CXXFLAGS = -std=c++23 -Wall -Wextra
# CXXFLAGS = -std=c++23 -Wall -Wextra -pthread
# CXXFLAGS = -std=c++23 -Wall -Wextra -pthread -I. -Iconfig -Iregisters -Imemory

SRCS = main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp
OBJS = $(SRCS:.cpp=.o)
TARGET = vm

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)