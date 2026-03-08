import time
Import("env")

lt = time.localtime()
env.Append(CPPDEFINES=[
    ("BUILD_HOUR", lt.tm_hour),
    ("BUILD_MIN",  lt.tm_min),
])

print(f"[set_build_time] Injecting build time: {lt.tm_hour:02d}:{lt.tm_min:02d}")
