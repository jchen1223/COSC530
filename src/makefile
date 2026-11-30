CXX = g++
CXXFLAGS = -std=c++23 -O2 -Wall -Wextra -MMD -MP

SRCS = main.cpp \
       config/config.cpp \
       registers/registers.cpp \
       memory/memory.cpp \
       elf/elf_loader.cpp \
       fetch/fetch.cpp \
       branchpredictor/branchpredictor.cpp \
       decode/decode.cpp \
       execute/execute.cpp \
       memstage/memstage.cpp \
       memstage/cache.cpp \
       memstage/mmu.cpp \
       memstage/memsys.cpp \
       writeback/writeback.cpp

OBJS = $(SRCS:.cpp=.o)
TARGET = vm

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) $(TARGET)

-include $(OBJS:.o=.d)