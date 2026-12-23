def f(a, b=10):
    return a + b


print("def", f(1), f(1, 2))
print("default", f(1))
