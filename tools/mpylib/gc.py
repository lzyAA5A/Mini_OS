# gc (A:\MPYLIB\gc.py) — Mini_OS 的解释器没有 Python GC 控制：
# collect/enable/disable 为空操作；内存查询走堆内建（heap_free()/heap_total()，单位 KB）。
def collect():
    return None


def enable():
    return None


def disable():
    return None


def isenabled():
    return True


def mem_free():
    return heap_free() // 1024


def mem_alloc():
    return (heap_total() - heap_free()) // 1024
