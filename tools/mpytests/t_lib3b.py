import statistics
import fnmatch
d = [2, 4, 4, 4, 5, 5, 7, 9]
print("mean", statistics.mean(d), "median", statistics.median(d), statistics.median([3, 1, 2]))
print("mode", statistics.mode([2, 4, 4, 5, 5, 5]))
print("pv", statistics.pvariance([2, 4, 6]), "sd", statistics.stdev([2, 4, 6]))
print("fn", fnmatch.fnmatch("HELLO.TXT", "hello.*"), fnmatch.fnmatchcase("HELLO.TXT", "hello.*"), fnmatch.fnmatch("b1", "[a-c]1"))
print("flt", fnmatch.filter(["a.py", "B.PY", "c.txt"], "*.py"))
