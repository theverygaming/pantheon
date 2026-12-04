CXXFILES = src/main.cpp

OBJS = $(addsuffix .o, $(basename $(CXXFILES)))

.PHONY: all
all: pantheon

pantheon: $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.cpp
	$(CXX) -I src/ -o $@ -c $< $(CXXFLAGS)

clean:
	rm -f pantheon
	rm -f $(OBJS)
