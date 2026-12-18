CXXFILES = src/main.cpp
CXXFLAGS = -Wall -Wpedantic

OBJS = $(addsuffix .o, $(basename $(CXXFILES)))

.PHONY: all
all: pantheon

pantheon: $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.cpp
	$(CXX) -I include/ -o $@ -c $< $(CXXFLAGS)

clean:
	rm -f pantheon
	rm -f $(OBJS)
