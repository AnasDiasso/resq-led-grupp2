// Låtsas-mmWave för datortester: ingen sensor, ingen närvaro.
// Den riktiga src/mmwave_presence.cpp behöver HardwareSerial och kan inte byggas på datorn.
#include "mmwave_presence.h"

void mmwave_setup() {}
void mmwave_update() {}
bool mmwave_present() { return false; }
bool mmwave_ready() { return false; }
