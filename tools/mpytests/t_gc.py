import gc
print("gc_free", gc.mem_free() > 0)
print("gc_alloc", gc.mem_alloc() >= 0)
gc.collect()
print("gc_collect_ok", 1)
