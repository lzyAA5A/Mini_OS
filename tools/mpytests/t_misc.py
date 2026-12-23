import heapq, bisect, os_path
h = [5, 1, 4]
heapq.heapify(h)
print("heapmin", h[0])
heapq.heappush(h, 0)
print("heappop", heapq.heappop(h), heapq.heappop(h))
a = [1, 3, 5, 7]
print("bisect", bisect.bisect_left(a, 5), bisect.bisect_right(a, 5))
bisect.insort(a, 4)
print("insort", a)
print("join", os_path.join("A:\\DIR", "x.txt"))
print("splitext", os_path.splitext("readme.txt"))
print("dirbase", os_path.dirname("A:\\DIR\\x.txt"), os_path.basename("A:\\DIR\\x.txt"))
print("nlargest", heapq.nlargest(2, [3, 1, 9, 7]), heapq.nsmallest(2, [3, 1, 9, 7]))
