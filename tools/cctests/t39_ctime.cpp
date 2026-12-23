// EXPECT
// t0 0
// t1 120
// delay ok
// sec 0.120
// sleep 0
// t2 270
// ENDEXPECT
#include <ctime>
#include <cstdio>
int main() {
  int t0 = millis();
  printf("t0 %d\n", t0);
  delay(120);
  printf("t1 %d\n", millis());
  if (millis() - t0 >= 120) printf("delay ok\n");
  printf("sec %.3f\n", seconds_since(t0));
  printf("sleep %d\n", sleep_ms(10));
  delay(140);
  printf("t2 %d\n", millis());
  return 0;
}
