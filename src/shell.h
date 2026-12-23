#pragma once
#include <string>

void shell_begin();
void shell_run();
void shell_exec_line(const std::string &line);
void shell_print_prompt();
void shell_ensure_samples();
