#ifndef THEMOONFARM_SETTINGSWRITER_H
#define THEMOONFARM_SETTINGSWRITER_H

#include "app/AppState.h"

// Transport-agnostic setting validation+apply, shared by every control surface (network API today;
// the serial protocol used to have its own copy of this before it was removed). Values are plain
// strings on purpose - both the network API (via ArduinoJson's string conversion) and any future
// transport can produce one without this file depending on a specific serialization library.
bool applySettingByKeyValue(FarmState& farm, const char* key, const char* value);

#endif //THEMOONFARM_SETTINGSWRITER_H
