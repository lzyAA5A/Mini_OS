// e09_call_target
int main() {
  (1)(2);
  return 0;
}

// COMPILE_ERROR call target must be a function name
