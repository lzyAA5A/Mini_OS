# heapq (A:\MPYLIB\heapq.py) — 列表堆算法（数值或字符串可直接比较）
# 未移植：merge（无生成器/迭代器协议），heappushpop 可用 heappush+heappop 组合。


def _siftdown(heap, start, pos):
    while pos > start:
        parent = (pos - 1) // 2
        if heap[pos] < heap[parent]:
            t = heap[pos]
            heap[pos] = heap[parent]
            heap[parent] = t
            pos = parent
        else:
            break


def _siftup(heap, pos):
    n = len(heap)
    while True:
        l = 2 * pos + 1
        r = l + 1
        s = pos
        if l < n and heap[l] < heap[s]:
            s = l
        if r < n and heap[r] < heap[s]:
            s = r
        if s == pos:
            break
        t = heap[pos]
        heap[pos] = heap[s]
        heap[s] = t
        pos = s


def heappush(heap, item):
    heap.append(item)
    _siftdown(heap, 0, len(heap) - 1)


def heappop(heap):
    n = len(heap)
    if n == 0:
        error("IndexError: pop from empty heap")
    last = heap.pop()
    if n == 1:
        return last
    root = heap[0]
    heap[0] = last
    _siftup(heap, 0)
    return root


def heapify(heap):
    n = len(heap)
    i = n // 2 - 1
    while i >= 0:
        _siftup(heap, i)
        i -= 1


def heapreplace(heap, item):
    if len(heap) == 0:
        error("IndexError: heapreplace on empty heap")
    top = heap[0]
    heap[0] = item
    _siftup(heap, 0)
    return top


def _copylist(x):
    r = []
    i = 0
    while i < len(x):
        r.append(x[i])
        i += 1
    return r


def nsmallest(n, items):
    b = _copylist(items)
    b.sort()
    if n > len(b):
        n = len(b)
    r = []
    i = 0
    while i < n:
        r.append(b[i])
        i += 1
    return r


def nlargest(n, items):
    b = _copylist(items)
    b.sort()
    r = []
    i = len(b) - 1
    c = 0
    while c < n and i >= 0:
        r.append(b[i])
        i -= 1
        c += 1
    return r
