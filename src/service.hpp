#pragma once

enum class Command { Start, Status, Stop };
int run_service(Command command);
