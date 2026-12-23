import heapq, bisect, os_path
a = [1, 3, 5, 7]
print("x5", bisect.bisect_left(a, 5), bisect.bisect_right(a, 5))
bisect.insort(a, 4)
print("x6", a)
