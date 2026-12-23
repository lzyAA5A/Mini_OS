# minver:1.0 mem:1024KB
// <ctime> + <cmath> ??????
#include <ctime>
#include <cmath>

int main() {
  printf("up %d %d %d\n", uptime_s() >= 0, slen(uptime_str()) >= 5, since_ms(millis()) >= 0);
  printf("ms2s %.2f\n", ms_to_s(1500));
  printf("hypot3 %.2f\n", hypot3(1.0, 2.0, 2.0));
  printf("clamp01 %.2f %.2f %.2f\n", clamp01(1.5), clamp01(-0.5), clamp01(0.25));
  printf("smooth %.2f\n", smoothstep(0.0, 10.0, 5.0));
  printf("round_to %.2f %.2f\n", round_to(3.14159, 2), round_to(2.5, 0));
  return 0;
}
