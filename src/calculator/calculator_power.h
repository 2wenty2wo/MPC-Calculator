// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

enum class CalculatorExit { Running, Exit, TurnOff };

int finish_calculator_session(int runtime_status, CalculatorExit action,
                              const char* systemctl = "/bin/systemctl");
