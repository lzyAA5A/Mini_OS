import heapq, bisect, os_path
print("m1", heap_free())
h = [5, 1, 4]
heapq.heapify(h)
print("m2", h[0], heap_free())
heapq.heappush(h, 0)
print("m3", heapq.heappop(h), heapq.heappop(h))
a = [1, 3, 5, 7]
print("m4", bisect.bisect_left(a, 5), bisect.bisect_right(a, 5))
bisect.insort(a, 4)
print("m5", a)
print("m6", os_path.join("A:\\DIR", "x.txt"))
print("m7", os_path.splitext("readme.txt"))
print("m8", os_path.dirname("A:\\DIR\\x.txt"), os_path.basename("A:\\DIR\\x.txt"))
print("m9", heapq.nlargest(2, [3, 1, 9, 7]), heapq.nsmallest(2, [3, 1, 9, 7]))
print("m10", heap_free())
