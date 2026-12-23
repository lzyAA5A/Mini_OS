print("d0", heap_free(), heap_total())
vis = []
i = 0
while i < 144:
    vis.append(0)
    i += 1
print("d1 vis", heap_free(), len(vis))
wall = []
i = 0
while i < 625:
    wall.append(1)
    i += 1
print("d2 wall", heap_free(), len(wall))
stack = []
i = 0
while i < 144:
    stack.append(0)
    i += 1
print("d3 stack", heap_free(), len(stack))
rows = []
j = 0
while j < 25:
    row = []
    i = 0
    while i < 25:
        row.append("1")
        i += 1
    rows.append(join(row))
    j += 1
print("d4 rows", heap_free(), len(rows))
m = join(rows)
print("d5 map", len(m), heap_free())
