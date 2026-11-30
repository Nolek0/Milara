#pragma once

namespace milara::log {

// Ecrit dans milara.log (et dans la console sur PC).
void open();
void close();
void info(const char* format, ...);
void error(const char* format, ...);

}
