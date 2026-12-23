import heapq
h = [5, 1, 4]
heapq.heapify(h)
print("heapmin", h[0])
heapq.heappush(h, 0)
print("heappop", heapq.heappop(h), heapq.heappop(h))
