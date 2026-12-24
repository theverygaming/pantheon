CXXFILES = src/main.cpp src/pantheon.cpp
HEADERS = include/pantheon/pantheon_opcodes.h include/pantheon/pantheon.h
CXXFLAGS = -Wall -Wpedantic

OBJS = $(addsuffix .o, $(basename $(CXXFILES)))

.PHONY: all
all: pantheon

pantheon: $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.cpp $(HEADERS)
	$(CXX) -I include/ -o $@ -c $< $(CXXFLAGS)

clean:
	rm -f pantheon
	rm -f $(OBJS)
