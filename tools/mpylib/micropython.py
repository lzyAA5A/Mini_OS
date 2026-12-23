# micropython (A:\MPYLIB\micropython.py) — 解释器内省/兼容占位
#   const(x)            原样返回
#   mem_info([verbose]) 打印堆信息（基于 heap_free()/heap_total()，单位字节）
#   qstr_info([verbose]) 占位（MiniPython 没有 qstr 池）
#   opt_level([n])      查询/设置优化级别（固定 0 的占位）
#   alloc_emergency_exception_buf(n) 占位
#   kbd_intr(ch)        占位
def const(x):
    return x


def mem_info(verbose=0):
    free = heap_free()
    total = heap_total()
    print("stack: 0")
    print("GC: total:", total, "used:", total - free, "free:", free)
    return None


def qstr_info(verbose=0):
    print("qstr pool: n_pool=1 n_qstr=0 n_str_data_bytes=0 n_total_bytes=0")
    return None


def opt_level(level=None):
    if level == None:
        return 0
    return 0


def alloc_emergency_exception_buf(size):
    return None


def kbd_intr(chr):
    return None


def schedule(fn, arg):
    return None
