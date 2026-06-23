INCLUDES = \
    -Iexternal/sqlite/include \
    -Iexternal/libmodbus/include
LIBS = \
    external/sqlite/lib/libsqlite3.a \
    external/libmodbus/lib/libmodbus.a \
    -lpthread

CXX=g++
CXXFLAGS=-std=c++17 -Wall -pthread -g -static $(INCLUDES)

#LDFLAGS=-lsqlite3 -lmodbus

SRCS = main.cpp ModbusClient.cpp Database.cpp WebServer.cpp Measurement.cpp Config.cpp Registers.cpp 
OBJS = $(SRCS:.cpp=.o)
TARGET= build/umg_monitor

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS) $(LIBS)



all: clean umg_monitor

umg_monitor: $(SRCS)
#main.cpp
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(SRCS) $(LIBS) 
    # $(LDFLAGS)
clean:
	rm -f *.o $(TARGET)