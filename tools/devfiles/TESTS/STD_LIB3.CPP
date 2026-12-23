# minver:1.0 mem:1024KB
// Mini_OS stdlib 扩展三：<numeric> 与 <cfloat>
#include <iostream>
#include <numeric>
#include <cfloat>

int main() {
  cout << "lcm " << lcm(4, 6) << " " << lcm(21, 6) << " " << lcm(0, 5) << endl;
  cout << "absdiff " << absdiff(3, 10) << " " << absdiff(10, 3) << endl;
  if (is_even(4)) cout << "even 4 1" << endl;
  if (is_even(5)) cout << "even 5 bad" << endl;
  if (is_odd(5)) cout << "odd 5 1" << endl;
  if (between(5, 1, 10)) cout << "between 1" << endl;
  if (between(11, 1, 10)) cout << "between bad" << endl;
  cout << "mid3 " << mid3(3, 9, 5) << " " << mid3(9, 1, 5) << endl;
  cout << "ipow " << ipow(2, 10) << " " << ipow(3, 4) << endl;
  cout << "digits " << digit_sum(12345) << " " << digit_count(12345) << " " << digit_count(0) << endl;
  cout << "rev " << reverse_int(1200) << " " << reverse_int(-45) << endl;
  if (is_palindrome_int(12321)) cout << "pal 1" << endl;
  if (is_palindrome_int(1234)) cout << "pal bad" << endl;
  cout << "tri " << tri(10) << " fib " << fib(10) << " " << fib(1) << endl;
  cout << "digits_f " << flt_dig() << " " << dbl_dig() << endl;
  if (nearly_equal(0.1 + 0.2, 0.3, 0.000001)) cout << "nearly 1" << endl;
  if (!nearly_equal(1.0, 2.0, 0.5)) cout << "nearly2 1" << endl;
  cout << "lerp " << lerp(10.0, 20.0, 0.25) << endl;
  cout << "sign " << sign_of(-3.0) << " " << sign_of(2.5) << endl;
  if (is_finite(dbl_max())) cout << "dblmax_finite 1" << endl;
  if (is_inf(dbl_max() * 10.0)) cout << "inf 1" << endl;
  if (!is_nan(1.0)) cout << "notnan 1" << endl;
  if (dbl_max() > 1.0) cout << "dblmax_big 1" << endl;
  if (flt_max() > 1.0) cout << "fltmax_big 1" << endl;
  if (dbl_min() > 0.0) cout << "dblmin_pos 1" << endl;
  return 0;
}
