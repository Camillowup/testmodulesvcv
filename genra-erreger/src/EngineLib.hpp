// SPDX-License-Identifier: GPL-3.0-only
// Loads the engine library (res/erreger-engine.dll) once per process.
#pragma once
#include <string>
#include "../engine/ErregerEngine.h"

/** nullptr: it is not there; the reason in error. */
const ErApi* engineApi(std::string* error = nullptr);
