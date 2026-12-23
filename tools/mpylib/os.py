# MiniPython os (A:\MPYLIB\os.py) — Mini_OS VFS 封装
# 文件操作返回 1（成功）/ 0（失败）；路径支持 A: / B: 盘、\ 与 / 均可、大小写不敏感。
# 未移植：stat（无 tuple/struct）、ilistdir、mount。os.path 见扁平模块 os_path。
sep = "/"


def listdir(path="."):
    return listdir(path)


def remove(path):
    return remove(path)


def unlink(path):
    return remove(path)


def rename(old, new):
    return rename(old, new)


def mkdir(path):
    return mkdir(path)


def getcwd():
    return getcwd()


def chdir(path):
    chdir(path)


def exists(path):
    return file_exists(path)
