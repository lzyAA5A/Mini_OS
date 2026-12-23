# minver:1.0 mem:1024KB
// Mini_OS stdlib 扩展三：<cstdlib> <ctime> <cmath> 的新增函数
#include <iostream>
#include <cstdlib>
#include <ctime>
#include <cmath>

int main() {
  cout << "hex " << parse_hex("0x1F") << " " << parse_hex("ff") << " " << parse_hex("-10") << endl;
  cout << "floor_div " << div_floor(-7, 2) << " " << mod_floor(-7, 2) << " " << div_floor(7, 2) << " " << mod_floor(7, 2) << endl;
  srand(7);
  double r = randf();
  if (r >= 0.0) {
    if (r <= 1.0) cout << "randf_ok 1" << endl;
  }
  double u = rand_uniform(10.0, 20.0);
  if (u >= 10.0) {
    if (u <= 20.0) cout << "runiform_ok 1" << endl;
  }
  if (uptime_s() >= 0) cout << "uptime_ok 1" << endl;
  if (slen(uptime_str()) >= 5) cout << "upstr_ok 1" << endl;
  cout << "ms2s " << ms_to_s(1500) << endl;
  if (since_ms(millis()) >= 0) cout << "since_ok 1" << endl;
  cout << "hypot3 " << hypot3(1.0, 2.0, 2.0) << endl;
  cout << "clamp01 " << clamp01(1.5) << " " << clamp01(-0.5) << " " << clamp01(0.25) << endl;
  cout << "smooth " << smoothstep(0.0, 10.0, 5.0) << endl;
  cout << "round_to " << round_to(3.14159, 2) << endl;
  return 0;
}
