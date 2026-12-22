# Desktop simulator: builds Mochi's firmware against small stand-ins for the M5Stack libraries
# and runs scripted checks (taps, menus, games, sounds, scenes, voice commands) without the cube.
#   make        build and run the checks
#   make night  overnight check (sleep, alarm, reminders)
FW = ../firmware/mochi
VOICE ?= 0
CXX ?= g++
FLAGS = -std=gnu++17 -O1 -w -I. -DMOCHI_SIM -I$(FW) -DMOCHI_VOICE=$(VOICE)

all: sim
	./sim

mochi_impl.cpp: $(FW)/mochi.ino $(FW)/mochi_voice.h $(FW)/mochi_face.h
	cp $(FW)/mochi.ino mochi_impl.cpp
	cp $(FW)/mochi_voice.h mochi_voice.h
	cp $(FW)/mochi_face.h mochi_face.h

sim: sim.cpp mochi_impl.cpp *.h
	$(CXX) $(FLAGS) sim.cpp -o sim

night: night.cpp mochi_impl.cpp *.h
	$(CXX) $(FLAGS) night.cpp -o night && ./night

gif: gif.cpp mochi_impl.cpp *.h
	$(CXX) $(FLAGS) gif.cpp -o gif

clean:
	rm -f sim night gif mochi_impl.cpp mochi_voice.h mochi_face.h *.ppm *.raw

.PHONY: all clean
