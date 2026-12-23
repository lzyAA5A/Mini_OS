// EXPECT
// start
// pass
// Assertion failed (line 12)
// ENDEXPECT
// EXIT 1
int main() {
  cout << "start" << endl;
  assert(1);
  assert("ok");
  cout << "pass" << endl;
  assert(2 + 2 == 5);
  cout << "never" << endl;
  return 0;
}
