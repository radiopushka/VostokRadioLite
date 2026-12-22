PI_FLAGS=-mcpu=cortex-a53 -mfpu=neon-vfpv4 -mfloat-abi=hard
PI3_FLAGS=
OPT_FLAGS=-O3 -march=native -ffast-math -funroll-loops -ftree-vectorize -flto -fno-signed-zeros -fno-trapping-math
FFT=./FFT/FFT.c
ALIAS=./anti-alias/main.c
NOTCH=./Notch/notch.c
CONFIG=./config_file/config.c
COMP=./matrix_controller/algo.c
ALSA=./alsa_pipe/main.c
DEQ=./EQ_max_algorithm/maxim.c
LOOKAHEAD=./lookahead/lookahead.c

# lite version optimized and tested to run on the Raspberry Pi Zero W
# CPU usage of 96-100% is normal

all:
	$(CC) audio.c $(FFT) $(NOTCH) $(LOOKAHEAD) $(COMP) $(DEQ) $(ALIAS) $(CONFIG) $(ALSA) $(PI3_FLAGS) $(OPT_FLAGS)  -lm -lasound -Wall -o vtkradio
