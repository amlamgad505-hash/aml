CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pthread
# Debian/Ubuntu keep libpq-fe.h under postgresql/; Alpine exposes it directly.
INCLUDES := -I/usr/include/postgresql
LDLIBS   := -lpq -lssl -lcrypto -lsqlite3 -pthread

BIN  := socialy_core
SRC  := main.cpp
HDRS := prelude.hpp json.hpp http.hpp util.hpp store.hpp service.hpp routes.hpp ../original/social_network_ds.cpp

all: $(BIN)

$(BIN): $(SRC) $(HDRS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SRC) -o $(BIN) $(LDLIBS)

selftest: $(BIN)
	./$(BIN) --selftest

# The untouched assignment program, for the console demo.
console:
	$(CXX) $(CXXFLAGS) ../original/social_network_ds.cpp -o sns_console

clean:
	rm -f $(BIN) sns_console

.PHONY: all selftest console clean
