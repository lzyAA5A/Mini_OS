// EXPECT
// before
// exiting
// ENDEXPECT
// EXIT 7
#include <cstdio>
#include <cstdlib>
int main() {
  printf("before\n");
  printf("exiting\n");
  exit(7);
  printf("never\n");
  return 0;
}
