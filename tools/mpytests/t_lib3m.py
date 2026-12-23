import math
print("fact", math.factorial(5), math.factorial(12))
print("comb", math.comb(10, 3), math.comb(5, 0), math.comb(5, 7))
print("perm", math.perm(5, 2), math.perm(5))
print("gl", math.gcd(12, 18), math.gcd(-12, 18), math.lcm(4, 6), math.lcm(0, 6))
print("prod", math.prod([2, 3, 4]), math.fsum([0.5, 0.25]))
print("ang", math.degrees(math.pi), math.isclose(1.0, 1.0 + 0.0000000001))
