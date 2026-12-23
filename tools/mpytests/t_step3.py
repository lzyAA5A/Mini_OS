import heapq, bisect, os_path
h = [5, 1, 4]
heapq.heapify(h)
print("heapmin", h[0])
heapq.heappush(h, 0)
print("i3", heap_free())
print("heappop", heapq.heappop(h), heapq.heappop(h))
print("i4", heap_free())
